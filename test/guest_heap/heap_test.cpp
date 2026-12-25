// The guest's expanded, frame, unit and block heaps in C (guest_heap.c)
// against the old C++ (oracle_wrap.cpp): the same random runs of calls on
// two arenas holding the same bytes, every result and every byte of the
// arenas compared after each call; then what the C does where the old code
// broke (sums that wrapped at 4 GiB, a division by zero, a unit heap's free
// list lost to its fill, an allocation mode that could not be set back, a
// block heap's allocation from the tail a byte past its block, its last
// block left to a track given back).
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <vector>
#include <chrono>

extern "C" {
#include "Cafe/OS/libs/coreinit/guest_heap.h"
}
#include "oracle.h"

extern uint8_t* memory_base;

static const uint32_t ARENA = 0x40000;
static uint8_t* A; // the oracle's guest memory
static uint8_t* B; // the C's
static unsigned failures;
static unsigned long long checks;
static unsigned s_heaps[4], s_allocs[4];

static uint64_t s_rng = 0x9E3779B97F4A7C15ull;
static uint32_t rnd()
{
	s_rng ^= s_rng << 13;
	s_rng ^= s_rng >> 7;
	s_rng ^= s_rng << 17;
	return (uint32_t)(s_rng >> 16);
}

#define CHECK(c, ...) do { checks++; if (!(c)) { if (failures++ < 20) { printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } } while (0)

static bool same_arenas(const char* what, unsigned run, unsigned op)
{
	checks++;
	if (memcmp(A, B, ARENA) == 0)
		return true;
	uint32_t at = 0;
	while (A[at] == B[at])
		at++;
	if (failures++ < 20)
		printf("FAIL %s run %u op %u: guest memory differs at 0x%x (%02x, C %02x)\n", what, run, op, at, A[at], B[at]);
	return false;
}

static void fresh_arenas()
{
	for (uint32_t i = 0; i < ARENA; i += 4)
	{
		const uint32_t v = rnd();
		memcpy(A + i, &v, 4);
	}
	memcpy(B, A, ARENA);
	memory_base = A;
}

static uint32_t pick_size(uint32_t limit)
{
	switch (rnd() % 6)
	{
	case 0: return rnd() % 8;
	case 1: return rnd() % 64;
	case 2: return rnd() % 0x400;
	case 3: return rnd() % 0x4000;
	case 4: return rnd() % (limit + 1);
	default: return 0x14 + (rnd() % 8) - 4;
	}
}

static const int32_t s_align[] = {4, 8, 16, 32, 64, 128, 256, 0x1000, 0x2000, 1, 2, 3, 12, 20, 100,
	-4, -8, -16, -64, -0x100, -0x1000, -12, -1, -3};

static int32_t pick_align()
{
	return s_align[rnd() % (sizeof(s_align) / sizeof(s_align[0]))];
}

