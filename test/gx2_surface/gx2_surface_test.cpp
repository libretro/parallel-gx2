// A GX2Surface's size, alignment, mip levels and swizzle in C
// (src/Cafe/OS/libs/gx2/gx2_surf.c) against Cemu's C++ as it was
// (oracle_surface.inc): random surfaces of every dimension, tile mode (the
// linear general and the special 32 ones it picks a mode for), format,
// sample count, use and level count, and surfaces never set up, to the same
// 0x74 bytes; each level's pitch, slice size and swizzle offset; the
// swizzle set and read; every format's bits, compression and export
// format. Level counts past the 13 mip offsets, which the C++ wrote past
// the surface, stay in it. --speed times the size computation.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <chrono>
#include "Cafe/OS/libs/gx2/gx2_surf.h"
#include "Cafe/HW/Latte/LatteAddrLib/latte_addrlib.h"
#include "oracle.h"

static int s_failed;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); if (++s_failed > 20) exit(1); } } while (0)

static uint64_t s_rng = 0x5851F42D4C957F2Dull;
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

static uint32_t BitLength(uint32_t v)
{
	uint32_t n = 0;
	while (v)
	{
		n++;
		v >>= 1;
	}
	return n;
}

// formats of some bits per pixel (the C++ asserted the others away)
static uint32_t Format()
{
	static const uint8_t kHw[] = {0x01, 0x02, 0x05, 0x06, 0x07, 0x08, 0x0A, 0x0B, 0x0C, 0x0D, 0x0E, 0x0F, 0x10, 0x11,
		0x13, 0x16, 0x19, 0x1A, 0x1B, 0x1C, 0x1D, 0x1E, 0x1F, 0x20, 0x22, 0x23, 0x27, 0x28, 0x29, 0x2A, 0x2B, 0x2F,
		0x30, 0x31, 0x32, 0x33, 0x34, 0x35};
	if (Rnd() % 20 == 0)
		return 0x81; // NV12
	const uint32_t hw = kHw[Rnd() % sizeof(kHw)];
	static const uint32_t kFlags[] = {0, 0x100, 0x200, 0x400, 0x800};
	return hw | kFlags[Rnd() % 5];
}

static void MakeSurface(uint8_t* s)
{
	for (int i = 0; i < GX2S_SIZE; i++)
		s[i] = (uint8_t)Rnd();
	const uint32_t k = Rnd() % 8;
	const uint32_t maxDim = k < 3 ? 64 : k < 6 ? 2048 : k < 7 ? 8192 : 0x40000;
	Put(s, 0x00, Rnd() % 8);
	Put(s, 0x04, 1 + Rnd() % maxDim);
	Put(s, 0x08, 1 + Rnd() % maxDim);
	Put(s, 0x0C, Rnd() % 4 ? 1 : 1 + Rnd() % 64);
	Put(s, 0x10, Rnd() % 4 == 0 ? Rnd() % 40 : Rnd() % 15);
	Put(s, 0x14, Format());
	Put(s, 0x18, Rnd() % 4 ? 0 : Rnd() % 4);
	Put(s, 0x1C, Rnd() & 0xF);
	static const uint32_t kTm[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 32, 0, 0, 32, 32, 4, 4};
	Put(s, 0x30, kTm[Rnd() % (sizeof(kTm) / 4)]);
	if (Rnd() % 50 == 0)
	{
		// never set up: one value no surface has
		const uint32_t at = 4 * (Rnd() % 6);
		static const uint32_t kField[] = {0x00, 0x18, 0x04, 0x08, 0x0C, 0x14};
		Put(s, kField[at / 4], 0x01000000 | Rnd());
	}
	if (Rnd() % 50 == 0)
	{
		// at the edge of what a surface has, either side
		static const uint32_t kField[] = {0x00, 0x18, 0x14};
		static const uint32_t kEdge[] = {50, 0x100, 0x10000};
		const uint32_t f = Rnd() % 3;
		Put(s, kField[f], kEdge[f] - 1 + Rnd() % 2);
	}
	if (Rnd() % 50 == 0)
	{
		// no width or height
		Put(s, 0x04, Rnd() % 2 ? 0 : Get(s, 0x04));
		Put(s, 0x08, Rnd() % 2 ? 0 : Get(s, 0x08));
	}
}

// the levels the C++ took: past 14 it wrote past the surface
static uint32_t OldLevels(const uint8_t* s)
{
	uint32_t levels = Get(s, 0x10);
	if (levels == 0)
		levels = 1;
	if (levels <= 1)
		return 1;
	uint32_t cap = BitLength(Get(s, 0x04));
	if (BitLength(Get(s, 0x08)) > cap)
		cap = BitLength(Get(s, 0x08));
	if (Get(s, 0x00) == 2 && BitLength(Get(s, 0x0C)) > cap)
		cap = BitLength(Get(s, 0x0C));
	return levels < cap ? levels : cap;
}

// whether the C++ divided by an alignment of 0 (it stopped with SIGFPE):
// the levels past the first are laid out from the surface as it ends
static bool OldDividedByZero(const uint8_t* c)
{
	const uint32_t levels = Get(c, 0x10);
	for (uint32_t level = 1; level < levels; level++)
	{
		addrlib_surface_t out;
		memset(&out, 0, sizeof(out));
		addrlib_surface_info(Get(c, 0x14), Get(c, 0x04), Get(c, 0x08), Get(c, 0x0C), Get(c, 0x00), Get(c, 0x30), Get(c, 0x18), level,
			&out, (Get(c, 0x1C) & 4) != 0, (Get(c, 0x1C) & 8) != 0);
		if (out.baseAlign == 0)
			return true;
	}
	return Get(c, 0x14) == 0x81 && Get(c, 0x38) == 0;
}

