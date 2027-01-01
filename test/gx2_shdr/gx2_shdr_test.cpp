// gx2_shdr.c (the words GX2's shader setters, shader mode, uniform
// registers and uniform blocks write) against the C++ it replaces
// (oracle_wrap.cpp)
#include <stdio.h>
#include <string.h>
#include <stdint.h>

#include "Cafe/OS/libs/gx2/gx2_shdr.h"
#include "oracle.h"

static int s_fail;
static int s_checks;

#define CHECK(c, ...) do { s_checks++; if (!(c)) { s_fail++; if (s_fail < 40) { printf("FAIL %s:%d ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } } while (0)

static uint32_t s_rng = 0x2468ACE1;
static uint32_t rnd(void)
{
	s_rng ^= s_rng << 13;
	s_rng ^= s_rng >> 17;
	s_rng ^= s_rng << 5;
	return s_rng;
}

static void put_be(uint8_t* p, uint32_t v)
{
	p[0] = (uint8_t)(v >> 24);
	p[1] = (uint8_t)(v >> 16);
	p[2] = (uint8_t)(v >> 8);
	p[3] = (uint8_t)v;
}

static uint32_t small(uint32_t most)
{
	// mostly within range, sometimes past it, now and then anything
	uint32_t r = rnd() % 16;
	if (r < 12)
		return rnd() % (most + 1);
	if (r < 15)
		return most + 1 + rnd() % 8;
	return rnd();
}

static const uint32_t A = 0x1000;

static void fill(uint32_t bytes)
{
	uint8_t* m = oracle_memory() + A;
	for (uint32_t i = 0; i < bytes; i++)
		m[i] = (uint8_t)rnd();
}

// a program pointer of nothing (so the GX2R buffer's is taken) or some
static void program(uint32_t ptr_at, uint32_t rbuf_at)
{
	uint8_t* m = oracle_memory() + A;
	put_be(m + ptr_at, (rnd() & 1) ? 0 : (rnd() & ~0xFFu));
	if (rnd() & 1)
		put_be(m + rbuf_at + 12, rnd() & ~0xFFu);
}

static void compare(const char* what, uint32_t on, const uint32_t* ow, uint32_t cn, const uint32_t* cw, uint32_t iter)
{
	CHECK(on == cn, "%s %u: words %u/%u", what, iter, on, cn);
	for (uint32_t i = 0; i < on && i < cn; i++)
		CHECK(ow[i] == cw[i], "%s %u: word %u %08x/%08x", what, iter, i, ow[i], cw[i]);
}

static void test_fs(void)
{
	uint32_t ow[64], cw[GX2SH_FS_WORDS];
	for (uint32_t iter = 0; iter < 20000; iter++)
	{
		fill(0x20);
		uint32_t on = oracle_fs(A, ow);
		uint32_t cn = gx2sh_fs_words(cw, oracle_memory() + A);
		compare("fs", on, ow, cn, cw, iter);
	}
}

static void test_vs(void)
{
	static uint32_t ow[512], cw[GX2SH_VS_MAX];
	uint8_t* m = oracle_memory() + A;
	for (uint32_t iter = 0; iter < 40000; iter++)
	{
		fill(0x134);
		put_be(m + 0x0C, small(10));
		put_be(m + 0x40, (rnd() & 3) ? small(32) : 0);
		put_be(m + 0xD8, rnd() % 5);
		put_be(m + 0x110, (rnd() & 1) ? 0 : rnd());
		program(0xD4, 0x124);
		uint32_t size;
		uint32_t addr = gx2sh_vs_program(m, &size);
		uint32_t on = oracle_vs(A, ow);
		uint32_t cn = gx2sh_vs_words(cw, m, oracle_phys(addr));
		CHECK(cn <= GX2SH_VS_MAX, "vs %u words", cn);
		compare("vs", on, ow, cn, cw, iter);
	}
}