static void exp_runs(unsigned runs)
{
	for (unsigned run = 0; run < runs; run++)
	{
		fresh_arenas();
		const uint32_t fill_alloc = rnd(), fill_free = rnd();
		oracle_set_fill(fill_alloc, fill_free);
		const uint32_t flags = rnd() % 8;
		const uint32_t start = rnd() % 4 == 0 ? rnd() % 0x200 : 0x100 + rnd() % (ARENA / 2);
		uint32_t size = rnd() % 4 == 0 ? 0x60 + rnd() % 0x20 : rnd() % (ARENA - start + 1);
		if (start + size > ARENA)
			size = ARENA - start;
		const uint32_t ho = oracle_exp_create(start, size, flags);
		uint32_t end = 0;
		const uint32_t hc = exph_create(B, start, size, &end);
		if (hc)
			oracle_base_init(B, hc, 0x45585048, hc + EXPH_HEADER_SIZE, end, flags);
		CHECK(ho == hc, "exp create(0x%x, 0x%x): 0x%x, C 0x%x", start, size, ho, hc);
		if (!same_arenas("exp create", run, 0) || !hc)
			continue;
		s_heaps[0]++;
		std::vector<uint32_t> live;
		for (unsigned op = 1; op <= 160; op++)
		{
			const unsigned r = rnd() % 100;
			if (r < 40 || live.empty())
			{
				const uint32_t sz = pick_size(size);
				const int32_t al = rnd() % 32 == 0 ? 0 : pick_align();
				const uint32_t mo = oracle_exp_alloc(ho, sz, al);
				const uint32_t mc = exph_alloc(B, hc, sz, al, fill_alloc);
				CHECK(mo == mc, "exp alloc(0x%x, %d): 0x%x, C 0x%x", sz, al, mo, mc);
				if (mc && live.size() < 200)
					live.push_back(mc);
				s_allocs[0] += mc != 0;
			}
			else if (r < 65)
			{
				const size_t i = rnd() % live.size();
				oracle_exp_free(ho, live[i]);
				exph_free(B, hc, live[i], fill_free);
				live[i] = live.back();
				live.pop_back();
			}
			else if (r < 75)
			{
				const uint32_t mem = live[rnd() % live.size()];
				const uint32_t cur = exph_block_size(B, mem);
				uint32_t sz = rnd() % 2 ? cur + pick_size(size) : (cur ? rnd() % cur : 0);
				if (rnd() % 8 == 0)
					sz = cur;
				const uint32_t so = oracle_exp_resize(ho, mem, sz);
				const uint32_t sc = exph_resize(B, hc, mem, sz, fill_alloc, fill_free);
				CHECK(so == sc, "exp resize(0x%x from 0x%x): 0x%x, C 0x%x", sz, cur, so, sc);
			}
			else if (r < 77)
			{
				const uint32_t ao = oracle_exp_adjust(ho);
				const uint32_t ac = exph_adjust(B, hc);
				CHECK(ao == ac, "exp adjust: 0x%x, C 0x%x", ao, ac);
			}
			else if (r < 85)
			{
				const int32_t al = pick_align();
				const uint32_t ao = oracle_exp_allocatable(ho, al);
				const uint32_t ac = exph_allocatable(B, hc, al);
				CHECK(ao == ac, "exp allocatable(%d): 0x%x, C 0x%x", al, ao, ac);
			}
			else if (r < 88)
			{
				const uint32_t to = oracle_exp_total_free(ho);
				const uint32_t tc = exph_total_free(B, hc);
				CHECK(to == tc, "exp total free: 0x%x, C 0x%x", to, tc);
			}
			else if (r < 91)
			{
				// the old code could only set the mode, never clear it
				if (rnd() % 2)
				{
					const uint16_t mo = oracle_exp_set_mode(ho, 1);
					const uint16_t mc = exph_set_mode(B, hc, 1);
					CHECK(mo == mc, "exp set mode: %u, C %u", mo, mc);
				}
				else
				{
					const uint16_t g = (uint16_t)rnd();
					const uint16_t go = oracle_exp_set_group(ho, g);
					const uint16_t gc = exph_set_group(B, hc, g);
					CHECK(go == gc, "exp set group: %u, C %u", go, gc);
				}
				CHECK(oracle_exp_get_mode(ho) == exph_get_mode(B, hc), "exp mode");
				CHECK(oracle_exp_get_group(ho) == exph_get_group(B, hc), "exp group");
			}
			else if (r < 96)
			{
				const uint32_t mem = live[rnd() % live.size()];
				CHECK(oracle_exp_block_size(mem) == exph_block_size(B, mem), "exp block size");
				CHECK(oracle_exp_block_group(mem) == exph_block_group(B, mem), "exp block group");
				CHECK(oracle_exp_block_dir(mem) == exph_block_dir(B, mem), "exp block dir");
			}
			else
			{
				uint32_t mo[256], mc[256];
				const unsigned no = oracle_exp_visit(ho, mo, 256);
				unsigned nc = 0;
				for (uint32_t m = exph_first_used(B, hc); m && nc < 256; m = exph_next_used(B, m))
					mc[nc++] = m;
				CHECK(no == nc && memcmp(mo, mc, nc * 4) == 0, "exp visit: %u blocks, C %u", no, nc);
			}
			if (!same_arenas("exp", run, op))
				break;
		}
	}
}

