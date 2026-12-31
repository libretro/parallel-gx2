// A GX2ColorBuffer's and GX2DepthBuffer's registers in C
// (src/Cafe/OS/libs/gx2/gx2_rt.c) against Cemu's C++ as it was
// (oracle_rt.inc): random buffers of every format (the depth ones among
// them), tile mode, sample count, size, view level and slices to the same
// bytes after GX2InitColorBufferRegs and GX2InitDepthBufferRegs, and the
// same color buffer base, depth info and depth view GX2SetColorBuffer and
// GX2SetDepthBuffer set. A view level past the 13 offsets the surface
// holds, which the C++ read past them, starts at the mips.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include "Cafe/OS/libs/gx2/gx2_rt.h"
#include "oracle.h"

static int s_failed;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); if (++s_failed > 20) exit(1); } } while (0)

static uint64_t s_rng = 0x7A3F19C05E21B8D3ull;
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

static uint32_t Format()
{
	static const uint16_t kDepth[] = {0x005, 0x011, 0x80E, 0x81C, 0x811};
	static const uint8_t kHw[] = {0x01, 0x02, 0x05, 0x06, 0x07, 0x08, 0x0A, 0x0B, 0x0C, 0x0D, 0x0E, 0x0F, 0x10, 0x11,
		0x13, 0x16, 0x19, 0x1A, 0x1B, 0x1C, 0x1D, 0x1E, 0x1F, 0x20, 0x22, 0x23, 0x27, 0x28, 0x29, 0x2A, 0x2B, 0x2F,
		0x30, 0x31, 0x32, 0x33, 0x34, 0x35};
	if (Rnd() % 4 == 0)
		return kDepth[Rnd() % 5];
	static const uint32_t kHigh[] = {0, 0x100, 0x200, 0x300, 0x400, 0x800, 0x500, 0xC00};
	return kHw[Rnd() % sizeof(kHw)] | kHigh[Rnd() % 8];
}

static void Make(uint8_t* b, uint32_t size)
{
	for (uint32_t i = 0; i < size; i++)
		b[i] = (uint8_t)Rnd();
	Put(b, 0x00, Rnd() % 8);
	Put(b, 0x04, 1 + Rnd() % (Rnd() % 4 ? 2048 : 8192));
	Put(b, 0x08, 1 + Rnd() % (Rnd() % 4 ? 2048 : 8192));
	Put(b, 0x0C, Rnd() % 4 ? 1 : 1 + Rnd() % 32);
	Put(b, 0x14, Format());
	Put(b, 0x18, Rnd() % 4 ? 0 : Rnd() % 4);
	static const uint32_t kTm[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 4, 4, 2};
	Put(b, 0x30, kTm[Rnd() % (sizeof(kTm) / 4)]);
	Put(b, 0x74, Rnd() % 3 ? Rnd() % 4 : Rnd() % 16);
	Put(b, 0x78, Rnd() % 4 ? Rnd() % 8 : Rnd());
	Put(b, 0x7C, Rnd() % 4 ? 1 + Rnd() % 8 : Rnd());
	if (Rnd() % 4 == 0)
		Put(b, 0x34, (Get(b, 0x34) & 0xFF00FFFF) | ((Rnd() % 16) << 16));
}

int main()
{
	uint32_t color = 0, past = 0, depth = 0;
	for (uint32_t r = 0; r < 100000 && !s_failed; r++)
	{
		uint8_t c[GX2RT_COLOR_SIZE], o[GX2RT_COLOR_SIZE];
		Make(c, GX2RT_COLOR_SIZE);
		memcpy(o, c, GX2RT_COLOR_SIZE);
		gx2rt_color_regs(c);
		oracle_color_regs(o);
		CHECK(memcmp(c, o, GX2RT_COLOR_SIZE) == 0);
		uint32_t addr, x;
		gx2rt_color_base(c, &addr, &x);
		if (Get(c, 0x74) <= 13)
		{
			CHECK((addr ^ x) == oracle_color_base(o));
			color++;
		}
		else
		{
			CHECK(addr == Get(c, 0x2C)); // the mips
			past++;
		}

		uint8_t d[GX2RT_DEPTH_SIZE], od[GX2RT_DEPTH_SIZE];
		Make(d, GX2RT_DEPTH_SIZE);
		memcpy(od, d, GX2RT_DEPTH_SIZE);
		gx2rt_depth_regs(d);
		oracle_depth_regs(od);
		CHECK(memcmp(d, od, GX2RT_DEPTH_SIZE) == 0);
		CHECK(gx2rt_depth_info(d) == oracle_depth_info(od));
		CHECK(gx2rt_view(Get(d, 0x78), Get(d, 0x7C)) == oracle_depth_view(od));
		depth++;
	}
	printf("gx2_rt: %u color buffers, %u with a view past the offsets, %u depth buffers\n", color, past, depth);
	CHECK(color > 50000 && past > 1000);
	if (s_failed)
	{
		printf("gx2_rt_test: %d failed\n", s_failed);
		return 1;
	}
	printf("gx2_rt_test: all passed\n");
	return 0;
}
