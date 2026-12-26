// The guest's IPC buffer pool in C (ipc_buf.c) against the old C++
// (oracle_wrap.cpp): pools of random places and sizes made, emptied and
// filled again by the same calls on two arenas holding the same bytes,
// every result and every byte compared after each call. Where the old code
// stopped the process (a pool whose fifo pointers take more than one entry,
// a pool too small, an entry size of 0, an allocation past an entry's size,
// a free of an entry not the pool's or of one too many), the C alone: it
// keeps the pool whole and refuses the call.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <vector>
#include <set>

extern "C" {
#include "Cafe/OS/libs/coreinit/ipc_buf.h"
}
#include "oracle.h"

extern uint8_t* memory_base;

static const uint32_t ARENA = 0x40000;
static uint8_t* A; // the oracle's guest memory
static uint8_t* B; // the C's
static unsigned failures;
static unsigned long long checks;
static unsigned s_pools, s_stopped, s_allocs;

static uint64_t s_rng = 0x2545F4914F6CDD1Dull;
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
	oracle_stopped = false;
}

static uint32_t rd32(const uint8_t* p)
{
	return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
}

// the C's pool, its entries all taken and given back: each once, of the
// pool's size and place, after the fifo's pointers and inside the area
static void c_pool_whole(uint32_t area, uint32_t size, uint32_t pool, uint32_t count, uint32_t entry_size)
{
	const uint32_t esize = rd32(B + pool + 0x14);
	CHECK(esize >= entry_size && esize % 0x40 == 0, "entry size 0x%x for 0x%x", esize, entry_size);
	const uint32_t first = rd32(B + pool + 0x20);
	CHECK(first >= pool + IPCBUF_HEADER_SIZE + (uint64_t)rd32(B + pool + 0x24), "entries after the pointers");
	std::set<uint32_t> got;
	for (uint32_t i = 0; i < count + 2; i++)
	{
		const uint32_t e = ipcbuf_alloc(B, pool, entry_size);
		if (!e)
			break;
		CHECK(e >= first && (e - first) % esize == 0 && (uint64_t)e + esize <= (uint64_t)area + size, "entry 0x%x", e);
		got.insert(e);
	}
	CHECK(got.size() == count, "%zu entries of %u", got.size(), count);
	CHECK(ipcbuf_alloc(B, pool, 1) == 0, "an entry past the last");
	for (uint32_t e : got)
		CHECK(ipcbuf_free(B, pool, e) == 0, "free 0x%x", e);
	CHECK(ipcbuf_free(B, pool, *got.begin()) == -8, "a free of one too many");
	CHECK(ipcbuf_free(B, pool, first + 4) == -4 && ipcbuf_free(B, pool, first - esize) == -4
		&& ipcbuf_free(B, pool, first + count * esize) == -4, "frees of entries not the pool's");
	CHECK(ipcbuf_alloc(B, pool, esize + 1) == 0, "an allocation past an entry's size");
	uint32_t again = 0;
	while (ipcbuf_alloc(B, pool, esize))
		again++;
	CHECK(again == count, "taken again: %u of %u", again, count);
}

