// A GX2 fetch shader built in C (src/Cafe/OS/libs/gx2/gx2_fetch.c) against
// Cemu's C++ as it was (oracle_fetch.inc): random attribute descriptions -
// every attribute format the table has, signed, integer and float formats,
// every endian swap and its default, per-vertex and per-instance indices
// with divisors new, repeated and past the two there is room for, buffers,
// offsets and destination selects past their fields - for every count from
// none to 40 to the same program, the same GX2FetchShader and size. An
// attribute format past the table, which the C++ read past it, fetches
// format 0. The pixel shader's stack entries are the second byte of its
// resources register, where the C++ shifted the stored word before swapping
// it and so read 0 for every shader.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include "Cafe/OS/libs/gx2/gx2_fetch.h"
#include "oracle.h"

static int s_failed;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); if (++s_failed > 20) exit(1); } } while (0)

static uint64_t s_rng = 0x6A09E667F3BCC908ull;
static uint32_t Rnd()
{
	s_rng ^= s_rng << 13;
	s_rng ^= s_rng >> 7;
	s_rng ^= s_rng << 17;
	return (uint32_t)(s_rng >> 16);
}

static void Put(uint8_t* s, uint32_t at, uint32_t v)
{
	s[at] = (uint8_t)(v >> 24);
	s[at + 1] = (uint8_t)(v >> 16);
	s[at + 2] = (uint8_t)(v >> 8);
	s[at + 3] = (uint8_t)v;
}

static uint32_t Get(const uint8_t* s, uint32_t at)
{
	return ((uint32_t)s[at] << 24) | ((uint32_t)s[at + 1] << 16) | ((uint32_t)s[at + 2] << 8) | s[at + 3];
}

// the test's guest memory: two fetch shaders, two programs, descriptions
static uint8_t s_mem[0x8000];

static void Describe(uint8_t* a, bool inTable)
{
	static const uint32_t kHigh[] = {0, 0x100, 0x200, 0x300, 0x800, 0xA00, 0x900, 0xB00};
	for (int i = 0; i < 0x20; i++)
		a[i] = (uint8_t)Rnd();
	Put(a, 0x00, Rnd() % 4 ? Rnd() % 32 : Rnd());
	Put(a, 0x04, Rnd() % 4 ? Rnd() % 16 : Rnd());
	Put(a, 0x08, Rnd() % 4 ? Rnd() % 256 : Rnd());
	const uint32_t f = inTable ? Rnd() % 20 : 20 + Rnd() % 44;
	Put(a, 0x0C, f | kHigh[Rnd() % 8]);
	Put(a, 0x10, Rnd() % 8 ? Rnd() % 2 : Rnd() % 4);
	static const uint32_t kDiv[] = {1, 2, 3, 4, 0, 7};
	Put(a, 0x14, kDiv[Rnd() % 6]);
	Put(a, 0x18, Rnd() % 2 ? 0x00010203 : Rnd());
	Put(a, 0x1C, Rnd() % 4 ? Rnd() % 4 : Rnd() % 8);
}

int main()
{
	oracle_set_base(s_mem);
	uint8_t* fsC = s_mem;
	uint8_t* fsO = s_mem + 0x100;
	uint8_t* progC = s_mem + 0x200;
	uint8_t* progO = s_mem + 0x1200;
	uint8_t* desc = s_mem + 0x2200;
	uint32_t shaders = 0, divisorsFull = 0;
	for (uint32_t c = 0; c <= 1000; c++)
		CHECK(gx2fs_size(c) == oracle_size(c));
	for (uint32_t r = 0; r < 40000 && !s_failed; r++)
	{
		const uint32_t n = Rnd() % 41;
		for (uint32_t i = 0; i < n; i++)
			Describe(desc + i * 0x20, true);
		memset(fsC, 0xEE, 0x20);
		memset(fsO, 0x77, 0x20);
		memset(progC, 0xEE, 0x1000);
		memset(progO, 0xEE, 0x1000);
		gx2fs_init(fsC, progC, (uint32_t)(progO - s_mem), n, desc);
		oracle_init(fsO, progO, n, desc);
		CHECK(memcmp(fsC, fsO, 0x20) == 0);
		CHECK(memcmp(progC, progO, 0x1000) == 0); // nothing past the program either
		CHECK(Get(fsC, 0x08) == gx2fs_size(n));
		if (Get(fsC, 0x14) == 2)
			divisorsFull++;
		shaders++;
	}
	printf("gx2_fetch: %u fetch shaders, %u with both divisors\n", shaders, divisorsFull);
	CHECK(divisorsFull > 1000);
	// formats past the table fetch format 0
	{
		Describe(desc, false);
		gx2fs_init(fsC, progC, 0x200, 1, desc);
		uint32_t w1;
		memcpy(&w1, progC + 16 + 4, 4);
		CHECK(((w1 >> 22) & 0x3F) == 0);
	}
	// the pixel shader's stack entries: the second byte
	{
		uint8_t ps[0xE8];
		memset(ps, 0, sizeof(ps));
		Put(ps, 0, 0x00000304); // 4 registers, 3 stack entries, as stored
		CHECK(gx2fs_ps_stack_entries(Get(ps, 0)) == 3);
		CHECK(oracle_ps_stack(ps) == 0); // what the C++ read
	}
	if (s_failed)
	{
		printf("gx2_fetch_test: %d failed\n", s_failed);
		return 1;
	}
	printf("gx2_fetch_test: all passed\n");
	return 0;
}
