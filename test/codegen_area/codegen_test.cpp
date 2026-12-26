// The guest's code generation area in C (codegen_area.c) against the old
// C++ (oracle_wrap.cpp): random writes into the area, ICInvalidateRange,
// icbi and OSCodegenCopy on two arenas holding the same bytes, the lines
// the recompiler is told to drop, every byte of the arenas and the area's
// copy compared after each call; then what the C does where the old code
// went wrong (a copy outside the area stopped the process and then copied
// anyway, a range ending at the top of memory looped for good, a whole-
// memory invalidation walked 134 million lines to find the area's).
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <vector>
#include <chrono>

extern "C" {
#include "Cafe/OS/libs/coreinit/codegen_area.h"
}
#include "oracle.h"

extern uint8_t* memory_base;

static const uint32_t AREA = 0x01000000;   // as the old code fixed it
static const uint32_t AT = 0x00100000;     // where the loader puts it
static const uint32_t ARENA = AT + AREA + 0x100000;
static uint8_t* A; // the oracle's guest memory
static uint8_t* B; // the C's
static unsigned failures;
static unsigned long long checks;

uint32_t oracle_code_space = AT;
static std::vector<uint32_t> s_old, s_new; // the lines dropped

void oracle_invalidated(uint32_t start, uint32_t end)
{
	if (end != start + 0x20)
		printf("old invalidation of 0x%x bytes\n", end - start);
	s_old.push_back(start);
}

static void c_invalidated(void*, uint32_t ea)
{
	s_new.push_back(ea);
}

static uint64_t s_rng = 0x2545F4914F6CDD1Dull;
static uint32_t rnd()
{
	s_rng ^= s_rng << 13;
	s_rng ^= s_rng >> 7;
	s_rng ^= s_rng << 17;
	return (uint32_t)(s_rng >> 16);
}

#define CHECK(c, ...) do { checks++; if (!(c)) { if (failures++ < 20) { printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } } while (0)

static uint32_t near_area()
{
	switch (rnd() % 4)
	{
	case 0: return AT + rnd() % 0x400;
	case 1: return AT + AREA - rnd() % 0x400;
	case 2: return AT - rnd() % 0x400;
	default: return AT + rnd() % AREA;
	}
}

