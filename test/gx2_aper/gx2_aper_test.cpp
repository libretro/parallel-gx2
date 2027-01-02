// gx2_aper.c (GX2's tiling apertures: placement, size and the copy of
// their pixels) against the C++ it replaces (oracle_wrap.cpp)
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <stdlib.h>
#include <time.h>

#include "Cafe/OS/libs/gx2/gx2_aper.h"
#include "oracle.h"

static int s_fail;
static int s_checks;

#define CHECK(c, ...) do { s_checks++; if (!(c)) { s_fail++; if (s_fail < 40) { printf("FAIL %s:%d ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } } while (0)

static uint32_t s_rng = 0xA9E27001;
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

static const uint32_t formats[] = { 0x001, 0x005, 0x007, 0x008, 0x00A, 0x019, 0x01A, 0x01F, 0x022,
	0x031, 0x032, 0x033, 0x034, 0x035, 0x41A, 0x81A, 0x806, 0x80E, 0x81F, 0x816, 0x80D };

// a surface, its image and mips in two 1 MB windows
static const uint32_t AT_SURFACE = 0x1000, AT_IMAGE = 0x100000, AT_MIPS = 0x200000, WINDOW = 0x200000;

static void surface(uint32_t w, uint32_t h, uint32_t levels, uint32_t format, uint32_t tm)
{
	uint8_t* s = oracle_ptr(AT_SURFACE);
	memset(s, 0, 0x74);
	put_be(s + 0x00, (rnd() % 6) ? 1 : rnd() % 8);
	put_be(s + 0x04, w);
	put_be(s + 0x08, h);
	put_be(s + 0x0C, (rnd() & 3) ? 1 : 1 + rnd() % 4);
	put_be(s + 0x10, levels);
	put_be(s + 0x14, format);
	put_be(s + 0x1C, rnd() & 0x0C);
	put_be(s + 0x24, AT_IMAGE);
	put_be(s + 0x2C, AT_MIPS);
	put_be(s + 0x30, tm);
	put_be(s + 0x34, rnd() & 0x700);
	for (uint32_t i = 0; i < 13; i++)
		put_be(s + 0x40 + i * 4, (i + 1) * 0x8000);
}

static void fill(uint8_t* p, uint32_t n)
{
	for (uint32_t i = 0; i < n; i += 4)
	{
		uint32_t v = rnd();
		memcpy(p + i, &v, 4);
	}
}

static uint8_t s_window[WINDOW], s_apert[0x400000];
static gx2ap_table_t s_table;
static uint32_t s_fast, s_slow, s_none;

// the C's copy of an aperture, as the wrapper makes it
static void c_copy(const gx2ap_t* ap, uint8_t* aperture, int write)
{
	gx2ap_copy_t c;
	if (!gx2ap_plan(&c, ap))
	{
		s_none++;
		return;
	}
	if (c.fast)
	{
		s_fast++;
		loader_fast(ap->slice, c.image_addr, c.mip_addr, c.format, c.dim, c.width_px, c.height_px, c.depth, c.levels, c.pitch,
			c.tile_mode, c.swizzle, aperture, write);
	}
	else
	{
		s_slow++;
		gx2ap_copy(&c, aperture, oracle_ptr(c.out_addr), write);
	}
}

static uint8_t s_pre[0x400000], s_old_read[0x400000];