static void frm_runs(unsigned runs)
{
	for (unsigned run = 0; run < runs; run++)
	{
		fresh_arenas();
		const uint32_t flags = rnd() % 8;
		const uint32_t start = rnd() % 8 == 0 ? rnd() % 8 : 0x100 + rnd() % (ARENA / 2);
		uint32_t size = rnd() % 4 == 0 ? 0x40 + rnd() % 0x20 : rnd() % (ARENA - start + 1);
		if (start + size > ARENA)
			size = ARENA - start;
		const uint32_t ho = oracle_frm_create(start, size, flags);
		uint32_t end = 0;
		const uint32_t hc = frmh_create(B, start, size, &end);
		if (hc)
			oracle_base_init(B, hc, 0x46524D48, hc + FRMH_HEADER_SIZE, end, flags);
		CHECK(ho == hc, "frm create(0x%x, 0x%x): 0x%x, C 0x%x", start, size, ho, hc);
		if (!same_arenas("frm create", run, 0) || !hc)
			continue;
		s_heaps[1]++;
		for (unsigned op = 1; op <= 120; op++)
		{
			const unsigned r = rnd() % 100;
			if (r < 45)
			{
				const uint32_t sz = pick_size(size);
				const int32_t al = pick_align();
				if (al < 0 && ((sz + 3) & ~3u) > frmh_free_end(B, hc))
				{
					// the old tail sum wrapped below address 0 and cleared the guest's memory
					CHECK(frmh_alloc(B, hc, sz, al) == 0, "frm alloc(0x%x, %d) past address 0", sz, al);
					continue;
				}
				const uint32_t mo = oracle_frm_alloc(ho, sz, al);
				const uint32_t mc = frmh_alloc(B, hc, sz, al);
				CHECK(mo == mc, "frm alloc(0x%x, %d): 0x%x, C 0x%x", sz, al, mo, mc);
				s_allocs[1] += mc != 0;
			}
			else if (r < 52)
			{
				const uint32_t mode = rnd() % 4;
				oracle_frm_free(ho, mode);
				frmh_free(B, hc, mode);
			}
			else if (r < 67)
			{
				const uint32_t id = rnd() % 4;
				const bool ro = oracle_frm_record(ho, id);
				const bool rc = frmh_record(B, hc, id);
				CHECK(ro == rc, "frm record(%u): %d, C %d", id, ro, rc);
			}
			else if (r < 80)
			{
				const uint32_t id = rnd() % 5;
				const bool ro = oracle_frm_free_by_state(ho, id);
				const bool rc = frmh_free_by_state(B, hc, id);
				CHECK(ro == rc, "frm free by state(%u): %d, C %d", id, ro, rc);
			}
			else if (r < 92)
			{
				const int32_t al = rnd() % 8 == 0 ? 0 : pick_align();
				const uint32_t ao = oracle_frm_allocatable(ho, al);
				const uint32_t ac = frmh_allocatable(B, hc, al);
				CHECK(ao == ac, "frm allocatable(%d): 0x%x, C 0x%x", al, ao, ac);
			}
			else
			{
				CHECK(oracle_frm_free_start(ho) == frmh_free_start(B, hc), "frm free start");
				CHECK(oracle_frm_free_end(ho) == frmh_free_end(B, hc), "frm free end");
			}
			if (!same_arenas("frm", run, op))
				break;
		}
	}
}

static const uint32_t s_unit_align[] = {4, 8, 16, 32, 12, 24, 64, 5};

