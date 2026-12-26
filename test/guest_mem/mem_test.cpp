// coreinit's memory calls in C (src/Cafe/OS/libs/coreinit/guest_mem.c)
// against the C++ they replace (oracle_wrap.cpp): the cache lines of random
// ranges as the old flush told the buffer cache, zeroed lines, the locked
// cache's range check, and copies, moves and fills to the same bytes; and,
// in a guest space of 4 GiB (its first MiB and last 64 KiB in use, a page
// past it that faults), what the old one did past the end - lines wrapped
// round to a length past it, a range check wrapped round to true, copies
// and fills past the space - cut at the end.
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#ifdef _WIN32
#include <windows.h>
#else
#include <sys/mman.h>
#endif

#include "oracle.h"
extern "C" {
#include "Cafe/OS/libs/coreinit/guest_mem.h"
}

enum : uint32_t { ARENA = 0x100000 };
static uint8_t* g_a;
static uint8_t* g_b;
static unsigned g_checks, g_fail;
static uint64_t g_rng = 0x6A09E667F3BCC909ull;

static uint32_t rnd()
{
	g_rng ^= g_rng << 13;
	g_rng ^= g_rng >> 7;
	g_rng ^= g_rng << 17;
	return (uint32_t)(g_rng >> 16);
}

static void check(bool ok, const char* what, uint32_t x = 0, uint32_t y = 0)
{
	g_checks++;
	if (!ok)
	{
		if (g_fail < 20)
			printf("FAIL %s 0x%x 0x%x\n", what, x, y);
		g_fail++;
	}
}

static bool same() { return memcmp(g_a, g_b, ARENA) == 0; }

static void scribble()
{
	for (uint32_t k = 0; k < ARENA; k++)
		g_a[k] = g_b[k] = (uint8_t)rnd();
}

// a range that does not wrap round the 4 GiB
static void range(uint32_t* addr, uint32_t* size)
{
	switch (rnd() % 4)
	{
	case 0: *addr = rnd() % 0x100; *size = rnd() % 0x100; break;
	case 1: *addr = rnd() << 8 | rnd() % 0x100; *size = rnd() % 0x10000; break;
	case 2: *addr = rnd() << 8 | rnd() % 0x100; *size = 0; break;
	default: *addr = rnd() << 8 | rnd() % 0x100; *size = rnd() << 4; break;
	}
	if ((uint64_t)*addr + *size + 31 >= ((uint64_t)1 << 32))
		*size = 0xFFFFFFFFu - 31 - *addr;
}

static void lines()
{
	for (unsigned t = 0; t < 200000; t++)
	{
		uint32_t addr, size, fa, fs, start;
		range(&addr, &size);
		oracle_flush(addr, size);
		unsigned n = oracle_flushed(&fa, &fs);
		uint32_t len = gmem_lines(addr, size, &start);
		check(n == 1 && fa == start && fs == len, "lines", addr, size);
	}
	// zeroing them in the arena
	scribble();
	for (unsigned t = 0; t < 20000; t++)
	{
		uint32_t addr = rnd() % (ARENA - 0x2000), size = rnd() % 0x1000, fa, fs, start;
		if (rnd() % 8 == 0)
			size = 0;
		oracle_zero(addr, size);
		unsigned n = oracle_flushed(&fa, &fs);
		uint32_t len = gmem_lines(addr, size, &start);
		if (len)
			memset(g_b + start, 0, len);
		check(n == (len ? 1u : 0u) && (!n || (fa == start && fs == len)), "zero flush", addr, size);
		if (t % 500 == 0)
			check(same(), "zero", addr, size);
		if (t % 2000 == 0)
			scribble();
	}
	check(same(), "zero at the end");
}

static void dc_valid()
{
	static const uint32_t edges[] = { 0, 1, 0x1F, 0x20, 0xE7FFFFFFu, 0xE8000000u, 0xE8000001u, 0xEBFFFFFFu, 0xEC000000u, 0xEC000001u, 0x04000000u, 0x03FFFFFFu, 0xFFFFFFFFu };
	const unsigned ne = sizeof(edges) / sizeof(edges[0]);
	for (unsigned i = 0; i < ne; i++)
		for (unsigned j = 0; j < ne; j++)
		{
			uint32_t s = edges[i], r = edges[j];
			if ((uint64_t)s + r - (r ? 1 : 0) < ((uint64_t)1 << 32))
				check(gmem_dc_valid(s, r) == oracle_dc_valid(s, r), "dc valid edges", s, r);
		}
	for (unsigned t = 0; t < 200000; t++)
	{
		uint32_t s = 0xE6000000u + (rnd() << 4) % 0x08000000u, r = rnd() % 0x05000000u;
		if ((uint64_t)s + r - (r ? 1 : 0) < ((uint64_t)1 << 32))
			check(gmem_dc_valid(s, r) == oracle_dc_valid(s, r), "dc valid", s, r);
	}
}

