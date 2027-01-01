// gx2_sync.c (GX2Init's arguments, GX2Invalidate's sync, the context state
// restore) against the C++ it replaces (oracle_wrap.cpp)
#include <stdio.h>
#include <string.h>
#include <stdint.h>

#include "Cafe/OS/libs/gx2/gx2_sync.h"
#include "oracle.h"

static int s_fail;
static int s_checks;

#define CHECK(c, ...) do { s_checks++; if (!(c)) { s_fail++; printf("FAIL %s:%d ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static void put_be(uint8_t* p, uint32_t v)
{
	p[0] = (uint8_t)(v >> 24);
	p[1] = (uint8_t)(v >> 16);
	p[2] = (uint8_t)(v >> 8);
	p[3] = (uint8_t)v;
}

static uint32_t s_rng = 0x12345678;
static uint32_t rnd(void)
{
	s_rng ^= s_rng << 13;
	s_rng ^= s_rng >> 17;
	s_rng ^= s_rng << 5;
	return s_rng;
}

static void test_init_args(void)
{
	static const uint32_t ids[] = { 1, 2, 7, 8, 9, 11, 3, 4, 5, 6, 10, 12, 0x7FFFFFFF, 0xFFFFFFFF };
	uint8_t* m = oracle_memory();
	for (int iter = 0; iter < 20000; iter++)
	{
		uint32_t addr = 0x100 + (rnd() & 0x3F) * 4;
		uint32_t n = rnd() % 12;
		uint32_t at = 0;
		for (uint32_t i = 0; i < n; i++)
		{
			uint32_t id = ids[rnd() % (sizeof(ids) / sizeof(ids[0]))];
			put_be(m + addr + at * 4, id);
			at++;
			// an unknown id's next word is taken as the next id, never 0 here
			put_be(m + addr + at * 4, (rnd() | 1) & 0x7FFFFFFF);
			if (id == 1 || id == 2 || id == 7 || id == 8 || id == 9 || id == 11)
				at++;
		}
		put_be(m + addr + at * 4, 0);
		uint32_t ob, os, cb = 0, cs = 0, unk;
		oracle_init_args(addr, &ob, &os);
		uint32_t w = gx2m_init_args(m + addr, &cb, &cs, &unk);
		CHECK(ob == cb && os == cs, "init args base %08x/%08x size %08x/%08x", ob, cb, os, cs);
		CHECK(w == at + 1, "init args words %u, %u", w, at + 1);
	}
	// no end within the bound: stopped there, a value at the bound not read
	for (uint32_t i = 0; i < GX2M_INIT_ARGS_MAX + 4; i++)
		put_be(m + 0x1000 + i * 4, 7);
	{
		uint32_t b = 5, s = 6, unk;
		CHECK(gx2m_init_args(m + 0x1000, &b, &s, &unk) == GX2M_INIT_ARGS_MAX, "unbounded list");
		CHECK(b == 5 && s == 6 && unk == 0, "unbounded list kept %u %u %u", b, s, unk);
	}
	// an unknown id reported, a known one after it still read
	put_be(m + 0x2000, 3);
	put_be(m + 0x2004, 2);
	put_be(m + 0x2008, 0x4000);
	put_be(m + 0x200C, 0);
	{
		uint32_t b = 0, s = 0, unk;
		CHECK(gx2m_init_args(m + 0x2000, &b, &s, &unk) == 4 && unk == 3 && s == 0x4000, "unknown id %u %x", unk, s);
	}
	// a known id whose value would sit past the bound
	for (uint32_t i = 0; i < GX2M_INIT_ARGS_MAX - 1; i++)
		put_be(m + 0x3000 + i * 4, 0x55);
	put_be(m + 0x3000 + (GX2M_INIT_ARGS_MAX - 1) * 4, 2);
	put_be(m + 0x3000 + GX2M_INIT_ARGS_MAX * 4, 0x1234);
	{
		uint32_t b = 0, s = 9, unk;
		CHECK(gx2m_init_args(m + 0x3000, &b, &s, &unk) == GX2M_INIT_ARGS_MAX && s == 9, "value past the bound %x", s);
	}
}

static void test_invalidate(void)
{
	uint32_t ow[16], flush[2];
	static const uint32_t sizes[] = { 0, 1, 0xFF, 0x100, 0x101, 0x12345, 0xFFFFFF00, 0xFFFFFFFF };
	for (uint32_t f = 0; f < 0x200; f++)
	{
		for (uint32_t si = 0; si < sizeof(sizes) / sizeof(sizes[0]); si++)
		{
			uint32_t addr = 0x10000000 + f * 0x100 + si;
			uint32_t n = oracle_invalidate(f, addr, sizes[si], ow, flush);
			uint32_t c = gx2m_coher(f);
			if (c == 0)
			{
				CHECK(n == 0, "flags %x wrote %u words", f, n);
				continue;
			}
			CHECK(n == 5, "flags %x words %u", f, n);
			CHECK(ow[1] == (c | 0x80000000u), "flags %x coher %08x/%08x", f, ow[1], c | 0x80000000u);
			CHECK(ow[2] == gx2m_sync_units(sizes[si]), "size %x units %x/%x", sizes[si], ow[2], gx2m_sync_units(sizes[si]));
		}
	}
	// the top sizes that wrapped to nothing now take the whole range
	CHECK(gx2m_sync_units(0xFFFFFF01) == 0x00FFFFFFu, "wrap %x", gx2m_sync_units(0xFFFFFF01));
	CHECK(gx2m_sync_units(0xFFFFFFFE) == 0x00FFFFFFu, "wrap %x", gx2m_sync_units(0xFFFFFFFE));
	CHECK(gx2m_sync_units(0xFFFFFF00) == 0x00FFFFFFu, "top %x", gx2m_sync_units(0xFFFFFF00));
}

static void test_restore(void)
{
	uint32_t ow[512], cw[GX2CTX_RESTORE_MAX], off[6], size, phys[6];
	oracle_areas(off, &size);
	CHECK(size == gx2ctx_state_size() && size == 0x9800, "state size %x/%x", size, gx2ctx_state_size());
	for (uint32_t i = 0; i < 6; i++)
		CHECK(off[i] == gx2ctx_area_offset(i), "area %u offset %x/%x", i, off[i], gx2ctx_area_offset(i));
	CHECK(gx2ctx_area_offset(6) == size, "past the last area %x", gx2ctx_area_offset(6));
	for (uint32_t addr = 0x100; addr < 0x200; addr += 0x20)
	{
		uint32_t on = oracle_restore(addr, ow);
		for (uint32_t i = 0; i < 6; i++)
			phys[i] = (addr + gx2ctx_area_offset(i)) ^ 0x40000000;
		uint32_t cn = gx2ctx_restore_words(cw, phys);
		CHECK(on == cn && cn <= GX2CTX_RESTORE_MAX, "restore words %u/%u", on, cn);
		for (uint32_t i = 0; i < on && i < cn; i++)
			CHECK(ow[i] == cw[i], "restore word %u %08x/%08x", i, ow[i], cw[i]);
	}
}

int main(void)
{
	test_init_args();
	test_invalidate();
	test_restore();
	printf("%s: %d checks, %d failed\n", s_fail ? "FAIL" : "pass", s_checks, s_fail);
	return s_fail ? 1 : 0;
}