static void unit_runs(unsigned runs)
{
	for (unsigned run = 0; run < runs; run++)
	{
		fresh_arenas();
		const uint32_t fill_alloc = rnd(), fill_free = rnd();
		oracle_set_fill(fill_alloc, fill_free);
		// the old free filled the block over its link: no fill here
		const uint32_t flags = rnd() % 8 & ~(uint32_t)GUEST_HEAP_OPT_FILL;
		const uint32_t alignment = s_unit_align[rnd() % (sizeof(s_unit_align) / sizeof(s_unit_align[0]))];
		const uint32_t block = 1 + rnd() % (rnd() % 2 ? 40 : 600);
		const uint32_t start = 0x100 + rnd() % (ARENA / 2);
		uint32_t size = rnd() % 4 == 0 ? 0x40 + rnd() % 0x100 : rnd() % (ARENA - start + 1);
		if (start + size > ARENA)
			size = ARENA - start;
		if (((block + alignment - 1) & ~(alignment - 1)) < 4)
		{
			// blocks that could not hold their link
			uint32_t s0, e0;
			CHECK(unith_create(B, start, size, block, alignment, &s0, &e0) == 0, "unit block %u by %u", block, alignment);
			continue;
		}
		const uint32_t ho = oracle_unit_create(start, size, block, alignment, flags);
		uint32_t s = 0, end = 0;
		const uint32_t hc = unith_create(B, start, size, block, alignment, &s, &end);
		if (hc)
			oracle_base_init(B, hc, 0x554E5448, s, end, flags);
		CHECK(ho == hc, "unit create(0x%x, 0x%x, %u, %u): 0x%x, C 0x%x", start, size, block, alignment, ho, hc);
		if (!same_arenas("unit create", run, 0) || !hc)
			continue;
		s_heaps[2]++;
		std::vector<uint32_t> live;
		for (unsigned op = 1; op <= 120; op++)
		{
			const unsigned r = rnd() % 100;
			if (r < 50 || live.empty())
			{
				const uint32_t mo = oracle_unit_alloc(ho);
				const uint32_t mc = unith_alloc(B, hc, fill_alloc);
				CHECK(mo == mc, "unit alloc: 0x%x, C 0x%x", mo, mc);
				if (mc)
					live.push_back(mc);
				s_allocs[2] += mc != 0;
			}
			else if (r < 90)
			{
				const size_t i = rnd() % live.size();
				oracle_unit_free(ho, live[i]);
				unith_free(B, hc, live[i], fill_free);
				live[i] = live.back();
				live.pop_back();
			}
			else
				CHECK(oracle_unit_count_free(ho) == unith_count_free(B, hc), "unit count");
			if (!same_arenas("unit", run, op))
				break;
		}
	}
	for (unsigned i = 0; i < 100000; i++)
	{
		const uint32_t bs = rnd() % 0x1000, n = rnd() % 0x10000, al = 1u << (rnd() % 6);
		CHECK(oracle_unit_calc_size(bs, n, al) == unith_calc_size(bs, n, al), "unit calc size(%u, %u, %u)", bs, n, al);
	}
}

// a block heap as MEMInitBlockHeap makes it: the header, the region and the
// first group of tracks apart
static uint32_t c_block_init(uint32_t header, uint32_t start, uint32_t end, uint32_t track_mem, uint32_t track_size, uint32_t flags)
{
	if (!header || !start || !end || start >= end)
		return 0;
	if (track_size == 0)
		track_mem = 0;
	else if (track_mem == 0)
		track_size = 0;
	oracle_base_init(B, header, 0x424C4B48, start, end, flags);
	blkh_init(B, header, start, end);
	if (track_size && blkh_add_tracking(B, header, track_mem, track_size) != 0)
		return 0;
	return header;
}

static const int32_t s_block_align[] = {0, 4, 8, 16, 32, 0x100, 0x1000, 1, 2, 12, -4, -8, -32, -0x100, -0x1000, -12};

