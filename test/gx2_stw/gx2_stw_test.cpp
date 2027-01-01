// gx2_stw.c (the words GX2's state, texture and sampler setters write)
// against the C++ it replaces (oracle_wrap.cpp)
#include <stdio.h>
#include <string.h>
#include <stdint.h>

#include "Cafe/OS/libs/gx2/gx2_stw.h"
#include "Cafe/OS/libs/gx2/gx2_regs.h"
#include "Cafe/OS/libs/gx2/gx2_tex.h"
#include "oracle.h"

static int s_fail;
static int s_checks;

#define CHECK(c, ...) do { s_checks++; if (!(c)) { s_fail++; if (s_fail < 40) { printf("FAIL %s:%d ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } } while (0)

static uint32_t s_rng = 0x0BADF00D;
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

static void compare(const char* what, uint32_t on, const uint32_t* ow, uint32_t cn, const uint32_t* cw, uint32_t iter)
{
	CHECK(on == cn, "%s %u: words %u/%u", what, iter, on, cn);
	for (uint32_t i = 0; i < on && i < cn; i++)
		CHECK(ow[i] == cw[i], "%s %u: word %u %08x/%08x", what, iter, i, ow[i], cw[i]);
}

static const uint32_t A = 0x1000;

static void fill(uint32_t bytes)
{
	uint8_t* m = oracle_memory() + A;
	for (uint32_t i = 0; i < bytes; i++)
		m[i] = (uint8_t)rnd();
}

static void test_regs(void)
{
	uint32_t ow[64], cw[GX2W_MAX];
	for (uint32_t iter = 0; iter < 60000; iter++)
	{
		uint32_t kind = iter % GX2W_KINDS;
		fill(0x40);
		uint32_t on = oracle_reg(kind, A, ow);
		uint32_t cn = gx2w_reg_words(cw, kind, oracle_memory() + A);
		CHECK(cn <= GX2W_MAX, "kind %u words %u", kind, cn);
		compare("reg", on, ow, cn, cw, iter);
	}
	for (uint32_t kind = 0; kind <= GX2W_KINDS; kind++)
		CHECK(gx2w_reg_words(cw, kind, NULL) == 0, "null register struct %u", kind);
	CHECK(gx2w_reg_words(cw, GX2W_KINDS, oracle_memory()) == 0, "unknown kind");
	CHECK(gx2w_reg_words(cw, 0xFFFFFFFF, oracle_memory()) == 0, "unknown kind");
}

static void test_blend(void)
{
	uint32_t ow[64], cw[GX2W_MAX];
	uint8_t* m = oracle_memory() + A;
	for (uint32_t iter = 0; iter < 20000; iter++)
	{
		fill(8);
		put_be(m, (rnd() & 3) ? rnd() % 10 : rnd());
		uint32_t on = oracle_blend(A, ow);
		uint32_t cn = gx2w_blend_words(cw, m);
		compare("blend", on, ow, cn, cw, iter);
	}
	CHECK(gx2w_blend_words(cw, NULL) == 0, "null blend");
}

static void test_singles(void)
{
	uint32_t ow[64], cw[GX2W_MAX];
	for (uint32_t iter = 0; iter < 24; iter++)
	{
		int r = iter & 1, z = (iter >> 1) & 1, h = (iter >> 2) & 1;
		uint32_t which = iter >> 3;
		uint32_t on = oracle_clip(r, z, h, which, ow);
		uint32_t cn = gx2w_ctx_words(cw, 0xA204, gx2reg_clip_control(r, z, which == 0 ? 0 : h));
		compare("clip", on, ow, cn, cw, iter);
	}
	for (uint32_t iter = 0; iter < 20000; iter++)
	{
		int t = rnd() & 1, w = rnd() & 1;
		uint32_t f = (rnd() & 3) ? rnd() % 8 : rnd();
		uint32_t on = oracle_depth_only(t, w, f, ow);
		uint32_t cn = gx2w_ctx_words(cw, 0xA200, gx2reg_depth_only(t, w, f));
		compare("depth only", on, ow, cn, cw, iter);

		uint32_t fields[GX2REG_DEPTH_FIELDS];
		for (uint32_t i = 0; i < GX2REG_DEPTH_FIELDS; i++)
			fields[i] = (i == 0 || i == 1 || i == 3 || i == 4) ? (rnd() & 1) : ((rnd() & 3) ? rnd() % 8 : rnd());
		on = oracle_depth_stencil(fields, ow);
		cn = gx2w_ctx_words(cw, 0xA200, gx2reg_depth_control(fields));
		compare("depth stencil", on, ow, cn, cw, iter);

		uint8_t mk[6];
		for (uint32_t i = 0; i < 6; i++)
			mk[i] = (uint8_t)rnd();
		uint32_t sm[2];
		gx2reg_stencil_mask(sm, mk[0], mk[1], mk[2], mk[3], mk[4], mk[5]);
		on = oracle_stencil_mask(mk, ow);
		cn = gx2w_ctx_words(cw, 0xA10C, sm[0]);
		cn += gx2w_ctx_words(cw + cn, 0xA10D, sm[1]);
		compare("stencil mask", on, ow, cn, cw, iter);

		uint32_t restart = rnd();
		on = oracle_restart(restart, ow);
		cn = gx2w_ctx_words(cw, 0xA103, restart);
		compare("restart", on, ow, cn, cw, iter);
	}
}