static void test_ps(void)
{
	static uint32_t ow[512], cw[GX2SH_PS_MAX];
	uint8_t* m = oracle_memory() + A;
	for (uint32_t iter = 0; iter < 40000; iter++)
	{
		fill(0xE8);
		put_be(m + 0x10, small(0x20));
		program(0xA8, 0xD8);
		uint32_t size;
		uint32_t addr = gx2sh_ps_program(m, &size);
		uint32_t on = oracle_ps(A, ow);
		uint32_t cn = gx2sh_ps_words(cw, m, oracle_phys(addr));
		CHECK(cn <= GX2SH_PS_MAX, "ps %u words", cn);
		compare("ps", on, ow, cn, cw, iter);
	}
}

static void test_gs(void)
{
	static uint32_t ow[512], cw[GX2SH_GS_MAX];
	uint8_t* m = oracle_memory() + A;
	for (uint32_t iter = 0; iter < 40000; iter++)
	{
		fill(0xC0);
		put_be(m + 0x1C, (rnd() & 3) ? small(10) : 0);
		put_be(m + 0x8C, (rnd() & 1) ? 0 : rnd());
		program(0x50, 0xA0);
		program(0x58, 0xB0);
		uint32_t size, copy_size;
		uint32_t addr = gx2sh_gs_program(m, &size);
		uint32_t copy = gx2sh_gs_copy_program(m, &copy_size);
		uint32_t on = oracle_gs(A, ow);
		uint32_t cn = gx2sh_gs_words(cw, m, oracle_phys(addr), oracle_phys(copy));
		CHECK(cn <= GX2SH_GS_MAX, "gs %u words", cn);
		compare("gs", on, ow, cn, cw, iter);
	}
}

static void test_cs(void)
{
	uint32_t ow[64], cw[GX2SH_CS_WORDS];
	uint8_t* m = oracle_memory() + A;
	for (uint32_t iter = 0; iter < 20000; iter++)
	{
		fill(0x84);
		program(0x34, 0x74);
		uint32_t size;
		uint32_t addr = gx2sh_cs_program(m, &size);
		uint32_t on = oracle_cs(A, ow);
		uint32_t cn = gx2sh_cs_words(cw, m, oracle_phys(addr));
		compare("cs", on, ow, cn, cw, iter);
	}
}

static void test_mode(void)
{
	uint32_t ow[64], cw[GX2SH_MODE_MAX], a[6];
	for (uint32_t iter = 0; iter < 100000; iter++)
	{
		uint32_t mode = rnd() % 5;
		uint32_t sdk = (rnd() & 1) ? 21103 : 21104 + rnd() % 3;
		int inv;
		for (uint32_t i = 0; i < 6; i++)
			a[i] = (i & 1) ? small(0xFFF) : small(0xFF);
		uint32_t on = oracle_mode(mode, a, sdk, ow, &inv);
		uint32_t cn = gx2sh_mode_words(cw, mode, a[0], a[1], a[2], a[3], a[4], a[5], mode != 3 && sdk >= 21104);
		CHECK(cn <= GX2SH_MODE_MAX, "mode %u words", cn);
		compare("mode", on, ow, cn, cw, iter);
	}
}