// sizes a multiple of 4 on a region of 4-byte bounds: where the old code's
// allocation from the tail ran a byte past its block, it never can
static void block_runs(unsigned runs)
{
	for (unsigned run = 0; run < runs; run++)
	{
		fresh_arenas();
		const uint32_t flags = rnd() % 8;
		const uint32_t header = 0x100;
		uint32_t tracks = 0x200;
		const uint32_t start = rnd() % 16 == 0 ? 0 : 0x4000 + (rnd() % 0x8000 & ~3u);
		const uint32_t end = rnd() % 16 == 0 ? start : start + 4 + (rnd() % (ARENA - 0x4000 - 0x8000 - 4) & ~3u);
		uint32_t tsize = rnd() % 8 == 0 ? rnd() % 0x30 : rnd() % 0x1000;
		const uint32_t tmem = rnd() % 16 == 0 ? 0 : tracks;
		const uint32_t ho = oracle_block_init(header, start, end, tmem, tsize, flags);
		const uint32_t hc = c_block_init(header, start, end, tmem, tsize, flags);
		CHECK(ho == hc, "block init(0x%x, 0x%x, 0x%x, 0x%x): 0x%x, C 0x%x", start, end, tmem, tsize, ho, hc);
		if (!same_arenas("block init", run, 0) || !hc)
			continue;
		s_heaps[3]++;
		tracks += 0x1000;
		std::vector<uint32_t> live;
		for (unsigned op = 1; op <= 150; op++)
		{
			const unsigned r = rnd() % 100;
			if (r < 40 || live.empty())
			{
				const uint32_t sz = rnd() % 8 == 0 ? (rnd() % (end - start + 8)) & ~3u : (rnd() % 0x800) & ~3u;
				const int32_t al = s_block_align[rnd() % (sizeof(s_block_align) / sizeof(s_block_align[0]))];
				if (al < 0 && sz > start)
				{
					// the old sum from the tail wrapped below address 0 for a size past a block's end
					const uint32_t m = blkh_alloc(B, hc, sz, al);
					CHECK(m == 0 || (m >= start && m + sz <= end), "block alloc(0x%x, %d) at 0x%x", sz, al, m);
					break;
				}
				const uint32_t mo = oracle_block_alloc(hc, sz, al);
				const uint32_t mc = blkh_alloc(B, hc, sz, al);
				CHECK(mo == mc, "block alloc(0x%x, %d): 0x%x, C 0x%x", sz, al, mo, mc);
				if (mc)
					live.push_back(mc);
				s_allocs[3] += mc != 0;
			}
			else if (r < 70)
			{
				// a live block, or an address that starts none, or a free block's start
				uint32_t mem;
				size_t i = 0;
				const unsigned k = rnd() % 8;
				if (k == 0)
					mem = start + (rnd() % (end - start + 8) & ~3u);
				else
				{
					i = rnd() % live.size();
					mem = live[i];
				}
				oracle_block_free(hc, mem);
				blkh_free(B, hc, mem);
				if (k != 0)
				{
					// a zero-sized block shares its start with the next
					for (size_t j = 0; j < live.size(); j++)
						if (live[j] == mem)
						{
							live[j] = live.back();
							live.pop_back();
							break;
						}
				}
			}
			else if (r < 76)
			{
				const uint32_t sz = rnd() % 4 == 0 ? rnd() % 0x30 : rnd() % 0x200;
				const uint32_t mem = rnd() % 16 == 0 ? 0 : tracks;
				if (tracks + sz < 0x4000)
				{
					const int32_t ro = oracle_block_add_tracking(hc, mem, sz);
					const int32_t rc = blkh_add_tracking(B, hc, mem, sz);
					CHECK(ro == rc, "block add tracking(0x%x): %d, C %d", sz, ro, rc);
					tracks += sz;
				}
			}
			else if (r < 85)
			{
				const int32_t al = rnd() % 4 == 0 ? (int32_t)(rnd() % 100) - 50 : s_block_align[rnd() % (sizeof(s_block_align) / sizeof(s_block_align[0]))];
				const uint32_t ao = oracle_block_allocatable(hc, al);
				const uint32_t ac = blkh_allocatable(B, hc, al);
				CHECK(ao == ac, "block allocatable(%d): 0x%x, C 0x%x", al, ao, ac);
			}
			else if (r < 92)
				CHECK(oracle_block_total_free(hc) == blkh_total_free(B, hc), "block total free");
			else
				CHECK(oracle_block_tracking_left(hc) == blkh_tracking_left(B, hc), "block tracking left");
			if (!same_arenas("block", run, op))
				break;
		}
	}
}

static uint32_t rd32(uint8_t* b, uint32_t a);

// the C's block heap is whole: its tracks cover the region in order, linked
// both ways, the head and tail its ends, no two free blocks side by side,
// the spare tracks counted
static bool block_whole(uint32_t h, uint32_t start, uint32_t end)
{
	uint32_t t = rd32(B, h + 0x64), prev = 0, at = start, n = 0;
	bool last_free = false;
	if (!t)
		return false;
	while (t)
	{
		const uint32_t s = rd32(B, t), e = rd32(B, t + 4), f = rd32(B, t + 8);
		if (rd32(B, t + 0xC) != prev || s != at || (f && last_free) || ++n > 100000)
			return false;
		last_free = f != 0;
		at = e + 1;
		prev = t;
		t = rd32(B, t + 0x10);
	}
	if (at != end || rd32(B, h + 0x68) != prev)
		return false;
	uint32_t spare = 0;
	for (t = rd32(B, h + 0x6C); t && spare < 100000; t = rd32(B, t + 0x10))
		spare++;
	return spare == rd32(B, h + 0x70);
}