static void copies()
{
	scribble();
	for (unsigned t = 0; t < 40000; t++)
	{
		uint32_t size = rnd() % 0x2000, dst = rnd() % (ARENA - size), src = rnd() % (ARENA - size), fa, fs;
		uint32_t value = rnd();
		unsigned kind = rnd() % 6;
		uint32_t n = 0;
		bool flush = false;
		// memcpy's are apart (the old one's memcpy of an overlap was undefined)
		if (kind == 0 && (uint64_t)(dst > src ? dst - src : src - dst) < size)
			kind = 1;
		switch (kind)
		{
		case 0: oracle_memcpy(dst, src, size); n = gmem_move(g_b, dst, src, size); flush = n != 0; break;
		case 1: oracle_memmove(dst, src, size); n = gmem_move(g_b, dst, src, size); flush = n != 0; break;
		case 2: oracle_block_move(dst, src, size, true); n = gmem_move(g_b, dst, src, size); flush = n != 0; break;
		case 3: oracle_block_move(dst, src, size, false); n = gmem_move(g_b, dst, src, size); break;
		case 4: oracle_block_set(dst, value, size); n = gmem_set(g_b, dst, (int)(value & 0xFF), size); break;
		default: oracle_memset(dst, value, size); n = gmem_set(g_b, dst, (int)value, size); break;
		}
		check(n == size, "copy count", dst, size);
		unsigned f = oracle_flushed(&fa, &fs);
		check(f == (flush ? 1u : 0u) && (!f || (fa == dst && fs == n)), "copy flush", dst, size);
		if (t % 400 == 0)
			check(same(), "copies", kind, size);
	}
	check(same(), "copies at the end");
}

static uint8_t* g_space;

static bool map_space()
{
	const uint64_t space = (uint64_t)1 << 32;
#ifdef _WIN32
	g_space = (uint8_t*)VirtualAlloc(nullptr, space + 0x10000, MEM_RESERVE, PAGE_NOACCESS);
	return g_space && VirtualAlloc(g_space, ARENA, MEM_COMMIT, PAGE_READWRITE) && VirtualAlloc(g_space + 0xFFFF0000u, 0x10000, MEM_COMMIT, PAGE_READWRITE);
#else
	void* p = mmap(nullptr, space + 0x10000, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
	if (p == MAP_FAILED)
		return false;
	g_space = (uint8_t*)p;
	return mprotect(g_space, ARENA, PROT_READ | PROT_WRITE) == 0 && mprotect(g_space + 0xFFFF0000u, 0x10000, PROT_READ | PROT_WRITE) == 0;
#endif
}

static void past_the_end()
{
	uint32_t start, len;
	// lines running past the end: the old one's length wrapped round
	len = gmem_lines(0xFFFFFFF0u, 0x100, &start);
	check(start == 0xFFFFFFE0u && len == 0x20, "lines to the end", start, len);
	len = gmem_lines(0xFFFFFFFFu, 1, &start);
	check(start == 0xFFFFFFE0u && len == 0x20, "last byte's line", start, len);
	len = gmem_lines(0x100, 0xFFFFFFF0u, &start);
	check(start == 0x100 && len == 0xFFFFFF00u, "nearly all of it", start, len);
	len = gmem_lines(0, 0xFFFFFFFFu, &start);
	check(start == 0 && len == 0xFFFFFFE0u, "all of it", start, len);
	len = gmem_lines(0x40, 0, &start);
	check(start == 0x40 && len == 0, "none at a line's start", start, len);
	len = gmem_lines(0x41, 0, &start);
	check(start == 0x40 && len == 0x20, "one off a line's start", start, len);
	// the range check wrapped round to true
	check(oracle_dc_valid(0xE8000010u, 0xFFFFFFF1u) && !gmem_dc_valid(0xE8000010u, 0xFFFFFFF1u), "dc valid wrapped");
	check(!gmem_dc_valid(0xEBFFFFF0u, 0x20), "dc valid past the end");
	check(gmem_dc_valid(0xEBFFFFF0u, 0x10), "dc valid to the end");
	check(!gmem_dc_valid(0xE8000000u, 0), "dc valid none at the start");
	// fit
	check(gmem_fit(0xFFFFFFF0u, 0x100) == 0x10, "fit");
	check(gmem_fit(0, 0xFFFFFFFFu) == 0xFFFFFFFFu, "fit all");
	check(gmem_fit(0xFFFFFFFFu, 0xFFFFFFFFu) == 1, "fit one");
	check(gmem_fit(0x1000, 0x100) == 0x100, "fit inside");
	if (!map_space())
	{
		check(false, "no 4 GiB space");
		return;
	}
	// copies and fills past the end stop there (a page past it faults)
	for (uint32_t k = 0; k < 0x1000; k++)
		g_space[0x1000 + k] = (uint8_t)k;
	memset(g_space + 0xFFFF0000u, 0xEE, 0x10000);
	check(gmem_move(g_space, 0xFFFFFFF8u, 0x1000, 0x800) == 8, "move to the end");
	check(memcmp(g_space + 0xFFFFFFF8u, g_space + 0x1000, 8) == 0 && g_space[0xFFFFFFF7u] == 0xEE, "moved bytes");
	check(gmem_move(g_space, 0x2000, 0xFFFFFFF0u, 0x800) == 0x10, "move from the end");
	check(memcmp(g_space + 0x2000, g_space + 0xFFFFFFF0u, 0x10) == 0 && g_space[0x2010] == 0, "moved from the end");
	check(gmem_set(g_space, 0xFFFFFFFCu, 0x5A, 0x10000) == 4, "set to the end");
	check(g_space[0xFFFFFFFFu] == 0x5A && g_space[0xFFFFFFFCu] == 0x5A && g_space[0xFFFFFFFBu] == 3, "set bytes");
	len = gmem_lines(0xFFFFFFC1u, 0x1000, &start);
	memset(g_space + start, 0, len);
	check(start == 0xFFFFFFC0u && len == 0x40 && g_space[0xFFFFFFBFu] == 0xEE, "zero to the end");
}

int main()
{
	g_a = (uint8_t*)calloc(1, ARENA);
	g_b = (uint8_t*)calloc(1, ARENA);
	oracle_set_base(g_a);
	lines();
	dc_valid();
	copies();
	past_the_end();
	free(g_a);
	free(g_b);
	printf("%u checks, %s\n", g_checks, g_fail ? "FAIL" : "PASS");
	return g_fail ? 1 : 0;
}