static void test_apertures(void)
{
	static const uint32_t tms[] = { 0, 1, 2, 3, 4, 4, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 4, 2, 1 };
	static uint8_t old_after[WINDOW];
	uint32_t skipped = 0;
	for (uint32_t iter = 0; iter < 6000; iter++)
	{
		uint32_t w = 1 + rnd() % 128, h = 1 + rnd() % 128;
		if (rnd() & 1)
		{
			w = 8u << (rnd() % 5);
			h = 8u << (rnd() % 5);
		}
		uint32_t levels = 1 + rnd() % 6;
		uint32_t format = formats[rnd() % (sizeof(formats) / sizeof(formats[0]))];
		uint32_t tm = tms[rnd() % (sizeof(tms) / sizeof(tms[0]))];
		surface(w, h, levels, format, tm);
		if (tm == 7 || (tm == 4 && (rnd() & 7) == 0))
		{
			// thick tiles want slices: a 3D surface or an array
			put_be(oracle_ptr(AT_SURFACE), (rnd() & 1) ? 2 : 5);
			put_be(oracle_ptr(AT_SURFACE) + 0x0C, 4 + rnd() % 5);
		}
		// mostly the base image, the rest its mips
		uint32_t mip = (rnd() % 3) ? 0 : rnd() % levels;
		uint32_t slice = (rnd() & 3) ? 0 : rnd() % 2;
		uint8_t* window = oracle_ptr(AT_IMAGE);
		fill(window, WINDOW);
		memcpy(s_window, window, WINDOW);
		uint32_t size = gx2ap_size(oracle_ptr(AT_SURFACE), mip);
		CHECK(size <= sizeof(s_pre), "size %x", size);
		if (size > sizeof(s_pre))
			continue;
		uint32_t at = size ? gx2ap_place(&s_table, size) : 0;
		if (size)
			memcpy(s_pre, oracle_ptr(at), size);

		// the old: read into the window, then written back from it changed
		uint32_t oaddr, ohandle;
		oracle_alloc(AT_SURFACE, mip, slice, &oaddr, &ohandle);
		CHECK((oaddr != 0) == (size != 0) && oaddr == at, "aperture %u: %08x/%08x", iter, oaddr, at);
		if (!oaddr || !size)
			continue;
		CHECK(oracle_last_size() == size, "size %u: %x/%x", iter, oracle_last_size(), size);
		memcpy(s_old_read, oracle_ptr(oaddr), size);
		uint32_t seed = s_rng;
		fill(s_apert, (size + 3) & ~3u);
		memcpy(oracle_ptr(oaddr), s_apert, size);
		oracle_free(ohandle);
		memcpy(old_after, window, WINDOW);

		// the C from the same state
		gx2ap_copy_t plan;
		memcpy(window, s_window, WINDOW);
		CHECK(gx2ap_add(&s_table, oaddr, size, 7, 0, oracle_ptr(AT_SURFACE), slice, mip), "added");
		int planned = gx2ap_plan(&plan, &s_table.ap[0]);
		// the old copied a 2D thin1 32-bit mip over the base image: its results are not the C's
		int old_fast_mip = planned && mip > 0 && plan.tile_mode == 4 && plan.bpp == 32 && !plan.compressed;
		uint8_t* ap = oracle_ptr(oaddr);
		memcpy(ap, s_pre, size);
		c_copy(&s_table.ap[0], ap, 0);
		if (!old_fast_mip)
			CHECK(memcmp(ap, s_old_read, size) == 0, "read %u: tm %u fmt %x %ux%u mip %u", iter, tm, format, w, h, mip);
		memcpy(ap, s_apert, size);
		c_copy(&s_table.ap[0], ap, 1);
		if (!old_fast_mip)
			CHECK(memcmp(window, old_after, WINDOW) == 0, "write %u: tm %u fmt %x %ux%u mip %u", iter, tm, format, w, h, mip);
		else
		{
			// the mip gets the window, the base image is left alone
			skipped++;
			CHECK(memcmp(window, s_window, AT_MIPS - AT_IMAGE) == 0, "base image left %u", iter);
		}
		int32_t i = gx2ap_find(&s_table, 7);
		CHECK(i == 0, "find");
		gx2ap_remove(&s_table, i);
		(void)seed;
	}
	printf("copies by the loader's loops %u, the C's %u, none %u, fast mips %u\n", s_fast, s_slow, s_none, skipped);
	CHECK(s_fast > 300 && s_slow > 3000 && skipped > 20, "too few of a kind");
}

static void test_place(void)
{
	uint32_t ranges[GX2AP_MAX * 2];
	for (uint32_t iter = 0; iter < 20000; iter++)
	{
		uint32_t n = rnd() % GX2AP_MAX;
		memset(&s_table, 0, sizeof(s_table));
		for (uint32_t i = 0; i < n; i++)
		{
			uint32_t at = (rnd() % 0x2000) * 0x1000;
			uint32_t size = 1 + rnd() % 0x400000;
			ranges[i * 2] = GX2AP_AREA_ADDR + at;
			ranges[i * 2 + 1] = size;
			s_table.ap[i].addr = GX2AP_AREA_ADDR + at;
			s_table.ap[i].size = size;
		}
		s_table.count = (int32_t)n;
		uint32_t size = (rnd() & 1) ? 1 + rnd() % 0x100000 : 1 + rnd() % 0x2000000;
		CHECK(oracle_place(ranges, n, size) == gx2ap_place(&s_table, size), "place %u", iter);
	}
	memset(&s_table, 0, sizeof(s_table));
	// a size near 4 G no longer wraps to fit
	CHECK(gx2ap_place(&s_table, 0xFFFFF000u) == 0 && gx2ap_place(&s_table, 0x01FFFFFFu) == GX2AP_AREA_ADDR, "sizes");
	CHECK(gx2ap_place(&s_table, 0x02000000u) == 0, "the whole area");
	// one ending where the next starts overlaps it, the nearest end is where the next try starts
	uint32_t r[6] = { GX2AP_AREA_ADDR + 0x2000, 0x1000, GX2AP_AREA_ADDR + 0x2800, 0x3000, GX2AP_AREA_ADDR + 0x1000, 0x800 };
	for (uint32_t n = 1; n <= 3; n++)
	{
		memset(&s_table, 0, sizeof(s_table));
		for (uint32_t i = 0; i < n; i++)
		{
			s_table.ap[i].addr = r[i * 2];
			s_table.ap[i].size = r[i * 2 + 1];
		}
		s_table.count = (int32_t)n;
		for (uint32_t size = 0x800; size <= 0x3000; size += 0x800)
			CHECK(oracle_place(r, n, size) == gx2ap_place(&s_table, size), "touching %u %x: %08x/%08x", n, size, oracle_place(r, n, size), gx2ap_place(&s_table, size));
	}
	memset(&s_table, 0, sizeof(s_table));
}