// any size and alignment, odd ones too, on the C alone: the heap stays
// whole and nothing outside its region and tracks is written
static void block_whole_runs(unsigned runs)
{
	for (unsigned run = 0; run < runs; run++)
	{
		fresh_arenas();
		const uint32_t start = 0x4000 + rnd() % 0x8000;
		const uint32_t end = start + 1 + rnd() % 0x8000;
		const uint32_t h = c_block_init(0x100, start, end, 0x200, 0x25 + rnd() % 0x1000, 0);
		CHECK(h != 0, "block whole init");
		if (!h)
			continue;
		std::vector<uint8_t> after(B + end, B + ARENA);
		std::vector<std::pair<uint32_t, uint32_t>> live;
		for (unsigned op = 0; op < 200; op++)
		{
			if (rnd() % 100 < 55 || live.empty())
			{
				const uint32_t sz = rnd() % 4 == 0 ? rnd() % (end - start + 2) : rnd() % 0x300;
				const int32_t al = (int32_t)(1u << (rnd() % 10)) * (rnd() % 2 ? -1 : 1);
				const uint32_t m = blkh_alloc(B, h, sz, al);
				if (m)
				{
					CHECK(m >= start && (uint64_t)m + sz <= end, "block alloc(0x%x, %d) at 0x%x outside 0x%x-0x%x", sz, al, m, start, end);
					CHECK(m % (uint32_t)(al < 0 ? -al : al) == 0, "block alloc(0x%x, %d) at 0x%x", sz, al, m);
					live.push_back({m, sz});
				}
			}
			else
			{
				const size_t i = rnd() % live.size();
				blkh_free(B, h, live[i].first);
				live[i] = live.back();
				live.pop_back();
			}
			if (!block_whole(h, start, end))
			{
				CHECK(false, "block heap not whole, run %u op %u", run, op);
				break;
			}
		}
		CHECK(memcmp(after.data(), B + end, after.size()) == 0, "block heap wrote past its end");
	}
}

static uint32_t rd32(uint8_t* b, uint32_t a)
{
	return ((uint32_t)b[a] << 24) | ((uint32_t)b[a + 1] << 16) | ((uint32_t)b[a + 2] << 8) | b[a + 3];
}

