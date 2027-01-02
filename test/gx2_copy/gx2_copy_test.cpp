// gx2_copy.c (what GX2's surface copies copy and the words of the ones the
// GPU does) against the C++ it replaces (oracle_wrap.cpp)
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <stdlib.h>
#include <time.h>

#include "Cafe/OS/libs/gx2/gx2_copy.h"
#include "Cafe/HW/Latte/LatteAddrLib/latte_addrlib.h"
#include "oracle.h"

static int s_fail;
static int s_checks;

#define CHECK(c, ...) do { s_checks++; if (!(c)) { s_fail++; if (s_fail < 40) { printf("FAIL %s:%d ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } } while (0)

static uint32_t s_rng = 0x5EED1234;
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

static const uint32_t formats[] = { 0x001, 0x005, 0x007, 0x008, 0x00A, 0x011, 0x019, 0x01A, 0x01F, 0x022,
	0x031, 0x032, 0x033, 0x034, 0x035, 0x41A, 0x81A, 0x806, 0x80E, 0x81F, 0x816 };

static const uint32_t AT_SRC = 0x1000, AT_DST = 0x1200, AT_RECT = 0x2000;

static uint32_t any_dim(void)
{
	switch (rnd() % 4)
	{
	case 0: return 1u << (rnd() % 12);
	case 1: return 1 + rnd() % 2048;
	case 2: return 1 + rnd() % 64;
	default: return 1 + rnd() % 720;
	}
}

// a surface (with a color or depth buffer's view after it), mip levels from 1
static void surface(uint32_t at, uint32_t w, uint32_t h, uint32_t levels, uint32_t format)
{
	uint8_t* s = oracle_memory() + at;
	put_be(s + 0x00, (rnd() & 3) ? 1 : rnd() % 8);
	put_be(s + 0x04, w);
	put_be(s + 0x08, h);
	put_be(s + 0x0C, (rnd() & 3) ? 1 : 1 + rnd() % 8);
	put_be(s + 0x10, levels);
	put_be(s + 0x14, format);
	put_be(s + 0x18, (rnd() & 7) ? 0 : rnd() % 4);
	put_be(s + 0x1C, rnd() & 0x0C);
	put_be(s + 0x24, rnd() & ~0xFFu);
	put_be(s + 0x2C, rnd() & ~0xFFu);
	uint32_t tm = rnd() % 8;
	put_be(s + 0x30, tm == 0 ? 16 : tm < 5 ? 4 : rnd() % 17);
	put_be(s + 0x34, rnd() & 0x700);
	for (uint32_t i = 0; i < 13; i++)
		put_be(s + 0x40 + i * 4, rnd() & 0xFFFFF00);
	put_be(s + 0x74, levels ? rnd() % levels : 0);
	put_be(s + 0x78, rnd() % 4);
	put_be(s + 0x7C, rnd() % 4);
}

static void side(uint32_t* o, const gx2cp_side_t* s)
{
	o[0] = s->addr; o[1] = s->swizzle; o[2] = s->format; o[3] = s->pitch; o[4] = s->height;
	o[5] = s->slice; o[6] = s->dim; o[7] = s->tile_mode; o[8] = s->aa;
}

// the copies the C makes of one plan, as the oracle records them
static void expect(const gx2cp_t* c, oracle_out_t* e)
{
	if (c->cpu)
	{
		uint32_t* o = e->cpu[e->ncpu++];
		side(o, &c->src);
		side(o + 9, &c->dst);
		o[18] = c->width;
		o[19] = c->height;
	}
	else
		e->nwords += gx2cp_words(e->words + e->nwords, c);
}

static uint32_t s_cpu, s_gpu, s_none;

static void plan(const uint8_t* src, uint32_t src_mip, uint32_t src_slice, const uint8_t* dst,
	uint32_t dst_mip, uint32_t dst_slice, oracle_out_t* e)
{
	gx2cp_t c;
	if (gx2cp_plan(&c, src, src_mip, src_slice, dst, dst_mip, dst_slice))
	{
		expect(&c, e);
		(c.cpu ? s_cpu : s_gpu)++;
	}
	else
		s_none++;
}