static void test_edges(void)
{
	gx2ap_copy_t c;
	gx2ap_t ap;
	uint32_t i;
	memset(&ap, 0, sizeof(ap));
	surface(64, 64, 4, 0x1A, 4);
	memcpy(ap.surface, oracle_ptr(AT_SURFACE), 0x74);
	// a mip past the levels or the offsets: none, where it read past the offsets
	CHECK(gx2ap_size(ap.surface, 3) != 0 && gx2ap_size(ap.surface, 4) == 0, "mip past the levels");
	ap.mip = 4;
	CHECK(gx2ap_plan(&c, &ap) == 0, "plan past the levels");
	put_be(ap.surface + 0x10, 20);
	CHECK(gx2ap_size(ap.surface, 13) != 0 && gx2ap_size(ap.surface, 14) == 0 && gx2ap_size(ap.surface, 0xFFFFFFFF) == 0, "mip offsets");
	// a mip of a 2D thin1 32-bit surface: the C's copy into the mip, not the loader's over the base
	ap.mip = 1;
	CHECK(gx2ap_plan(&c, &ap) == 1 && c.fast == 0 && c.out_addr == AT_MIPS, "mip 1 of a fast surface");
	ap.mip = 0;
	CHECK(gx2ap_plan(&c, &ap) == 1 && c.fast == 1 && c.out_addr == AT_IMAGE, "the base of a fast surface");
	// the table: full at 32, the last put in place of one taken out
	memset(&s_table, 0, sizeof(s_table));
	for (i = 0; i < GX2AP_MAX; i++)
		CHECK(gx2ap_add(&s_table, GX2AP_AREA_ADDR + i * 0x1000, 0x1000, 100 + i, 0, ap.surface, 0, 0), "add %u", i);
	CHECK(gx2ap_add(&s_table, 0, 0, 999, 0, ap.surface, 0, 0) == 0, "full");
	gx2ap_remove(&s_table, gx2ap_find(&s_table, 105));
	CHECK(s_table.count == GX2AP_MAX - 1 && s_table.ap[5].handle == 100 + GX2AP_MAX - 1 && gx2ap_find(&s_table, 105) == -1, "removed");
	gx2ap_remove(&s_table, -1);
	gx2ap_remove(&s_table, GX2AP_MAX);
	gx2ap_remove(&s_table, s_table.count);
	CHECK(s_table.count == GX2AP_MAX - 1, "out of range");
	// the second last taken out: the last in its place
	gx2ap_remove(&s_table, s_table.count - 2);
	CHECK(s_table.count == GX2AP_MAX - 2 && s_table.ap[s_table.count - 1].handle == 100 + GX2AP_MAX - 2, "second last %u", s_table.ap[s_table.count - 1].handle);
	memset(&s_table, 0, sizeof(s_table));
}

// the C's copies against the old at sizes a game uses, for speed
static void bench(void)
{
	static const uint32_t cases[][3] = { { 0x00A, 2, 256 }, { 0x01F, 4, 256 }, { 0x001, 4, 256 }, { 0x01A, 2, 512 }, { 0x022, 7, 256 } };
	for (uint32_t k = 0; k < sizeof(cases) / sizeof(cases[0]); k++)
	{
		surface(cases[k][2], cases[k][2], 1, cases[k][0], cases[k][1]);
		put_be(oracle_ptr(AT_SURFACE), 1);
		put_be(oracle_ptr(AT_SURFACE) + 0x0C, 1);
		gx2ap_t ap;
		memset(&ap, 0, sizeof(ap));
		memcpy(ap.surface, oracle_ptr(AT_SURFACE), 0x74);
		gx2ap_copy_t c;
		if (!gx2ap_plan(&c, &ap) || c.fast)
			continue;
		uint32_t size = gx2ap_size(ap.surface, 0);
		const int runs = 100;
		clock_t t0 = clock();
		for (int r = 0; r < runs; r++)
		{
			uint32_t a, h;
			oracle_alloc(AT_SURFACE, 0, 0, &a, &h);
			oracle_free(h);
		}
		clock_t t1 = clock();
		for (int r = 0; r < runs; r++)
		{
			gx2ap_plan(&c, &ap);
			gx2ap_copy(&c, s_apert, oracle_ptr(c.out_addr), 0);
			gx2ap_plan(&c, &ap);
			gx2ap_copy(&c, s_apert, oracle_ptr(c.out_addr), 1);
		}
		clock_t t2 = clock();
		printf("format %03x tile mode %u %ux%u (%u bytes): old %.2f ms, C %.2f ms\n", cases[k][0], cases[k][1], cases[k][2], cases[k][2], size,
			(t1 - t0) * 1000.0 / CLOCKS_PER_SEC / runs, (t2 - t1) * 1000.0 / CLOCKS_PER_SEC / runs);
	}
}

int main(int argc, char** argv)
{
	test_place();
	test_edges();
	test_apertures();
	if (argc > 1 && !strcmp(argv[1], "bench"))
		bench();
	printf("%s: %d checks, %d failed\n", s_fail ? "FAIL" : "pass", s_checks, s_fail);
	return s_fail ? 1 : 0;
}