// what the old code got wrong, C only
static void fixes()
{
	fresh_arenas();
	uint32_t end = 0;

	// the allocation mode set back to first fit
	uint32_t h = exph_create(B, 0x1000, 0x8000, &end);
	oracle_base_init(B, h, 0x45585048, h + EXPH_HEADER_SIZE, end, 0);
	CHECK(exph_set_mode(B, h, 1) == 0 && exph_get_mode(B, h) == 1, "exp mode set");
	CHECK(exph_set_mode(B, h, 0) == 1 && exph_get_mode(B, h) == 0, "exp mode cleared");

	// sizes that rounded up to nothing
	const uint32_t total = exph_total_free(B, h);
	for (uint32_t sz = 0xFFFFFFFDu; sz != 0; sz++)
	{
		CHECK(exph_alloc(B, h, sz, 4, 0) == 0, "exp alloc 0x%x", sz);
		CHECK(exph_alloc(B, h, sz, -4, 0) == 0, "exp alloc from tail 0x%x", sz);
	}
	CHECK(exph_total_free(B, h) == total && exph_first_used(B, h) == 0, "exp untouched");
	CHECK(exph_alloc(B, h, 0x100, 0, 0) == 0 && exph_allocatable(B, h, 0) == 0, "exp alignment 0");
	CHECK(exph_allocatable(B, h, 4) == total, "exp allocatable 0x%x", exph_allocatable(B, h, 4));

	// an end past the guest's last byte
	CHECK(exph_create(B, 0xFFFF0000u, 0x10000, &end) == 0, "exp end at 4 GiB");
	CHECK(frmh_create(B, 0xFFFFFF00u, 0x200, &end) == 0, "frm end past 4 GiB");
	uint32_t us, ue;
	CHECK(unith_create(B, 0xFFFFFF00u, 0x200, 16, 4, &us, &ue) == 0, "unit end past 4 GiB");

	// a frame heap at the top of the guest's memory: sums that wrapped
	uint8_t* hb = B - 0xFFFF0000u;
	const uint32_t fh = frmh_create(hb, 0xFFFF0000u, 0xF000, &end);
	CHECK(fh == 0xFFFF0000u, "frm high create 0x%x", fh);
	oracle_base_init(hb, fh, 0x46524D48, fh + FRMH_HEADER_SIZE, end, 0);
	const uint32_t head = frmh_free_start(hb, fh), tail = frmh_free_end(hb, fh);
	CHECK(frmh_alloc(hb, fh, 0x100, (int32_t)0x40000000) == 0, "frm head alignment past 4 GiB");
	CHECK(frmh_alloc(hb, fh, 0xFFFFFF00u, 4) == 0, "frm head size past 4 GiB");
	CHECK(frmh_alloc(hb, fh, 0xFFFFFF00u, -4) == 0, "frm tail size past its start");
	CHECK(frmh_alloc(hb, fh, 0xFFFFFFFEu, 4) == 0, "frm size rounded to nothing");
	CHECK(frmh_alloc(hb, fh, 0x100, 0) == 0, "frm alignment 0");
	CHECK(frmh_allocatable(hb, fh, 0x40000000) == 0, "frm allocatable past 4 GiB");
	CHECK(frmh_free_start(hb, fh) == head && frmh_free_end(hb, fh) == tail, "frm untouched");
	CHECK(frmh_alloc(hb, fh, 0x100, -0x100) == ((tail - 0x100) & ~0xFFu), "frm high tail alloc");

	// a block size that rounds to 0 (a division by zero), or too small for its link
	CHECK(unith_create(B, 0x10000, 0x1000, 1, 5, &us, &ue) == 0, "unit block 1");
	CHECK(unith_create(B, 0x10000, 0x1000, 0, 4, &us, &ue) == 0, "unit block 0");
	CHECK(unith_create(B, 0x10000, 0x1000, 16, 0, &us, &ue) == 0, "unit alignment 0");
	CHECK(unith_create(B, 0x10000, 0x1000, 0xFFFFFFFEu, 4, &us, &ue) == 0, "unit block rounded to 0");

	// a block heap's allocation from the tail stays in its block
	fresh_arenas();
	const uint32_t bh = c_block_init(0x100, 0x4000, 0x5000, 0x200, 0x200, 0);
	CHECK(blkh_alloc(B, bh, 1, -2) == 0x4FFE, "block tail alloc of 1 at 2");
	CHECK(blkh_alloc(B, bh, 3, -1) == 0x4FFB, "block tail alloc of 3 at 1");
	CHECK(block_whole(bh, 0x4000, 0x5000), "block heap whole after tail allocs");
	// a free block of one byte
	const uint32_t bh1 = c_block_init(0x100, 0x4000, 0x4005, 0x200, 0x200, 0);
	CHECK(blkh_alloc(B, bh1, 4, 4) == 0x4000 && blkh_allocatable(B, bh1, 4) == 1, "block allocatable of 1 byte");
	// the last block freed into a free one before it: the tail follows
	const uint32_t bh2 = c_block_init(0x100, 0x4000, 0x5000, 0x200, 0x200, 0);
	const uint32_t last = blkh_alloc(B, bh2, 0x100, -4);
	CHECK(last == 0x4F00, "block tail alloc 0x%x", last);
	blkh_free(B, bh2, last);
	CHECK(rd32(B, bh2 + 0x68) == rd32(B, bh2 + 0x64) && block_whole(bh2, 0x4000, 0x5000), "block tail after the last block's free");
	CHECK(blkh_alloc(B, bh2, 0x100, -4) == 0x4F00, "block tail alloc again");
	CHECK(block_whole(bh2, 0x4000, 0x5000), "block heap whole after the tail's reuse");
	// alignments past 4 GiB from a block at the top of memory
	{
		uint8_t* hb = B - 0xFFFF0000u;
		const uint32_t th = 0xFFFF0000u;
		oracle_base_init(hb, th, 0x424C4B48, 0xFFFF1000u, 0xFFFFF000u, 0);
		blkh_init(hb, th, 0xFFFF1000u, 0xFFFFF000u);
		blkh_add_tracking(hb, th, 0xFFFF0100u, 0x200);
		CHECK(blkh_alloc(hb, th, 0x10, 0x40000000) == 0, "block head alignment past 4 GiB");
		CHECK(blkh_allocatable(hb, th, 0x40000000) == 0, "block allocatable past 4 GiB");
		CHECK(blkh_alloc(hb, th, 0xFFFFFF00u, -4) == 0, "block tail size past its start");
		CHECK(blkh_total_free(hb, th) == 0xE000, "block untouched 0x%x", blkh_total_free(hb, th));
		CHECK(blkh_alloc(hb, th, 0x10, 0x1000) == 0xFFFF1000u, "block high alloc");
	}

	// a filled unit heap keeps its free list
	const uint32_t uh = unith_create(B, 0x20000, 0x2000, 24, 8, &us, &ue);
	oracle_base_init(B, uh, 0x554E5448, us, ue, GUEST_HEAP_OPT_FILL);
	const uint32_t n = unith_count_free(B, uh);
	CHECK(n == (ue - us) / 24 && n > 10, "unit blocks %u", n);
	std::vector<uint32_t> got;
	for (uint32_t m; (m = unith_alloc(B, uh, 0xAB)) != 0;)
		got.push_back(m);
	CHECK(got.size() == n && unith_count_free(B, uh) == 0, "unit all taken");
	for (uint32_t m : got)
		unith_free(B, uh, m, 0xCD);
	CHECK(unith_count_free(B, uh) == n, "unit all back: %u of %u", unith_count_free(B, uh), n);
	CHECK(B[got.back() + 4] == 0xCD && rd32(B, got.back()) == got[got.size() - 2], "unit filled then linked");
	unsigned back = 0;
	while (unith_alloc(B, uh, 0) != 0)
		back++;
	CHECK(back == n, "unit taken again: %u of %u", back, n);
}