int main(int argc, char** argv)
{
	if (argc > 1 && !strcmp(argv[1], "--speed"))
	{
		uint8_t base[1024][GX2S_SIZE];
		for (int i = 0; i < 1024; i++)
		{
			for (;;)
			{
				MakeSurface(base[i]);
				uint8_t t[GX2S_SIZE];
				memcpy(t, base[i], GX2S_SIZE);
				if (!gx2s_calc_size(t) && OldLevels(base[i]) <= GX2S_MAX_LEVELS && !OldDividedByZero(t))
					break;
			}
		}
		for (int k = 0; k < 2; k++)
		{
			double best[2] = {1e30, 1e30};
			for (int r = 0; r < 5; r++)
				for (int w = 0; w < 2; w++)
				{
					uint8_t s[GX2S_SIZE];
					const auto t0 = std::chrono::steady_clock::now();
					for (int i = 0; i < 1024; i++)
					{
						memcpy(s, base[i], GX2S_SIZE);
						if (w)
							oracle_calc_size(s);
						else
							gx2s_calc_size(s);
					}
					const double t = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
					if (t < best[w])
						best[w] = t;
				}
			printf("speed: 1024 surfaces C %.3f ms old %.3f ms\n", best[0] * 1e3, best[1] * 1e3);
		}
		return 0;
	}
	uint32_t compared = 0, clamped = 0, placeholders = 0, mipped = 0, changed = 0, zeroAlign = 0;
	for (uint32_t r = 0; r < 60000 && !s_failed; r++)
	{
		uint8_t base[GX2S_SIZE];
		MakeSurface(base);
		uint8_t c[GX2S_SIZE + 64], o[GX2S_SIZE];
		memset(c, 0xEE, sizeof(c));
		memcpy(c, base, GX2S_SIZE);
		const bool ph = gx2s_calc_size(c);
		for (int i = GX2S_SIZE; i < GX2S_SIZE + 64; i++)
			CHECK(c[i] == 0xEE); // nothing past the surface
		CHECK(Get(c, 0x10) <= GX2S_MAX_LEVELS); // 0 for a surface of no width or height, as before
		if (ph)
			placeholders++;
		memcpy(o, base, GX2S_SIZE);
		uint8_t probe[GX2S_SIZE];
		memcpy(probe, base, GX2S_SIZE);
		if (!ph && OldLevels(base) > GX2S_MAX_LEVELS)
		{
			clamped++;
			continue;
		}
		if (OldDividedByZero(c))
		{
			zeroAlign++;
			continue;
		}
		oracle_calc_size(o);
		CHECK(memcmp(c, o, GX2S_SIZE) == 0);
		if (memcmp(c, o, GX2S_SIZE))
		{
			for (int i = 0; i < GX2S_SIZE; i += 4)
				if (Get(c, i) != Get(o, i))
					printf("  +0x%02x C %08x old %08x (was %08x)\n", i, Get(c, i), Get(o, i), Get(base, i));
		}
		compared++;
		if (Get(c, 0x10) > 1)
			mipped++;
		if (Get(c, 0x30) != Get(base, 0x30))
			changed++;
		// each level's pitch, slice size and swizzle offset, the swizzle
		for (uint32_t level = 0; level < 16; level++)
		{
			CHECK(gx2s_mip_pitch(c, level) == oracle_mip_pitch(o, level));
			CHECK(gx2s_mip_slice_size(c, level) == oracle_mip_slice_size(o, level));
			CHECK(gx2s_swizzle_offset(c, level) == oracle_swizzle_offset(o, level));
		}
		CHECK(gx2s_swizzle(c) == oracle_swizzle(o));
		const uint32_t sw = Rnd() % 2 ? Rnd() & 0xFF : Rnd();
		gx2s_set_swizzle(c, sw);
		oracle_set_swizzle(o, sw);
		CHECK(memcmp(c, o, GX2S_SIZE) == 0);
		CHECK(gx2s_swizzle(c) == oracle_swizzle(o));
		// the swizzle offset of any tile mode
		Put(c, 0x30, Rnd() % 40);
		Put(o, 0x30, Get(c, 0x30));
		for (uint32_t level = 0; level < 16; level++)
			CHECK(gx2s_swizzle_offset(c, level) == oracle_swizzle_offset(o, level));
	}
	printf("gx2_surface: %u compared (%u mipped, %u tile mode chosen), %u surfaces not set up, %u level counts held to the surface, %u with a level of no alignment\n",
		compared, mipped, changed, placeholders, clamped, zeroAlign);
	CHECK(compared > 20000 && mipped > 5000 && changed > 5000 && placeholders > 200 && clamped > 100 && zeroAlign > 100);
	// a sample count shifted past the word, which the C++ shifted undefined
	{
		uint8_t s[GX2S_SIZE];
		do
			MakeSurface(s);
		while (OldLevels(s) > GX2S_MAX_LEVELS);
		Put(s, 0x18, 0);
		const uint32_t one = gx2s_mip_slice_size(s, 0);
		Put(s, 0x18, 33);
		CHECK(gx2s_mip_slice_size(s, 0) == 0 || one != 0); // runs, the shift taken modulo the word
	}
	for (uint32_t f = 0; f < 0x10000; f++)
	{
		CHECK(gx2s_format_bits(f) == oracle_format_bits(f));
		CHECK((gx2s_is_compressed(f) ? 1u : 0u) == oracle_is_compressed(f));
		CHECK(gx2s_export_format(f) == oracle_export_format(f));
	}
	if (s_failed)
	{
		printf("gx2_surface_test: %d failed\n", s_failed);
		return 1;
	}
	printf("gx2_surface_test: all passed\n");
	return 0;
}