static void compare(const char* what, const oracle_out_t* o, const oracle_out_t* e, uint32_t iter)
{
	CHECK(o->nwords == e->nwords && o->ncpu == e->ncpu, "%s %u: words %u/%u cpu %u/%u", what, iter, o->nwords, e->nwords, o->ncpu, e->ncpu);
	for (uint32_t i = 0; i < o->nwords && i < e->nwords; i++)
		CHECK(o->words[i] == e->words[i], "%s %u: word %u %08x/%08x", what, iter, i, o->words[i], e->words[i]);
	for (uint32_t i = 0; i < o->ncpu && i < e->ncpu; i++)
		for (uint32_t k = 0; k < 20; k++)
			CHECK(o->cpu[i][k] == e->cpu[i][k], "%s %u: cpu copy %u word %u %08x/%08x", what, iter, i, k, o->cpu[i][k], e->cpu[i][k]);
}

static oracle_out_t s_o, s_e;

static void random_pair(uint32_t* src_mip, uint32_t* dst_mip)
{
	uint32_t w = any_dim(), h = any_dim();
	uint32_t sl = 1 + rnd() % 13, dl = 1 + rnd() % 13;
	uint32_t f = formats[rnd() % (sizeof(formats) / sizeof(formats[0]))];
	uint32_t g = (rnd() % 4) ? f : formats[rnd() % (sizeof(formats) / sizeof(formats[0]))];
	surface(AT_SRC, w, h, sl, f);
	if (rnd() % 5)
		surface(AT_DST, w, h, dl, g);
	else
	{
		// one at a time: the order arguments are taken in is the compiler's
		uint32_t dw = any_dim();
		uint32_t dh = any_dim();
		surface(AT_DST, dw, dh, dl, g);
	}
	*src_mip = rnd() % sl;
	*dst_mip = (rnd() % 3 == 0 && *src_mip < dl) ? *src_mip : rnd() % dl;
}

static void test_copy(void)
{
	uint8_t* m = oracle_memory();
	for (uint32_t iter = 0; iter < 30000; iter++)
	{
		uint32_t sm, dm;
		random_pair(&sm, &dm);
		uint32_t ss = rnd() % 8, ds = rnd() % 8;
		oracle_copy(AT_SRC, sm, ss, AT_DST, dm, ds, &s_o);
		s_e.nwords = s_e.ncpu = 0;
		plan(m + AT_SRC, sm, ss, m + AT_DST, dm, ds, &s_e);
		compare("copy", &s_o, &s_e, iter);
	}
}

static void test_copy_ex(void)
{
	uint8_t* m = oracle_memory();
	for (uint32_t iter = 0; iter < 10000; iter++)
	{
		uint32_t sm, dm;
		random_pair(&sm, &dm);
		uint32_t n = rnd() % 4;
		for (uint32_t i = 0; i < n; i++)
		{
			uint8_t* r = m + AT_RECT + i * 16;
			uint32_t w = m[AT_SRC + 4] << 24 | m[AT_SRC + 5] << 16 | m[AT_SRC + 6] << 8 | m[AT_SRC + 7];
			uint32_t h = m[AT_SRC + 8] << 24 | m[AT_SRC + 9] << 16 | m[AT_SRC + 10] << 8 | m[AT_SRC + 11];
			uint32_t l = (rnd() & 3) ? 0 : rnd() % 4, t = (rnd() & 3) ? 0 : rnd() % 4;
			put_be(r, l);
			put_be(r + 4, t);
			put_be(r + 8, l + w + ((rnd() & 3) ? 0 : 1));
			put_be(r + 12, t + h + ((rnd() & 3) ? 0 : 1));
		}
		oracle_copy_ex(AT_SRC, sm, 0, AT_DST, dm, 0, n, AT_RECT, &s_o);
		s_e.nwords = s_e.ncpu = 0;
		for (uint32_t i = 0; i < n; i++)
			if (gx2cp_whole_rect(m + AT_RECT + i * 16, m + AT_SRC))
				plan(m + AT_SRC, sm, 0, m + AT_DST, dm, 0, &s_e);
		compare("copy ex", &s_o, &s_e, iter);
	}
}

static void test_resolve(void)
{
	uint8_t* m = oracle_memory();
	for (uint32_t iter = 0; iter < 20000; iter++)
	{
		uint32_t sm, dm;
		random_pair(&sm, &dm);
		put_be(m + AT_SRC + 0x74, sm);
		uint32_t ds = rnd() % 4;
		oracle_resolve(AT_SRC, AT_DST, dm, ds, &s_o);
		s_e.nwords = s_e.ncpu = 0;
		if (gx2cp_resolve(m + AT_SRC, m + AT_DST, dm))
			plan(m + AT_SRC, sm, m[AT_SRC + 0x7B], m + AT_DST, dm, ds, &s_e);
		compare("resolve", &s_o, &s_e, iter);
	}
}

