// The words of GX2's state registers in C (src/Cafe/OS/libs/gx2/gx2_regs.c)
// against Cemu's C++ as it was (oracle_state.inc): random arguments to
// every Init call, values past their fields among them, to the same
// register structs; every Get call to the same fields; the words the Set
// calls that build their own registers write - clip control, depth only and
// depth and stencil control, stencil masks, the fast clear special state -
// to the same words. Point sizes the C++ converted undefined (negative, not
// a number) are held to 0.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <math.h>
#include "Cafe/OS/libs/gx2/gx2_regs.h"
#include "oracle.h"

static int s_failed;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); if (++s_failed > 20) exit(1); } } while (0)

static uint64_t s_rng = 0x3C6EF372FE94F82Bull;
static uint32_t Rnd()
{
	s_rng ^= s_rng << 13;
	s_rng ^= s_rng >> 7;
	s_rng ^= s_rng << 17;
	return (uint32_t)(s_rng >> 16);
}

static uint32_t Get(const uint8_t* s, uint32_t at)
{
	return ((uint32_t)s[at] << 24) | ((uint32_t)s[at + 1] << 16) | ((uint32_t)s[at + 2] << 8) | s[at + 3];
}

// a field's value mostly, now and then past it
static uint32_t Val(uint32_t n)
{
	return Rnd() % 8 ? Rnd() % n : Rnd() % 4 ? Rnd() % (n * 4) : Rnd();
}

static float F()
{
	switch (Rnd() % 10)
	{
	case 0: return NAN;
	case 1: return INFINITY;
	case 2: return -(float)(Rnd() % 1000) / 7.0f;
	default: return (float)(Rnd() % 100000) / 13.0f - 1000.0f;
	}
}

static void Words(const uint8_t* reg, uint32_t n, uint32_t* out)
{
	for (uint32_t i = 0; i < n; i++)
		out[i] = Get(reg, i * 4);
}