static void runs(unsigned n)
{
	for (unsigned run = 0; run < n; run++)
	{
		fresh_arenas();
		const uint32_t area = 0x100 + rnd() % 0x1000;
		uint32_t size = rnd() % 4 == 0 ? rnd() % 0x200 : rnd() % (ARENA - area - 0x100);
		uint32_t entry_size;
		switch (rnd() % 5)
		{
		case 0: entry_size = rnd() % 0x40; break;
		case 1: entry_size = 0x880; break;
		case 2: entry_size = 0x2C0; break;
		default: entry_size = rnd() % 0x4000; break;
		}
		if (rnd() % 40 == 0)
			entry_size = 0xFFFFFFF0u - rnd() % 0x20;
		const uint32_t ukn = rnd() % 2;
		uint32_t on = 0, cn = 0;
		// an entry size rounding to 0: the old code divided by it
		const uint32_t po = ((entry_size + 0x3F) & ~0x3Fu) == 0 ? 0 : oracle_create(area, size, entry_size, ukn, &on);
		const uint32_t pc = ipcbuf_create(B, area, size, entry_size, ukn, &cn);
		if (oracle_stopped || ((entry_size + 0x3F) & ~0x3Fu) == 0)
		{
			s_stopped++;
			if (pc)
				c_pool_whole(area, size, pc, cn, entry_size);
			else
				CHECK(cn == 0, "a pool refused, %u entries", cn);
			continue;
		}
		CHECK(po == pc && on == cn, "create(0x%x, 0x%x, 0x%x): 0x%x %u, C 0x%x %u", area, size, entry_size, po, on, pc, cn);
		if (!same_arenas("create", run, 0) || !pc)
			continue;
		s_pools++;
		std::vector<uint32_t> live, given;
		for (unsigned op = 1; op <= 300; op++)
		{
			const unsigned r = rnd() % 100;
			if (r < 50)
			{
				// within an entry's size: past it the old code stopped the process
				const uint32_t sz = rnd() % ((entry_size + 0x3F) & ~0x3Fu) + (rnd() % 8 == 0);
				if (sz > ((entry_size + 0x3F) & ~0x3Fu))
				{
					// the C alone, the pool left as it was
					CHECK(ipcbuf_alloc(B, pc, sz) == 0, "an allocation of 0x%x past the entry size", sz);
					if (!same_arenas("alloc past the entry size", run, op))
						break;
					continue;
				}
				const uint32_t eo = oracle_alloc(po, sz);
				const uint32_t ec = ipcbuf_alloc(B, pc, sz);
				CHECK(eo == ec, "alloc 0x%x: 0x%x, C 0x%x", sz, eo, ec);
				if (ec)
					live.push_back(ec);
				s_allocs += ec != 0;
			}
			else if (!live.empty())
			{
				const size_t i = rnd() % live.size();
				const int32_t ro = oracle_free(po, live[i]);
				const int32_t rc = ipcbuf_free(B, pc, live[i]);
				CHECK(ro == rc, "free: %d, C %d", ro, rc);
				live[i] = live.back();
				live.pop_back();
			}
			if (oracle_stopped)
			{
				CHECK(false, "the old code stopped on a call the C was compared on");
				break;
			}
			if (!same_arenas("pool", run, op))
				break;
		}
		// the C's pool, emptied and filled again
		for (uint32_t e : live)
			ipcbuf_free(B, pc, e);
		c_pool_whole(area, size, pc, cn, (entry_size + 0x3F) & ~0x3Fu);
	}
}

int main()
{
	uint8_t* a = (uint8_t*)malloc(ARENA + 0x100000);
	uint8_t* b = (uint8_t*)malloc(ARENA + 0x100000);
	A = (uint8_t*)(((uintptr_t)a + 0xFFFFF) & ~(uintptr_t)0xFFFFF);
	B = (uint8_t*)(((uintptr_t)b + 0xFFFFF) & ~(uintptr_t)0xFFFFF);
	runs(6000);

	// the layout of the console's pool seen in a title (at 0x1011FF40, entries
	// of 0x2C0): 30 entries' pointers, 29 entries after them
	fresh_arenas();
	uint32_t n = 0;
	const uint32_t pool = ipcbuf_create(B, 0x1000, 0x6C + 30 * 0x2C0, 0x2C0, 1, &n);
	CHECK(pool == 0x1000 && n == 29 && rd32(B + pool + 0x24) == 0x78 && rd32(B + pool + 0x20) == 0x1000 + 0x6C + 0x78
		&& rd32(B + pool + 0x1C) == 29 && rd32(B + pool) == IPCBUF_MAGIC && rd32(B + pool + 0x38) == 0x1000 + 0x6C,
		"the console's layout: %u entries", n);
	// an area past the guest's last byte, or none
	CHECK(ipcbuf_create(B, 0, 0x1000, 0x40, 0, &n) == 0 && n == 0, "no area");
	CHECK(ipcbuf_create(B, 0xFFFFF000u, 0x2000, 0x40, 0, &n) == 0 && n == 0, "an area past 4 GiB");
	// a bad pool
	memset(B + 0x8000, 0, 0x100);
	CHECK(ipcbuf_alloc(B, 0x8000, 4) == 0 && ipcbuf_free(B, 0x8000, 0x8100) == -4, "a pool of no magic");

	free(a);
	free(b);
	printf("%u pools compared (%u allocations), %u the old code stopped on\n", s_pools, s_allocs, s_stopped);
	printf("%llu checks, %u failures\n", checks, failures);
	printf(failures ? "FAIL\n" : "PASS\n");
	return failures ? 1 : 0;
}