static void test_ureg(void)
{
	static uint32_t ow[0x1000];
	for (uint32_t iter = 0; iter < 50000; iter++)
	{
		uint32_t base = (rnd() & 1) ? 0x400 : 0;
		uint32_t offset = rnd() % 0x400;
		uint32_t size = rnd() % (0x400 - offset + 1);
		if ((iter & 15) == 0)
			offset |= 0x8000;
		int skip;
		uint32_t count = gx2sh_ureg_count(base, offset, size, &skip);
		uint32_t on = oracle_ureg(base, offset, size, 0x8000, ow);
		if (skip)
		{
			CHECK(on == 0, "ureg special wrote %u", on);
			continue;
		}
		CHECK(on == count + 2, "ureg %x+%x words %u, %u", offset, size, on, count + 2);
	}
	int skip;
	// past the 1024 of a stage: the other stage's, never past the ALU constants
	CHECK(gx2sh_ureg_count(0, 0x3F0, 0x20, &skip) == 0x20 && !skip, "into the vertex constants");
	CHECK(gx2sh_ureg_count(0x400, 0x3F0, 0x20, &skip) == 0x10, "past the ALU constants %x", gx2sh_ureg_count(0x400, 0x3F0, 0x20, &skip));
	CHECK(gx2sh_ureg_count(0x400, 0x400, 4, &skip) == 0, "at the end");
	CHECK(gx2sh_ureg_count(0x400, 0x7FFF, 0xFFFFFFFF, &skip) == 0 && !skip, "far past");
	CHECK(gx2sh_ureg_count(0, 0, 0xFFFFFFFF, &skip) == 0x800, "the whole of them %x", gx2sh_ureg_count(0, 0, 0xFFFFFFFF, &skip));
	CHECK(gx2sh_ureg_count(0, 0x3FE, 0x10, &skip) == 0x10, "odd offset");
	CHECK(gx2sh_ureg_count(0x400, 0x3FE, 0x10, &skip) == 0, "odd offset at the end %x", gx2sh_ureg_count(0x400, 0x3FE, 0x10, &skip));
	CHECK(gx2sh_ureg_count(0, 0x10, 7, &skip) == 4, "size a multiple of 4");
	CHECK(gx2sh_ureg_count(0, 0x8000, 4, &skip) == 0 && skip, "special");
}

static void test_ublock(void)
{
	static const uint32_t bases[3] = { 0x7E0, 0x250, 0xCB0 };
	uint32_t ow[64], cw[GX2SH_UBLOCK_WORDS];
	uint8_t* m = oracle_memory();
	for (uint32_t iter = 0; iter < 50000; iter++)
	{
		uint32_t stage = rnd() % 4;
		uint32_t index = rnd() % 20;
		uint32_t addr = rnd();
		uint32_t size = (rnd() & 7) ? rnd() % 0x10000 : rnd();
		if (stage == 3)
		{
			// a GX2R buffer at 0x2000, the offset within it
			uint32_t es = rnd() % 64, ec = rnd() % 1024;
			put_be(m + 0x2004, es);
			put_be(m + 0x2008, ec);
			put_be(m + 0x200C, addr & ~0xFFu);
			uint32_t bsize = es * ec;
			uint32_t offset = bsize ? rnd() % bsize : 0;
			uint32_t on = oracle_ublock(3, index, 0x2000, offset, ow);
			uint32_t cn = gx2sh_ublock_words(cw, bases[0], index, oracle_phys((addr & ~0xFFu) + offset), bsize - offset);
			if (index < 16)
				compare("gx2r ublock", on, ow, cn, cw, iter);
			else
				CHECK(cn == 0, "gx2r ublock index %u", index);
			continue;
		}
		uint32_t on = oracle_ublock(stage, index, addr, size, ow);
		uint32_t cn = gx2sh_ublock_words(cw, bases[stage], index, oracle_phys(addr), size);
		if (index < 16)
			compare("ublock", on, ow, cn, cw, iter);
		else
			CHECK(cn == 0, "ublock index %u", index);
	}
}

static void test_programs(void)
{
	uint8_t* m = oracle_memory() + A;
	uint32_t size;
	memset(m, 0, 0x140);
	put_be(m + 0xD4, 0x1000);
	put_be(m + 0xD0, 0x80);
	CHECK(gx2sh_vs_program(m, &size) == 0x1000 && size == 0x80, "vs pointer");
	put_be(m + 0xD4, 0);
	put_be(m + 0x128, 0x10);
	put_be(m + 0x12C, 0x20);
	put_be(m + 0x130, 0x3000);
	CHECK(gx2sh_vs_program(m, &size) == 0x3000 && size == 0x200, "vs GX2R buffer %x", size);
}

int main(void)
{
	test_programs();
	test_fs();
	test_vs();
	test_ps();
	test_gs();
	test_cs();
	test_mode();
	test_ureg();
	test_ublock();
	printf("%s: %d checks, %d failed\n", s_fail ? "FAIL" : "pass", s_checks, s_fail);
	return s_fail ? 1 : 0;
}