int main()
{
	A = (uint8_t*)calloc(ARENA, 1);
	B = (uint8_t*)calloc(ARENA, 1);
	uint8_t* shadow = (uint8_t*)malloc(AREA);
	memory_base = A;
	codegen_area_t cg;
	memset(shadow, 0xA5, AREA); // what the copy held before: given out, it is the area's
	cg_init(&cg, shadow, AREA);
	uint32_t s, n;
	CHECK(!cg_range(&cg, &s, &n) && s == 0 && n == 0, "not given out yet");
	CHECK(cg_invalidate(&cg, B, AT, 0x100, c_invalidated, NULL) == 0 && !cg_icbi(&cg, B, AT, c_invalidated, NULL), "nothing before");
	uint32_t os, on;
	oracle_range(&os, &on);
	CHECK(cg_open(&cg, AT, AREA) && cg_range(&cg, &s, &n) && s == os && n == on, "the range: 0x%x 0x%x, C 0x%x 0x%x", os, on, s, n);

	unsigned dropped = 0;
	for (unsigned op = 0; op < 300000; op++)
	{
		s_old.clear();
		s_new.clear();
		const unsigned r = rnd() % 100;
		if (r < 35)
		{
			// the title writes code
			const uint32_t at = AT + rnd() % (AREA - 0x100);
			const uint32_t len = 1 + rnd() % 0x100;
			for (uint32_t k = 0; k < len; k++)
				A[at + k] = B[at + k] = (uint8_t)rnd();
			continue;
		}
		else if (r < 65)
		{
			const uint32_t start = near_area();
			const uint32_t size = rnd() % 4 == 0 ? rnd() % 0x10000 : rnd() % 0x200;
			oracle_ic_invalidate(start, size);
			cg_invalidate(&cg, B, start, size, c_invalidated, NULL);
		}
		else if (r < 85)
		{
			const uint32_t ea = near_area() & ~0x1Fu;
			oracle_icbi(ea);
			cg_icbi(&cg, B, ea, c_invalidated, NULL);
		}
		else
		{
			// within the area, from anywhere below it or in it
			const uint32_t size = rnd() % 0x400;
			const uint32_t dest = AT + rnd() % (AREA - size);
			// not over the destination: the old code's memcpy would not have it
			uint32_t src = rnd() % (AT + AREA - size);
			if (src < dest + size && dest < src + size)
				src = rnd() % (AT - size);
			oracle_stopped = false;
			oracle_copy(dest, src, size);
			CHECK(!oracle_stopped, "the old copy stopped");
			if (cg_holds(&cg, dest, size))
			{
				memmove(B + dest, B + src, size);
				cg_invalidate(&cg, B, dest, size, c_invalidated, NULL);
			}
		}
		CHECK(s_old == s_new, "op %u: %zu lines dropped, C %zu", op, s_old.size(), s_new.size());
		dropped += (unsigned)s_new.size();
		// the whole arenas now and then (each call above wrote little)
		if (op % 4096 == 0 && memcmp(A, B, ARENA) != 0)
		{
			CHECK(false, "op %u: guest memory differs", op);
			break;
		}
		if (failures > 20)
			break;
	}
	CHECK(memcmp(A, B, ARENA) == 0, "guest memory differs at the end");
	// the copies agree: the whole area invalidated drops the same lines (those
	// written and never invalidated), then none
	s_old.clear();
	s_new.clear();
	oracle_ic_invalidate(AT, AREA);
	cg_invalidate(&cg, B, AT, AREA, c_invalidated, NULL);
	CHECK(s_old == s_new && !s_new.empty(), "the whole area: %zu lines, C %zu", s_old.size(), s_new.size());
	s_old.clear();
	s_new.clear();
	oracle_ic_invalidate(AT, AREA);
	cg_invalidate(&cg, B, AT, AREA, c_invalidated, NULL);
	CHECK(s_old.empty() && s_new.empty(), "the whole area again: %zu lines, C %zu", s_old.size(), s_new.size());

	// the whole of memory: the area's lines only, at once
	A[AT + 0x40] ^= 1;
	B[AT + 0x40] ^= 1;
	s_old.clear();
	s_new.clear();
	auto t0 = std::chrono::steady_clock::now();
	oracle_ic_invalidate(0, 0xFFFFFF00u);
	auto t1 = std::chrono::steady_clock::now();
	cg_invalidate(&cg, B, 0, 0xFFFFFF00u, c_invalidated, NULL);
	auto t2 = std::chrono::steady_clock::now();
	CHECK(s_old == s_new && s_new.size() == 1 && s_new[0] == AT + 0x40, "all memory: %zu lines, C %zu", s_old.size(), s_new.size());
	printf("all of memory: old %.1f ms, C %.1f ms\n", std::chrono::duration<double, std::milli>(t1 - t0).count(),
		std::chrono::duration<double, std::milli>(t2 - t1).count());

	// a range ending at the top of memory, where the old loop went round for good
	CHECK(cg_invalidate(&cg, B, 0xFFFFFFC0u, 0x10, c_invalidated, NULL) == 0, "the top of memory");
	// a copy partly outside: refused, the area as it was
	CHECK(!cg_holds(&cg, AT + AREA - 0x10, 0x20) && !cg_holds(&cg, AT - 4, 8) && !cg_holds(&cg, 0xFFFFFFF0u, 0x20)
		&& cg_holds(&cg, AT, AREA) && !cg_holds(&cg, AT + 0x20, 0xFFFFFFF0u), "copies partly outside");
	// an icbi inside a line drops that line
	B[AT + 0x80] ^= 1;
	s_new.clear();
	CHECK(cg_icbi(&cg, B, AT + 0x93, c_invalidated, NULL) && s_new.size() == 1 && s_new[0] == AT + 0x80, "icbi inside a line");
	// an area at the top of memory: lines up to its end, a range past 4 GiB
	{
		codegen_area_t top;
		uint8_t* tb = B - 0xFFFF0000u;
		cg_init(&top, shadow, 0x1000);
		CHECK(cg_open(&top, 0xFFFF0000u, 0x1000), "the top area");
		memset(B, 0x5A, 0x1000);
		s_new.clear();
		CHECK(cg_invalidate(&top, tb, 0xFFFF0FC0u, 0x0000F100u, c_invalidated, NULL) == 2 && s_new[0] == 0xFFFF0FC0u && s_new[1] == 0xFFFF0FE0u,
			"the top area's last lines: %zu", s_new.size());
	}
	// an area larger than its copy, or not on lines, is not given out
	codegen_area_t small;
	cg_init(&small, shadow, 0x1000);
	CHECK(!cg_open(&small, AT, 0x2000) && !cg_open(&small, AT + 4, 0x800) && cg_open(&small, AT, 0x1000), "the area's bounds");

	free(A);
	free(B);
	free(shadow);
	printf("%u lines dropped\n", dropped);
	printf("%llu checks, %u failures\n", checks, failures);
	printf(failures ? "FAIL\n" : "PASS\n");
	return failures ? 1 : 0;
}