int main()
{
	uint32_t words[64];
	for (uint32_t r = 0; r < 100000 && !s_failed; r++)
	{
		uint8_t o[64];
		uint32_t c[16], w[16];
		memset(o, 0xA5, sizeof(o));

		{
			const uint32_t e = Val(2), fn = Val(8);
			const float ref = F();
			gx2reg_alpha_test(c, e, fn, ref);
			oracle_alpha_test(o, e, fn, ref);
			Words(o, 2, w);
			CHECK(c[0] == w[0] && c[1] == w[1]);
		}
		{
			const uint32_t lop = Val(256), mask = Val(256), mw = Val(2), en = Val(2);
			oracle_color_control(o, lop, mask, mw, en);
			CHECK(gx2reg_color_control(lop, mask, mw, en) == Get(o, 0));
		}
		{
			uint32_t a[9];
			const uint32_t n[9] = {2, 4, 4, 4, 8, 8, 4, 4, 4};
			for (int i = 0; i < 9; i++)
				a[i] = Val(n[i]);
			oracle_polygon_control(o, a);
			CHECK(gx2reg_polygon_control(a[0], a[1], a[2], a[3], a[4], a[5], a[6], a[7], a[8]) == Get(o, 0));
		}
		{
			float a[5];
			for (int i = 0; i < 5; i++)
				a[i] = F();
			gx2reg_polygon_offset(c, a[0], a[1], a[2], a[3], a[4]);
			oracle_polygon_offset(o, a);
			Words(o, 5, w);
			CHECK(memcmp(c, w, 20) == 0);
		}
		{
			const bool ra = Rnd() & 1, zc = Rnd() & 1, hz = Rnd() & 1;
			const uint32_t n = oracle_clip_control(words, ra, zc, hz);
			CHECK(n == 3 && words[2] == gx2reg_clip_control(ra, zc, hz));
		}
		{
			float a[6];
			for (int i = 0; i < 6; i++)
				a[i] = F();
			gx2reg_viewport(c, a[0], a[1], a[2], a[3], a[4], a[5]);
			oracle_viewport(o, a);
			Words(o, 6, w);
			CHECK(memcmp(c, w, 24) == 0);
		}
		{
			uint32_t a[4];
			for (int i = 0; i < 4; i++)
				a[i] = Rnd() % 4 ? Rnd() % 9000 : Rnd();
			gx2reg_scissor(c, a[0], a[1], a[2], a[3]);
			oracle_scissor(o, a);
			Words(o, 2, w);
			CHECK(c[0] == w[0] && c[1] == w[1]);
			uint32_t g[4], og[4];
			// any words read back
			for (int i = 0; i < 8; i++)
				o[i] = (uint8_t)Rnd();
			gx2reg_scissor_get(g, Get(o, 0), Get(o, 4));
			oracle_scissor_get(o, og);
			CHECK(memcmp(g, og, 16) == 0);
		}
		{
			uint32_t f[13];
			const uint32_t n[13] = {2, 2, 8, 2, 2, 8, 8, 8, 8, 8, 8, 8, 8};
			for (int i = 0; i < 13; i++)
				f[i] = (i == 0 || i == 1 || i == 3 || i == 4) ? Rnd() % 2 : Val(n[i]);
			oracle_depth_control(o, f);
			const uint32_t d = gx2reg_depth_control(f);
			CHECK(d == Get(o, 0));
			const uint32_t k = oracle_depth_control_set(words, f);
			CHECK(k == 3 && words[2] == d);
			uint32_t g[13], og[13];
			for (int i = 0; i < 4; i++)
				o[i] = (uint8_t)Rnd();
			gx2reg_depth_control_get(g, Get(o, 0));
			oracle_depth_control_get(o, og);
			CHECK(memcmp(g, og, sizeof(g)) == 0);
			const uint32_t fn = Val(8);
			const uint32_t k2 = oracle_depth_only(words, f[0] != 0, f[1] != 0, fn);
			CHECK(k2 == 3 && words[2] == gx2reg_depth_only(f[0] != 0, f[1] != 0, fn));
		}
		{
			uint32_t a[6];
			for (int i = 0; i < 6; i++)
				a[i] = Rnd() & 0xFF;
			gx2reg_stencil_mask(c, a[0], a[1], a[2], a[3], a[4], a[5]);
			oracle_stencil_mask(o, a);
			Words(o, 2, w);
			CHECK(c[0] == w[0] && c[1] == w[1]);
			const uint32_t k = oracle_stencil_mask_set(words, a);
			CHECK(k == 6 && words[2] == c[0] && words[5] == c[1]);
		}
		{
			uint32_t t[8];
			for (int i = 0; i < 8; i++)
				t[i] = Val(16);
			oracle_channel_masks(o, t);
			CHECK(gx2reg_channel_masks(t) == Get(o, 0));
			uint32_t g[8], og[8];
			for (int i = 0; i < 4; i++)
				o[i] = (uint8_t)Rnd();
			gx2reg_channel_masks_get(g, Get(o, 0));
			oracle_channel_masks_get(o, og);
			CHECK(memcmp(g, og, sizeof(g)) == 0);
		}
		{
			uint32_t a[8];
			const uint32_t n[8] = {8, 32, 32, 8, 2, 32, 32, 8};
			for (int i = 0; i < 8; i++)
				a[i] = Val(n[i]);
			oracle_blend_control(o, a);
			CHECK(Get(o, 0) == a[0]);
			CHECK(gx2reg_blend_control(a[1], a[2], a[3], a[4], a[5], a[6], a[7]) == Get(o, 4));
		}
		{
			float a[4];
			for (int i = 0; i < 4; i++)
				a[i] = F();
			gx2reg_blend_constant(c, a[0], a[1], a[2], a[3]);
			oracle_blend_constant(o, a);
			Words(o, 4, w);
			CHECK(memcmp(c, w, 16) == 0);
		}
		{
			// the sizes the C++ took defined: not negative, a number, within 32 bits
			const float pw = (float)(Rnd() % 1000000) / 97.0f, ph = Rnd() % 4 ? (float)(Rnd() % 20000) / 3.0f : 0.0f;
			oracle_point_size(o, pw, ph);
			CHECK(gx2reg_point_size(pw, ph) == Get(o, 0));
			oracle_point_limits(o, ph, pw);
			CHECK(gx2reg_point_limits(ph, pw) == Get(o, 0));
		}
	}
	// the fast clear special state, on and off
	{
		uint32_t k = oracle_special_state(words, 1);
		CHECK(k == 6 && words[2] == gx2reg_fast_clear_vte() && words[5] == gx2reg_fast_clear_clip());
		CHECK(gx2reg_fast_clear_vte() == 0x300 && gx2reg_fast_clear_clip() == 0x490000);
		k = oracle_special_state(words, 0);
		CHECK(k == 6 && words[2] == gx2reg_normal_vte() && words[5] == gx2reg_clip_control(true, true, false));
		CHECK(gx2reg_normal_vte() == 0x43F);
	}
	// sizes the C++ converted undefined: held to 0
	CHECK(gx2reg_point_size(-1.0f, NAN) == 0);
	CHECK(gx2reg_point_limits(NAN, -INFINITY) == 0);
	CHECK(gx2reg_point_size(INFINITY, 1e30f) == 0xFFFFFFFF);
	CHECK(gx2reg_point_size(0.125f, 2.0f) == ((1u << 16) | 16u));
	if (s_failed)
	{
		printf("gx2_regs_test: %d failed\n", s_failed);
		return 1;
	}
	printf("gx2_regs_test: all passed\n");
	return 0;
}