static void test_depth(void)
{
	uint8_t* m = oracle_memory();
	for (uint32_t iter = 0; iter < 20000; iter++)
	{
		uint32_t sm, dm;
		random_pair(&sm, &dm);
		put_be(m + AT_SRC + 0x74, sm);
		// the old one copied every slice of the view, with none past the depth here
		uint32_t depth = m[AT_SRC + 0x0F];
		put_be(m + AT_SRC + 0x7C, rnd() % (depth + 1));
		if ((iter & 7) == 0)
			memcpy(m + AT_DST + 0x24, m + AT_SRC + 0x24, 4);
		oracle_depth(AT_SRC, AT_DST, dm, 0, &s_o);
		s_e.nwords = s_e.ncpu = 0;
		uint32_t n = gx2cp_depth_slices(m + AT_SRC, m + AT_DST);
		for (uint32_t i = 0; i < n; i++)
			plan(m + AT_SRC, sm, m[AT_SRC + 0x7B] + i, m + AT_DST, dm, i, &s_e);
		compare("depth", &s_o, &s_e, iter);
	}
}

static void test_edges(void)
{
	uint8_t* m = oracle_memory();
	gx2cp_t c;
	// a size past 2^31 or a mip past 31: 1, where the shift was signed or undefined
	CHECK(gx2cp_mip_size(0x80000000u, 0) == 1 && gx2cp_mip_size(0xFFFFFFFFu, 3) == 1, "past 2^31");
	CHECK(gx2cp_mip_size(64, 32) == 1 && gx2cp_mip_size(64, 0xFFFFFFFF) == 1, "mip past 31");
	CHECK(gx2cp_mip_size(64, 3) == 8 && gx2cp_mip_size(64, 7) == 1 && gx2cp_mip_size(0, 0) == 1, "mip sizes");
	// a mip past the surface's levels or the 13 offsets: none, where it broke into a debugger
	surface(AT_SRC, 64, 64, 4, 0x1A);
	surface(AT_DST, 64, 64, 4, 0x1A);
	CHECK(gx2cp_plan(&c, m + AT_SRC, 0, 0, m + AT_DST, 0, 0) == 1, "a copy");
	CHECK(gx2cp_plan(&c, m + AT_SRC, 4, 0, m + AT_DST, 4, 0) == 0, "mip past the levels");
	put_be(m + AT_DST + 0x10, 8);
	CHECK(gx2cp_plan(&c, m + AT_SRC, 4, 0, m + AT_DST, 4, 0) == 0, "source mip past its levels");
	put_be(m + AT_DST + 0x10, 4);
	put_be(m + AT_SRC + 0x10, 8);
	CHECK(gx2cp_plan(&c, m + AT_SRC, 4, 0, m + AT_DST, 4, 0) == 0, "destination mip past its levels");
	// the resolve's own size check: the view's mip against the destination's
	put_be(m + AT_SRC + 0x74, 1);
	CHECK(gx2cp_resolve(m + AT_SRC, m + AT_DST, 1) == 1 && gx2cp_resolve(m + AT_SRC, m + AT_DST, 2) == 0, "resolve mips");
	put_be(m + AT_DST + 0x08, 32);
	CHECK(gx2cp_resolve(m + AT_SRC, m + AT_DST, 1) == 0, "resolve height");
	put_be(m + AT_SRC + 0x08, 1);
	put_be(m + AT_DST + 0x08, 1);
	CHECK(gx2cp_resolve(m + AT_SRC, m + AT_DST, 1) == 1 && gx2cp_resolve(m + AT_SRC, m + AT_DST, 2) == 0, "resolve widths");
	surface(AT_SRC, 1 << 20, 1 << 20, 20, 0x1A);
	surface(AT_DST, 1 << 20, 1 << 20, 20, 0x1A);
	CHECK(gx2cp_plan(&c, m + AT_SRC, 13, 0, m + AT_DST, 13, 0) == 1, "the last mip offset");
	CHECK(gx2cp_plan(&c, m + AT_SRC, 14, 0, m + AT_DST, 14, 0) == 0, "past the mip offsets");
	surface(AT_SRC, 1 << 19, 1 << 19, 20, 0x1A);
	CHECK(gx2cp_plan(&c, m + AT_SRC, 13, 0, m + AT_DST, 13, 0) == 0 && gx2cp_plan(&c, m + AT_SRC, 13, 0, m + AT_DST, 14, 0) == 0, "destination past the mip offsets");
	CHECK(gx2cp_plan(&c, m + AT_SRC, 12, 0, m + AT_DST, 13, 0) == 1, "the last mip offset of a larger destination");
	surface(AT_SRC, 64, 64, 0, 0x1A);
	CHECK(gx2cp_plan(&c, m + AT_SRC, 0, 0, m + AT_DST, 0, 0) == 0, "no levels");
	// a view past the depth: no more slices than the surface has
	surface(AT_SRC, 64, 64, 1, 0x1A);
	put_be(m + AT_SRC + 0x0C, 6);
	put_be(m + AT_SRC + 0x7C, 0xFFFFFFFF);
	CHECK(gx2cp_depth_slices(m + AT_SRC, m + AT_DST) == 6, "slices past the depth %u", gx2cp_depth_slices(m + AT_SRC, m + AT_DST));
	put_be(m + AT_SRC + 0x0C, 0);
	CHECK(gx2cp_depth_slices(m + AT_SRC, m + AT_DST) == 1, "no depth");
	put_be(m + AT_SRC + 0x7C, 0);
	CHECK(gx2cp_depth_slices(m + AT_SRC, m + AT_DST) == 1, "no slices");
	memcpy(m + AT_DST + 0x24, m + AT_SRC + 0x24, 4);
	CHECK(gx2cp_depth_slices(m + AT_SRC, m + AT_DST) == 0, "in place");
	// the rect's right and bottom past 2^31 wrap as the C++'s did
	put_be(m + AT_SRC + 0x04, 0x80000001u);
	put_be(m + AT_RECT, 0); put_be(m + AT_RECT + 4, 0); put_be(m + AT_RECT + 8, 0x80000001u); put_be(m + AT_RECT + 12, 64);
	CHECK(gx2cp_whole_rect(m + AT_RECT, m + AT_SRC), "a wide rect");
}