// BENCH=1: an expanded heap's allocations and frees with a hundred or so
// blocks live, the old code against the C, in ns a call
static void bench()
{
	double best[2] = {1e9, 1e9};
	for (int rep = 0; rep < 10; rep++)
	for (int pass = 0; pass < 2; pass++)
	{
		fresh_arenas();
		oracle_set_fill(0, 0);
		uint32_t end = 0;
		uint32_t h;
		if (pass == 0)
			h = oracle_exp_create(0x1000, 0x30000, 0);
		else
		{
			h = exph_create(B, 0x1000, 0x30000, &end);
			oracle_base_init(B, h, 0x45585048, h + EXPH_HEADER_SIZE, end, 0);
		}
		uint32_t live[128] = {};
		s_rng = 12345;
		const unsigned calls = 2000000;
		const auto t0 = std::chrono::steady_clock::now();
		for (unsigned i = 0; i < calls; i++)
		{
			const unsigned slot = rnd() % 128;
			if (live[slot])
			{
				if (pass == 0)
					oracle_exp_free(h, live[slot]);
				else
					exph_free(B, h, live[slot], 0);
				live[slot] = 0;
			}
			else
			{
				const uint32_t sz = 16 + rnd() % 1024;
				const int32_t al = rnd() % 4 == 0 ? -32 : 4;
				live[slot] = pass == 0 ? oracle_exp_alloc(h, sz, al) : exph_alloc(B, h, sz, al, 0);
			}
		}
		const double ns = std::chrono::duration<double, std::nano>(std::chrono::steady_clock::now() - t0).count() / calls;
		if (ns < best[pass])
			best[pass] = ns;
	}
	printf("old %.1f ns a call, C %.1f\n", best[0], best[1]);
}

int main()
{
	uint8_t* a = (uint8_t*)malloc(ARENA + 0x100000);
	uint8_t* b = (uint8_t*)malloc(ARENA + 0x100000);
	// 1 MiB aligned, as the old code's host sums are the guest's on them
	A = (uint8_t*)(((uintptr_t)a + 0xFFFFF) & ~(uintptr_t)0xFFFFF);
	B = (uint8_t*)(((uintptr_t)b + 0xFFFFF) & ~(uintptr_t)0xFFFFF);
	if (getenv("BENCH"))
	{
		bench();
		return 0;
	}
	exp_runs(4000);
	frm_runs(3000);
	unit_runs(3000);
	block_runs(3000);
	block_whole_runs(1000);
	fixes();
	free(a);
	free(b);
	printf("expanded: %u heaps, %u blocks; frame: %u heaps, %u blocks; unit: %u heaps, %u blocks; block: %u heaps, %u blocks\n",
		s_heaps[0], s_allocs[0], s_heaps[1], s_allocs[1], s_heaps[2], s_allocs[2], s_heaps[3], s_allocs[3]);
	printf("%llu checks, %u failures\n", checks, failures);
	printf(failures ? "FAIL\n" : "PASS\n");
	return failures ? 1 : 0;
}