static void test_special(void)
{
	uint32_t ow[64], cw[GX2W_MAX];
	for (uint32_t iter = 0; iter < 20000; iter++)
	{
		uint32_t state = (rnd() & 1) ? rnd() % 4 : rnd();
		uint32_t enabled = (rnd() & 1) ? rnd() % 2 : rnd();
		uint32_t on = oracle_special(state, enabled, ow);
		uint32_t cn = gx2w_special_words(cw, state, enabled);
		compare("special", on, ow, cn, cw, iter);
	}
}

static void test_textures(void)
{
	uint32_t ow[64], cw[GX2W_MAX];
	uint8_t* m = oracle_memory() + A;
	for (uint32_t iter = 0; iter < 40000; iter++)
	{
		fill(GX2T_SIZE);
		uint32_t stage = rnd() % 4;
		uint32_t unit = (rnd() & 7) ? rnd() % 20 : rnd();
		uint32_t on = oracle_texture(stage, A, unit, ow);
		uint32_t image, mip;
		gx2t_addresses(m, &image, &mip);
		uint32_t cn = gx2w_texture_words(cw, m, stage == 3 ? GX2W_VERTEX : stage, unit, oracle_phys(image), oracle_phys(mip));
		compare("texture", on, ow, cn, cw, iter);

		stage = rnd() % 4;
		uint32_t index = (rnd() & 7) ? rnd() % 20 : rnd();
		on = oracle_sampler(stage, A, index, ow);
		cn = gx2w_sampler_words(cw, m, stage == 3 ? GX2W_VERTEX : stage, index);
		compare("sampler", on, ow, cn, cw, iter);

		stage = rnd() % 3;
		float rgba[4];
		uint32_t bits[4];
		for (uint32_t i = 0; i < 4; i++)
		{
			bits[i] = rnd();
			memcpy(&rgba[i], &bits[i], 4);
			if ((bits[i] & 0x7F800000) == 0x7F800000)
			{
				// a NaN's bits might not pass through float arguments
				bits[i] &= 0xBFFFFFFF;
				memcpy(&rgba[i], &bits[i], 4);
			}
		}
		on = oracle_border(stage, index, rgba, ow);
		cn = gx2w_border_words(cw, stage, index, bits);
		compare("border", on, ow, cn, cw, iter);
	}
	CHECK(gx2w_texture_words(cw, NULL, 0, 0, 0, 0) == 0, "null texture");
	CHECK(gx2w_texture_words(cw, m, 3, 0, 0, 0) == 0, "unknown stage");
	CHECK(gx2w_sampler_words(cw, NULL, 0, 0) == 0, "null sampler");
	CHECK(gx2w_sampler_words(cw, m, 3, 0) == 0, "unknown stage");
	CHECK(gx2w_border_words(cw, 3, 0, (const uint32_t*)m) == 0, "unknown stage");
	CHECK(gx2w_texture_words(cw, m, 2, 17, 0, 0) == 9 && gx2w_texture_words(cw, m, 2, 18, 0, 0) == 0, "last unit");
}

int main(void)
{
	test_regs();
	test_blend();
	test_singles();
	test_special();
	test_textures();
	printf("%s: %d checks, %d failed\n", s_fail ? "FAIL" : "pass", s_checks, s_fail);
	return s_fail ? 1 : 0;
}
