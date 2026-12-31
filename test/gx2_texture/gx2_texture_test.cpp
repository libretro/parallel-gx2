// A GX2Texture's resource registers and a GX2Sampler's words in C
// (src/Cafe/OS/libs/gx2/gx2_tex.c) against Cemu's C++ as it was
// (oracle_texture.inc): random textures of every dimension, format, sample
// count, size (none, and too wide for the fields), pitch, view and
// component selection, and their swizzled addresses, to the same 0x9C bytes;
// random sequences of every sampler call, filters past point and bilinear
// and values past their fields included, to the same 12. Levels of detail
// the C++ converted undefined (not a number, past the integers, a negative
// most) are held to the fields.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <math.h>
#include <float.h>
#include "Cafe/OS/libs/gx2/gx2_tex.h"
#include "oracle.h"

static int s_failed;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); if (++s_failed > 20) exit(1); } } while (0)

static uint64_t s_rng = 0x14057B7EF767814Full;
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

static uint32_t Small(uint32_t n)
{
	return Rnd() % 8 ? Rnd() % n : Rnd();
}

static float Lod(float range)
{
	return ((float)(Rnd() % 200001) / 100000.0f - 1.0f) * range;
}

int main()
{
	uint32_t compared = 0;
	for (uint32_t r = 0; r < 200000 && !s_failed; r++)
	{
		uint8_t c[GX2T_SIZE], o[GX2T_SIZE];
		for (int i = 0; i < GX2T_SIZE; i++)
			c[i] = (uint8_t)Rnd();
		Put(c, 0x00, Small(8));
		Put(c, 0x04, Rnd() % 10 == 0 ? 0 : Rnd() % 10 == 0 ? Rnd() : 1 + Rnd() % 9000);
		Put(c, 0x08, Rnd() % 10 == 0 ? 0 : Rnd() % 10 == 0 ? Rnd() : 1 + Rnd() % 9000);
		Put(c, 0x0C, Rnd() % 10 == 0 ? 0 : Rnd() % 4 == 0 ? Rnd() % 64 : Rnd() % 4 ? 1 : 6 * (1 + Rnd() % 4));
		Put(c, 0x10, Small(15));
		Put(c, 0x14, Rnd() & (Rnd() % 4 ? 0xF3F : 0xFFFFFFFF));
		Put(c, 0x18, Small(6));
		Put(c, 0x1C, Rnd() & 0xF);
		Put(c, 0x30, Small(20));
		Put(c, 0x3C, Rnd() % 10 == 0 ? 0 : Small(8192));
		Put(c, 0x74, Small(14));
		Put(c, 0x78, Small(14));
		Put(c, 0x7C, Small(64));
		Put(c, 0x80, Small(64));
		Put(c, 0x84, Rnd() % 2 ? 0x00010203 : Rnd());
		if (Rnd() % 4 == 0)
			Put(c, 0x2C, 0);
		memcpy(o, c, GX2T_SIZE);
		gx2t_init_regs(c);
		oracle_init_regs(o);
		CHECK(memcmp(c, o, GX2T_SIZE) == 0);
		if (memcmp(c, o, GX2T_SIZE))
			for (int i = 0; i < GX2T_SIZE; i += 4)
				if (memcmp(c + i, o + i, 4))
					printf("  +0x%02x C %02x%02x%02x%02x old %02x%02x%02x%02x\n", i, c[i], c[i + 1], c[i + 2], c[i + 3], o[i], o[i + 1], o[i + 2], o[i + 3]);
		uint32_t ci, cm, oi, om;
		gx2t_addresses(c, &ci, &cm);
		oracle_addresses(o, &oi, &om);
		CHECK(ci == oi && cm == om);
		compared++;
	}
	for (uint32_t r = 0; r < 100000 && !s_failed; r++)
	{
		uint8_t c[GX2SMP_SIZE], o[GX2SMP_SIZE];
		for (int i = 0; i < GX2SMP_SIZE; i++)
			c[i] = (uint8_t)Rnd();
		memcpy(o, c, GX2SMP_SIZE);
		const uint32_t steps = 1 + Rnd() % 8;
		for (uint32_t k = 0; k < steps; k++)
		{
			const uint32_t a = Small(8), b = Small(8), d = Small(8);
			switch (Rnd() % 7)
			{
			case 0: gx2smp_init(c, a, b); oracle_smp_init(o, a, b); break;
			case 1: { const uint32_t an = Rnd() % 3 ? Rnd() % 5 : Small(8); gx2smp_xy_filter(c, a, b, an); oracle_smp_xy(o, a, b, an); break; }
			case 2: gx2smp_zm_filter(c, a % 4, b % 4); oracle_smp_zm(o, a % 4, b % 4); break;
			case 3:
			{
				const float range = Rnd() % 3 == 0 ? 1e6f : Rnd() % 2 ? 40.0f : 20.0f;
				const float mn = Lod(range), bias = Lod(range);
				float mx = Lod(range);
				if (mx < 0)
					mx = -mx; // the C++ converted a negative most undefined
				gx2smp_lod(c, mn, mx, bias);
				oracle_smp_lod(o, mn, mx, bias);
				break;
			}
			case 4: gx2smp_clamping(c, a, b, d); oracle_smp_clamping(o, a, b, d); break;
			case 5: gx2smp_border(c, a % 4); oracle_smp_border(o, a % 4); break;
			case 6: gx2smp_depth_compare(c, a); oracle_smp_depth(o, a); break;
			}
			CHECK(memcmp(c, o, GX2SMP_SIZE) == 0);
		}
	}
	// levels of detail the C++ converted undefined: held to the fields
	{
		uint8_t s[GX2SMP_SIZE];
		memset(s, 0, sizeof(s));
		const float nan = NAN;
		gx2smp_lod(s, nan, nan, nan);
		uint32_t w1 = ((uint32_t)s[4] << 24) | ((uint32_t)s[5] << 16) | ((uint32_t)s[6] << 8) | s[7];
		CHECK((w1 & 0x3FF) == 0 && ((w1 >> 10) & 0x3FF) == 1023 && (w1 >> 20) == 0);
		gx2smp_lod(s, FLT_MAX, -5.0f, INFINITY);
		w1 = ((uint32_t)s[4] << 24) | ((uint32_t)s[5] << 16) | ((uint32_t)s[6] << 8) | s[7];
		CHECK((w1 & 0x3FF) == 1023 && ((w1 >> 10) & 0x3FF) == 0 && (w1 >> 20) == 2047);
		gx2smp_lod(s, -FLT_MAX, 16.0f, -INFINITY);
		w1 = ((uint32_t)s[4] << 24) | ((uint32_t)s[5] << 16) | ((uint32_t)s[6] << 8) | s[7];
		CHECK((w1 & 0x3FF) == 0 && ((w1 >> 10) & 0x3FF) == 1023 && (w1 >> 20) == 0x800);
		gx2smp_lod(s, 0.5f, 3.25f, -1.0f);
		w1 = ((uint32_t)s[4] << 24) | ((uint32_t)s[5] << 16) | ((uint32_t)s[6] << 8) | s[7];
		CHECK((w1 & 0x3FF) == 32 && ((w1 >> 10) & 0x3FF) == 208 && (w1 >> 20) == 0xFC0);
	}
	if (s_failed)
	{
		printf("gx2_texture_test: %d failed\n", s_failed);
		return 1;
	}
	printf("gx2_texture: %u textures compared\n", compared);
	printf("gx2_texture_test: all passed\n");
	return 0;
}
