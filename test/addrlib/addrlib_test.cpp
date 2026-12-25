// The surface address library in C (src/Cafe/HW/Latte/LatteAddrLib/
// latte_addrlib.c) against Cemu's C++ as it was (oracle_*.cpp): surface info
// of random formats, sizes, dimensions, tile modes, AA and levels; mip and
// slice offsets; every pixel address function on surfaces laid out by it;
// the cached setup's fields. Inputs the old code divided by zero on or
// looped on for good are run on the C alone, which must give an answer.
// BENCH=1 times the per-pixel functions against the old ones.
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "Common/precompiled.h"
#include "Cafe/HW/Latte/LatteAddrLib/latte_addrlib.h"

#include "oracle.h"

static int failures;
static unsigned long compared;

static uint32_t rng_state = 0x1234567u;
static uint32_t rnd()
{
	rng_state ^= rng_state << 13;
	rng_state ^= rng_state >> 17;
	rng_state ^= rng_state << 5;
	return rng_state;
}

#define CHECK(x, ...)                                                    \
	do                                                                   \
	{                                                                    \
		compared++;                                                      \
		if (!(x) && failures++ < 20)                                     \
		{                                                                \
			fprintf(stderr, "%s:%d: %s: ", __FILE__, __LINE__, #x);      \
			fprintf(stderr, __VA_ARGS__);                                \
			fprintf(stderr, "\n");                                       \
		}                                                                \
	} while (0)

// the hardware formats of a known size (the old code divided by zero on the
// others)
static const uint32_t formats[] = {0x01, 0x02, 0x03, 0x05, 0x06, 0x07, 0x08, 0x09, 0x0A, 0x0B, 0x0C, 0x0D, 0x0E,
								   0x0F, 0x10, 0x11, 0x12, 0x13, 0x14, 0x15, 0x16, 0x17, 0x18, 0x19, 0x1A, 0x1B,
								   0x1C, 0x1D, 0x1E, 0x1F, 0x20, 0x22, 0x23, 0x31, 0x32, 0x33, 0x34, 0x35};

static uint32_t rnd_format()
{
	uint32_t f = formats[rnd() % (sizeof(formats) / sizeof(formats[0]))];
	// GX2's own bits above the hardware format
	if (rnd() % 2)
		f |= (rnd() % 16) << 8;
	return f;
}

static uint32_t rnd_dim_size()
{
	switch (rnd() % 4)
	{
	case 0: return 1 + rnd() % 16;
	case 1: return 1u << (rnd() % 13);
	default: return 1 + rnd() % 2048;
	}
}

struct surface_case
{
	uint32_t format, w, h, d, dim, tm, aa, level;
	bool depth, scan;
};

static surface_case rnd_surface()
{
	surface_case s;
	s.format = rnd_format();
	s.w = rnd_dim_size();
	s.h = rnd_dim_size();
	s.dim = rnd() % 8;
	s.d = (s.dim == 2 || s.dim == 4 || s.dim == 5 || s.dim == 7) ? 1 + rnd() % 64 : (rnd() % 4 ? 1 : rnd() % 8);
	if (s.dim == 3)
		s.d = rnd() % 3 == 0 ? rnd() % 6 : (rnd() % 2 ? 6 : 6 * (1 + rnd() % 4));
	switch (rnd() % 8)
	{
	case 0: s.tm = 16; break; // linear special
	case 1: s.tm = rnd() % 64; break;
	default: s.tm = rnd() % 16; break;
	}
	s.aa = (s.dim == 6 || s.dim == 7 || rnd() % 8 == 0) ? rnd() % 4 : 0;
	s.level = rnd() % 3 ? rnd() % 6 : rnd() % 14;
	s.depth = rnd() % 8 == 0;
	s.scan = rnd() % 8 == 0;
	return s;
}

static bool same(const surf_result& o, const addrlib_surface_t& c)
{
	return o.size == c.size && o.pitch == c.pitch && o.height == c.height && o.depth == c.depth && o.surfSize == c.surfSize
		&& o.hwTileMode == (uint32_t)c.hwTileMode && o.baseAlign == c.baseAlign && o.pitchAlign == c.pitchAlign
		&& o.heightAlign == c.heightAlign && o.depthAlign == c.depthAlign && o.bpp == c.bpp && o.pixelPitch == c.pixelPitch
		&& o.pixelHeight == c.pixelHeight && o.pixelBits == c.pixelBits && o.sliceSize == c.sliceSize
		&& o.pitchTileMax == c.pitchTileMax && o.heightTileMax == c.heightTileMax && o.sliceTileMax == c.sliceTileMax
		&& o.tileType == c.tileType && o.tileIndex == (uint32_t)c.tileIndex;
}

static void test_surfaces(unsigned count)
{
	for (unsigned i = 0; i < count; i++)
	{
		const surface_case s = rnd_surface();
		surf_result o;
		addrlib_surface_t c;
		oracle_surface_info(s.format, s.w, s.h, s.d, s.dim, s.tm, s.aa, s.level, s.depth, s.scan, o);
		addrlib_surface_info(s.format, s.w, s.h, s.d, s.dim, s.tm, s.aa, s.level, &c, s.depth, s.scan);
		CHECK(same(o, c), "fmt %x %ux%ux%u dim %u tm %u aa %u level %u: pitch %u/%u height %u/%u size %llu/%llu tm %u/%u align %u/%u",
			  s.format, s.w, s.h, s.d, s.dim, s.tm, s.aa, s.level, o.pitch, c.pitch, o.height, c.height,
			  (unsigned long long)o.surfSize, (unsigned long long)c.surfSize, o.hwTileMode, (uint32_t)c.hwTileMode,
			  o.baseAlign, c.baseAlign);
		// the mip offsets, hardware tile modes only
		if (s.tm < 16)
		{
			const int32_t mip = (int32_t)(rnd() % 10);
			const uint32_t swizzle = rnd();
			CHECK(oracle_mip_offset(s.format, s.w, s.h, s.d, s.dim, s.tm, swizzle, s.aa, mip)
					  == addrlib_mip_offset(s.format, s.w, s.h, s.d, s.dim, s.tm, swizzle, s.aa, mip),
				  "mip offset fmt %x tm %u mip %d", s.format, s.tm, mip);
			uint32_t oo, os, co, cs;
			int32_t osub, csub;
			const int32_t slice = (int32_t)(rnd() % (s.d + 1));
			const uint32_t phys = rnd() & ~0xFFu, phys_mip = rnd();
			oracle_mip_slice(phys, phys_mip, s.format, s.w, s.h, s.d, s.dim, s.tm, swizzle, s.aa, mip, slice, &oo, &os, &osub);
			addrlib_mip_slice_addr(phys, phys_mip, s.format, s.w, s.h, s.d, s.dim, s.tm, swizzle, s.aa, mip, slice, &co, &cs, &csub);
			CHECK(oo == co && os == cs && osub == csub, "mip slice fmt %x tm %u mip %d slice %d", s.format, s.tm, mip, slice);
		}
	}
}

static const uint32_t bpps[] = {8, 16, 32, 64, 128};

static void test_pixels(unsigned surfaces, unsigned pixels)
{
	static const unsigned kFields = 17;
	uint32_t fields[kFields + 512];
	for (unsigned i = 0; i < surfaces; i++)
	{
		const uint32_t bpp = bpps[rnd() % 5];
		const uint32_t tm = rnd() % 16;
		// thick tile modes take no MSAA (GX2 makes them thin): with 128 bpp
		// the old code divided by zero
		const bool thick = tm == 3 || tm == 7 || tm == 11 || tm == 13 || tm == 15;
		const uint32_t samples = thick || rnd() % 4 ? 1 : 1u << (rnd() % 4);
		// a pitch and height as GX2 lays them out; at times big enough that the
		// cached offsets wrap at 32 bits
		const bool big = rnd() % 8 == 0;
		const uint32_t pitch = ((1 + rnd() % 64) * 32) << (rnd() % (big ? 6 : 3));
		const uint32_t height = (1 + rnd() % 64) * (big ? 256 : 16);
		const uint32_t depth = 1 + rnd() % (big ? 256 : 16);
		const bool is_depth = rnd() % 4 == 0;
		const uint32_t ps = rnd() % 2, bs = rnd() % 4;
		const uint32_t slice = rnd() % depth;
		const uint32_t sample = rnd() % samples;

		CHECK(oracle_bank_swapped_width(tm, bpp, samples, pitch) == addrlib_bank_swapped_width(tm, bpp, samples, pitch),
			  "bank swapped width tm %u bpp %u samples %u pitch %u", tm, bpp, samples, pitch);
		for (unsigned p = 0; p < pixels; p++)
		{
			const uint32_t x = rnd() % pitch, y = rnd() % height, z = rnd() % 8;
			CHECK(oracle_linear(x, y, slice, sample, bpp, pitch, height, depth)
					  == addrlib_addr_linear(x, y, slice, sample, bpp, pitch, height, depth), "linear");
			CHECK(oracle_pixel_index(x, y, z, bpp, tm, is_depth) == addrlib_pixel_index(x, y, z, bpp, tm, is_depth),
				  "pixel index bpp %u tm %u", bpp, tm);
			if (tm == 2 || tm == 3)
				CHECK(oracle_micro(x, y, slice, bpp, pitch, height, tm, is_depth)
						  == addrlib_addr_micro(x, y, slice, bpp, pitch, height, tm, is_depth),
					  "micro tm %u bpp %u (%u,%u,%u)", tm, bpp, x, y, slice);
			if (tm >= 4)
				CHECK(oracle_macro(x, y, slice, sample, bpp, pitch, height, samples, tm, is_depth, ps, bs)
						  == addrlib_addr_macro(x, y, slice, sample, bpp, pitch, height, samples, tm, is_depth, ps, bs),
					  "macro tm %u bpp %u samples %u (%u,%u,%u,%u)", tm, bpp, samples, x, y, slice, sample);
		}
		if (tm < 4)
			continue;
		// the cached setup and addresses
		static addrlib_cached_t c;
		oracle_cached* o = oracle_setup_cached(slice, bpp, pitch, height, depth, samples, tm, is_depth, ps, bs, fields, kFields);
		memset(&c, 0, sizeof(c));
		addrlib_setup_cached(&c, slice, 0, bpp, pitch, height, depth, samples, tm, is_depth, ps, bs);
		const uint32_t cf[] = {c.pixelOffsetMul, c.bytesPerPixel, c.microTileThickness, c.microTileBits, c.microTileBytes,
							   c.microTileType, c.rotation, c.macroTilePitch, c.macroTileHeight, c.macroTilePitchBits,
							   c.macroTileHeightBits, c.macroTilesPerRow, c.macroTileBytes, c.bankSwapWidth, c.sliceBytes,
							   c.sliceIn, c.c0};
		for (unsigned k = 0; k < kFields; k++)
			CHECK(fields[k] == cf[k], "cached field %u tm %u: %u/%u", k, tm, fields[k], cf[k]);
		for (unsigned k = 0; k < 512; k++)
			CHECK(fields[kFields + k] == c.microTilePixelIndexTable[k], "cached pixel table %u", k);
		for (unsigned p = 0; p < pixels; p++)
		{
			const uint32_t x = rnd() % pitch, y = rnd() % height;
			CHECK(oracle_cached_addr(x, y, o) == addrlib_addr_macro_cached(x, y, &c), "cached tm %u (%u,%u)", tm, x, y);
			if (tm == 4 && samples == 1)
				CHECK(oracle_cached_tm04(x, y, o) == addrlib_addr_macro_cached_tm04(x, y, &c), "cached tm04 (%u,%u)", x, y);
		}
	}
}

// the bank swap width over sizes and sample counts powers of two or not
// (the C shifts for the first and divides for the rest), as far as the old
// code did not divide by zero (bpp 0)
static void test_bank_widths(unsigned count)
{
	for (unsigned i = 0; i < count; i++)
	{
		const uint32_t tm = rnd() % 16;
		const uint32_t bpp = rnd() % 2 ? 1 + rnd() % 256 : 1u << (rnd() % 9);
		const uint32_t samples = rnd() % 2 ? 1 + rnd() % 16 : 1u << (rnd() % 5);
		const uint32_t pitch = 1 + (rnd() % 3 ? rnd() % 8192 : rnd() % 64);
		CHECK(oracle_bank_swapped_width(tm, bpp, samples, pitch) == addrlib_bank_swapped_width(tm, bpp, samples, pitch),
			  "bank swapped width tm %u bpp %u samples %u pitch %u: %u/%u", tm, bpp, samples, pitch,
			  oracle_bank_swapped_width(tm, bpp, samples, pitch), addrlib_bank_swapped_width(tm, bpp, samples, pitch));
	}
}

// a level or AA count past 31 shifts as an x86 build did, by its low 5 bits
static void test_wide_shifts(unsigned count)
{
	for (unsigned i = 0; i < count; i++)
	{
		const surface_case s = rnd_surface();
		const uint32_t level = 1 + rnd() % 31;
		addrlib_surface_t a, b;
		addrlib_surface_info(s.format, s.w, s.h, s.d, s.dim, s.tm, s.aa, level, &a, s.depth, s.scan);
		addrlib_surface_info(s.format, s.w, s.h, s.d, s.dim, s.tm, s.aa, level + 32, &b, s.depth, s.scan);
		CHECK(memcmp(&a, &b, sizeof(a)) == 0, "level %u and %u differ", level, level + 32);
		addrlib_surface_info(s.format, s.w, s.h, s.d, s.dim, s.tm, s.aa + 32, s.level, &b, s.depth, s.scan);
		addrlib_surface_info(s.format, s.w, s.h, s.d, s.dim, s.tm, s.aa, s.level, &a, s.depth, s.scan);
		CHECK(memcmp(&a, &b, sizeof(a)) == 0, "aa %u and %u differ", s.aa, s.aa + 32);
	}
}

// anything a title can give, on the C alone: an answer, no trap, no hang
static void test_any_input(unsigned count)
{
	volatile uint32_t sink = 0;
	for (unsigned i = 0; i < count; i++)
	{
		addrlib_surface_t c;
		uint32_t off, size;
		int32_t sub;
		const uint32_t format = rnd() % 4 ? rnd() & 0xFFF : rnd();
		const uint32_t w = rnd() % 4 ? rnd() % 5000 : rnd(), h = rnd() % 4 ? rnd() % 5000 : rnd();
		const uint32_t d = rnd() % 4 ? rnd() % 100 : rnd();
		const uint32_t dim = rnd() % 10, tm = rnd() % 40, aa = rnd() % 4 ? rnd() % 4 : rnd() % 64;
		const uint32_t level = rnd() % 4 ? rnd() % 16 : rnd() % 64;
		addrlib_surface_info(format, w, h, d, dim, tm, aa, level, &c, rnd() % 2, rnd() % 2);
		sink += (uint32_t)c.surfSize;
		sink += addrlib_mip_offset(format, w, h, d, dim, tm & 15, rnd(), aa, (int32_t)(rnd() % 16));
		addrlib_mip_slice_addr(rnd(), rnd(), format, w, h, d, dim, tm & 15, rnd(), aa, (int32_t)(rnd() % 16) - 1,
							   (int32_t)(rnd() % 64), &off, &size, &sub);
		sink += off + size;
		const uint32_t bpp = rnd() % 4 ? bpps[rnd() % 5] : rnd() % 256;
		const uint32_t samples = rnd() % 10, pitch = rnd() % 3 ? rnd() % 4096 : 0;
		sink += addrlib_bank_swapped_width(tm & 15, bpp, samples, pitch);
		sink += addrlib_addr_macro(rnd() % 4096, rnd() % 4096, rnd() % 16, rnd() % 8, bpp, pitch, rnd() % 4096, samples,
								   4 + rnd() % 12, rnd() % 2, rnd() % 2, rnd() % 4);
		static addrlib_cached_t cc;
		addrlib_setup_cached(&cc, rnd() % 16, 0, bpp, pitch, rnd() % 4096, 1 + rnd() % 16, samples, 4 + rnd() % 12,
							 rnd() % 2, rnd() % 2, rnd() % 4);
		sink += addrlib_addr_macro_cached(rnd() % 4096, rnd() % 4096, &cc);
	}
	(void)sink;
}

template<typename F>
static double time_ns(F f, double n)
{
	auto t0 = std::chrono::steady_clock::now();
	f();
	auto t1 = std::chrono::steady_clock::now();
	return std::chrono::duration<double, std::nano>(t1 - t0).count() / n;
}

// the best of 8 runs each, old and C alternating which goes first
static void bench()
{
	static addrlib_cached_t c;
	uint32_t fields[17 + 512];
	const uint32_t pitch = 1024, height = 1024;
	oracle_cached* o = oracle_setup_cached(0, 32, pitch, height, 1, 1, 4, 0, 1, 2, fields, 17);
	addrlib_setup_cached(&c, 0, 0, 32, pitch, height, 1, 1, 4, 0, 1, 2);
	volatile uint32_t sink = 0;
	const double px = (double)pitch * height;
	auto old_tm04 = [&] { for (uint32_t y = 0; y < height; y++) for (uint32_t x = 0; x < pitch; x++) sink += oracle_cached_tm04(x, y, o); };
	auto c_tm04 = [&] { for (uint32_t y = 0; y < height; y++) for (uint32_t x = 0; x < pitch; x++) sink += addrlib_addr_macro_cached_tm04(x, y, &c); };
	auto old_cached = [&] { for (uint32_t y = 0; y < height; y++) for (uint32_t x = 0; x < pitch; x++) sink += oracle_cached_addr(x, y, o); };
	auto c_cached = [&] { for (uint32_t y = 0; y < height; y++) for (uint32_t x = 0; x < pitch; x++) sink += addrlib_addr_macro_cached(x, y, &c); };
	auto old_macro = [&] { for (uint32_t y = 0; y < height; y++) for (uint32_t x = 0; x < pitch; x++) sink += oracle_macro(x, y, 0, 0, 32, pitch, height, 1, 8, false, 1, 2); };
	auto c_macro = [&] { for (uint32_t y = 0; y < height; y++) for (uint32_t x = 0; x < pitch; x++) sink += addrlib_addr_macro(x, y, 0, 0, 32, pitch, height, 1, 8, false, 1, 2); };
	double best[6] = {1e9, 1e9, 1e9, 1e9, 1e9, 1e9};
	const int rounds = getenv("BENCH_ONLY") ? 1 : 8;
	for (int r = 0; r < rounds; r++)
	{
		double t[6];
		if (r & 1)
		{
			t[1] = time_ns(c_tm04, px); t[0] = time_ns(old_tm04, px);
			t[3] = time_ns(c_cached, px); t[2] = time_ns(old_cached, px);
			t[5] = time_ns(c_macro, px); t[4] = time_ns(old_macro, px);
		}
		else
		{
			t[0] = time_ns(old_tm04, px); t[1] = time_ns(c_tm04, px);
			t[2] = time_ns(old_cached, px); t[3] = time_ns(c_cached, px);
			t[4] = time_ns(old_macro, px); t[5] = time_ns(c_macro, px);
		}
		for (int k = 0; k < 6; k++)
			if (t[k] < best[k])
				best[k] = t[k];
	}
	printf("bench (ns a pixel, best of 8): cached tm04 old %.2f C %.2f; cached old %.2f C %.2f; macro 2B old %.2f C %.2f\n",
		   best[0], best[1], best[2], best[3], best[4], best[5]);
}

int main()
{
	if (getenv("BENCH_ONLY"))
	{
		bench();
		return 0;
	}
	test_surfaces(400000);
	test_pixels(4000, 200);
	test_bank_widths(2000000);
	test_wide_shifts(100000);
	test_any_input(200000);
	if (getenv("BENCH"))
		bench();
	printf("addrlib: %lu values compared with the C++ as it was\n", compared);
	if (failures)
	{
		printf("addrlib_test: %d failure(s)\n", failures);
		return 1;
	}
	printf("addrlib_test: all passed\n");
	return 0;
}