// the CPU copy between surfaces of every tile mode, against the old
static void test_software(int bench)
{
	static const uint32_t bpps[] = { 8, 16, 32, 64, 128 };
	static const uint32_t tms[] = { 0, 1, 2, 3, 4, 4, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16 };
	const uint32_t SPAN = 0x800000;
	uint8_t* src = (uint8_t*)malloc(SPAN);
	uint8_t* a = (uint8_t*)malloc(SPAN);
	uint8_t* b = (uint8_t*)malloc(SPAN);
	for (uint32_t i = 0; i < SPAN; i++)
		src[i] = (uint8_t)rnd();
	for (uint32_t iter = 0; iter < 4000; iter++)
	{
		uint32_t bpp = bpps[rnd() % 5];
		uint32_t w = (rnd() & 1) ? 8u << (rnd() % 5) : 1 + rnd() % 128;
		uint32_t h = (rnd() & 1) ? 8u << (rnd() % 5) : 1 + rnd() % 128;
		// pitches and heights as the address layout makes them: tile aligned
		uint32_t sp = ((w + 63) & ~63u) + 64 * (rnd() % 2), dp = ((w + 63) & ~63u) + 64 * (rnd() % 2);
		uint32_t sh = ((h + 63) & ~63u), dh = ((h + 63) & ~63u) + 64 * (rnd() % 2);
		uint32_t stm = tms[rnd() % (sizeof(tms) / sizeof(tms[0]))], dtm = (rnd() & 1) ? stm : tms[rnd() % (sizeof(tms) / sizeof(tms[0]))];
		uint32_t ss = (rnd() & 3) ? 0 : rnd() % 4, ds = (rnd() & 3) ? ss : rnd() % 4;
		uint32_t sw = (rnd() & 1) ? 0 : (rnd() & 0x700), dw = (rnd() & 1) ? sw : (rnd() & 0x700);
		memset(a, 0x5A, SPAN);
		memset(b, 0x5A, SPAN);
		oracle_software(src, sh, sp, ss, sw, stm, a, dh, dp, ds, dw, dtm, w, h, bpp);
		gx2cp_mem_t sm = { src, sh, sp, 1, ss, sw, stm };
		gx2cp_mem_t dm = { b, dh, dp, 1, ds, dw, dtm };
		gx2cp_software(&sm, &dm, w, h, bpp);
		CHECK(memcmp(a, b, SPAN) == 0, "software %u: %ux%u bpp %u tm %u->%u slice %u->%u swizzle %x->%x", iter, w, h, bpp, stm, dtm, ss, ds, sw, dw);
	}
	{
		// a bit depth not copied: nothing
		gx2cp_mem_t sm = { src, 64, 64, 1, 0, 0, 4 };
		gx2cp_mem_t dm = { b, 64, 64, 1, 0, 0, 4 };
		memset(a, 0x5A, SPAN);
		memset(b, 0x5A, SPAN);
		gx2cp_software(&sm, &dm, 64, 64, 24);
		CHECK(memcmp(a, b, SPAN) == 0, "24 bits");
	}
	{
		// the layout cached for whole micro tiles against the full one, at each tile's first pixel
		static addrlib_cached_t full, tiles;
		static const uint32_t bits[] = { 8, 16, 32, 64, 128 };
		for (uint32_t tm = 4; tm < 16; tm++)
			for (uint32_t bi = 0; bi < 5; bi++)
				for (uint32_t slice = 0; slice < 8; slice++)
				{
					uint32_t pitch = 256 + 256 * (slice & 1), height = 128;
					addrlib_setup_cached(&full, slice, 0, bits[bi], pitch, height, 1, 1, tm, 0, slice & 1, slice >> 1 & 3);
					addrlib_setup_cached_tiles(&tiles, slice, bits[bi], pitch, height, tm, slice & 1, slice >> 1 & 3);
					for (uint32_t y = 0; y < height; y += 8)
						for (uint32_t x = 0; x < pitch; x += 8)
							CHECK(addrlib_addr_macro_cached(x, y, &full) == addrlib_addr_macro_cached(x, y, &tiles), "tiles layout tm %u bpp %u slice %u at %u,%u", tm, bits[bi], slice, x, y);
				}
	}
	if (bench)
	{
		// the old's own benchmark cases, and the ones between macro tile modes
		static const uint32_t cases[][5] = { { 4, 4, 64, 64, 32 }, { 4, 2, 64, 64, 32 }, { 1, 4, 64, 64, 128 }, { 4, 4, 64, 512, 32 },
			{ 4, 4, 256, 256, 64 }, { 5, 7, 256, 256, 32 }, { 2, 0, 256, 256, 16 } };
		for (uint32_t k = 0; k < sizeof(cases) / sizeof(cases[0]); k++)
		{
			const int runs = (int)(4000000u / (cases[k][2] * cases[k][3])) + 20;
			// each three times, in turn, the best of each taken
			gx2cp_mem_t sm = { src, 512, 512, 1, 0, 0, cases[k][0] };
			gx2cp_mem_t dm = { a, 512, 512, 1, 0, 0, cases[k][1] };
			clock_t best_old = 0, best_c = 0;
			for (int round = 0; round < 3; round++)
			{
				clock_t t0 = clock();
				for (int r = 0; r < runs; r++)
					oracle_software(src, 512, 512, 0, 0, cases[k][0], b, 512, 512, 0, 0, cases[k][1], cases[k][2], cases[k][3], cases[k][4]);
				clock_t t1 = clock();
				for (int r = 0; r < runs; r++)
					gx2cp_software(&sm, &dm, cases[k][2], cases[k][3], cases[k][4]);
				clock_t t2 = clock();
				if (!round || t1 - t0 < best_old)
					best_old = t1 - t0;
				if (!round || t2 - t1 < best_c)
					best_c = t2 - t1;
			}
			clock_t t0 = 0, t1 = best_old, t2 = best_old + best_c;
			printf("tile mode %u -> %u %ux%u at %u bits: old %.2f us, C %.2f us\n", cases[k][0], cases[k][1], cases[k][2], cases[k][3], cases[k][4],
				(t1 - t0) * 1e6 / CLOCKS_PER_SEC / runs, (t2 - t1) * 1e6 / CLOCKS_PER_SEC / runs);
		}
	}
	free(src);
	free(a);
	free(b);
}

int main(int argc, char** argv)
{
	test_copy();
	test_copy_ex();
	test_resolve();
	test_depth();
	// copies of each kind, and refusals, among the random ones
	printf("copies on the CPU %u, on the GPU %u, refused %u\n", s_cpu, s_gpu, s_none);
	CHECK(s_cpu > 1000 && s_gpu > 10000 && s_none > 10000, "too few of a kind");
	test_edges();
	test_software(argc > 1 && !strcmp(argv[1], "bench"));
	printf("%s: %d checks, %d failed\n", s_fail ? "FAIL" : "pass", s_checks, s_fail);
	return s_fail ? 1 : 0;
}
