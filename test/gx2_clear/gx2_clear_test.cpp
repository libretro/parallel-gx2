// GX2's clears, occlusion queries and stream out in C
// (src/Cafe/OS/libs/gx2/gx2_clear.c) against Cemu's C++ as it was
// (oracle_clear.inc): the words GX2ClearBuffersEx, GX2ClearColor,
// GX2ClearDepthStencilEx and the GX2SetClear calls write for random buffers
// and values; the queries begun on the CPU and the GPU, their results of
// every state and the predication flags; stream out buffers with data and
// with GX2R buffers, and their contexts loaded, reset and saved. A color
// component the C++ converted undefined (negative, not a number, past 32
// bits) is held to 0 and the most.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <math.h>
#include "Cafe/OS/libs/gx2/gx2_clear.h"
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

static void Put(uint8_t* s, uint32_t at, uint32_t v)
{
	s[at] = (uint8_t)(v >> 24);
	s[at + 1] = (uint8_t)(v >> 16);
	s[at + 2] = (uint8_t)(v >> 8);
	s[at + 3] = (uint8_t)v;
}

static float Comp()
{
	return (float)(Rnd() % 100000) / 25000.0f; // 0 to 4
}

// the clear packet's words against what the C gives, after the header
static void CheckClear(const uint32_t* w, const uint8_t* color, const float rgba[4], const uint8_t* depth, float d, uint32_t st, uint32_t flags)
{
	uint32_t c[GX2C_CLEAR_WORDS];
	gx2c_clear_words(c, color, rgba, depth, d, st, flags);
	CHECK(memcmp(c, w, sizeof(c)) == 0);
}

int main()
{
	uint8_t* mem = oracle_memory();
	uint32_t w[256];
	uint8_t* color = mem + 0x1000;
	uint8_t* depth = mem + 0x2000;
	uint8_t* query = mem + 0x3000;
	uint8_t* so = mem + 0x4000;
	uint32_t clears = 0;
	for (uint32_t r = 0; r < 50000 && !s_failed; r++)
	{
		for (int i = 0; i < 0x100; i++)
		{
			color[i] = (uint8_t)Rnd();
			depth[i] = (uint8_t)Rnd();
		}
		Put(depth, 0x04, 1 + Rnd() % 4096);
		Put(depth, 0x08, 1 + Rnd() % 4096);
		const float rgba[4] = {Comp(), Comp(), Comp(), Comp()};
		const float d = (float)(Rnd() % 1000) / 999.0f;
		const uint32_t st = Rnd() & 0xFF, flags = Rnd() & 0xF;
		const bool withColor = Rnd() % 4 != 0, withDepth = Rnd() % 4 != 0;
		uint32_t n = oracle_clear_buffers(w, withColor ? color : NULL, withDepth ? depth : NULL, rgba, d, st, flags);
		uint32_t at = 0;
		if ((flags & 0xC) == 0xC)
		{
			CHECK(w[2] == gx2c_stencil_reg(st) && w[3] == gx2c_depth_reg(d));
			at = 4;
		}
		else if (flags & 0xC)
		{
			CHECK(w[2] == ((flags & 4) ? gx2c_depth_reg(d) : gx2c_stencil_reg(st)));
			at = 3;
		}
		CHECK(n == at + 24);
		CheckClear(w + at + 1, withColor ? color : NULL, rgba, withDepth ? depth : NULL, d, st, 1 | ((flags & 1) ? 2 : 0) | ((flags & 2) ? 4 : 0));

		n = oracle_clear_color(w, color, rgba);
		if ((color[0x1F] & 2) != 0)
		{
			CHECK(n == 24);
			CheckClear(w + 1, color, rgba, NULL, 0.0f, 0, 1);
		}
		else
			CHECK(n == 0);

		n = oracle_clear_depth_stencil(w, depth, d, st, flags);
		at = (flags & 0xC) == 0xC ? 4 : (flags & 0xC) ? 3 : 0;
		CHECK(n == at + 24);
		const float none[4] = {0, 0, 0, 0};
		CheckClear(w + at + 1, NULL, none, depth, d, st, ((flags & 1) ? 2 : 0) | ((flags & 2) ? 4 : 0));

		const int which = Rnd() % 3;
		n = oracle_set_clear(w, depth, d, st, which);
		if (which == 0)
			CHECK(n == 4 && w[2] == gx2c_stencil_reg(st) && w[3] == gx2c_depth_reg(d));
		else if (which == 1)
			CHECK(n == 3 && w[2] == gx2c_depth_reg(d));
		else
			CHECK(n == 3 && w[2] == gx2c_stencil_reg(st));
		clears++;
	}

	// queries
	uint32_t ready = 0, notReady = 0;
	for (uint32_t r = 0; r < 100000 && !s_failed; r++)
	{
		for (int i = 0; i < 0x40; i++)
			query[i] = (uint8_t)Rnd();
		const uint32_t type = Rnd() % 2 ? 0 : 2;
		uint8_t c[0x40];
		memcpy(c, query, 0x40);
		const uint32_t n = oracle_query_begin(w, type, query);
		if (type == 0)
		{
			gx2q_begin_cpu(c);
			CHECK(memcmp(c, query, 0x40) == 0);
			CHECK(n == 2 && w[1] == 0x3000);
		}
		else
		{
			CHECK(n == 8 * 5 + 2);
			for (uint32_t i = 0; i < 8; i++)
				CHECK(w[i * 5 + 1] == ((0x3000 + i * 8) | 2) && w[i * 5 + 4] == gx2q_gpu_write_value(i));
		}
		// results of every state: written, one not yet, the CPU's mark
		for (int i = 0; i < 0x40; i++)
			query[i] = (uint8_t)Rnd();
		if (Rnd() % 2)
		{
			query[7] &= 0x7F;
			query[15] &= 0x7F;
		}
		if (Rnd() % 4 == 0)
			gx2q_begin_cpu(query);
		else if (Rnd() % 4 == 0)
			memcpy(query + 36, "OCPU", 4); // the mark with the word before it set
		uint64_t pc = 0x1234, po = 0x5678;
		const bool okC = gx2q_result(query, &pc);
		const uint32_t okO = oracle_query_result(query, &po);
		CHECK(okC == (okO != 0));
		if (okC)
		{
			CHECK(pc == po);
			ready++;
		}
		else
			notReady++;
		const uint32_t dw = Rnd() % 3, mp = Rnd() % 3, qt = Rnd() % 4;
		const uint32_t k = oracle_conditional(w, qt, query, dw, mp);
		CHECK(k == 3 && w[1] == 0x3000 && w[2] == gx2q_predication_flags(qt, dw, mp));
	}
	printf("gx2_clear: %u clears, %u query results ready, %u not\n", clears, ready, notReady);
	CHECK(ready > 10000 && notReady > 10000);

	// stream out
	for (uint32_t r = 0; r < 100000 && !s_failed; r++)
	{
		for (int i = 0; i < 0x20; i++)
			so[i] = (uint8_t)Rnd();
		if (Rnd() % 2)
			Put(so, 0x04, 0);
		const uint32_t index = Rnd() % 4;
		uint32_t n = oracle_so_buffer(w, index, so);
		uint32_t addr, size;
		gx2so_buffer(so, &addr, &size);
		CHECK(n == 6 && w[2] == (size >> 2) && w[5] == (addr >> 8));
		const uint32_t mode = Rnd() % 3;
		n = oracle_so_context(w, index, so, mode);
		if (mode <= 1)
			CHECK(n == 6 && w[1] == gx2so_update_control(mode, index));
		else
			CHECK(n == 0);
		n = oracle_so_save(w, index, so);
		CHECK(n == 6 && w[1] == gx2so_update_control(2, index));
	}
	CHECK(gx2so_update_control(3, 0) == 0xFFFFFFFF);

	// color components the C++ converted undefined
	CHECK(gx2c_255ths(-1.0f) == 0 && gx2c_255ths(NAN) == 0 && gx2c_255ths(-0.0f) == 0);
	CHECK(gx2c_255ths(1e30f) == 0xFFFFFFFF && gx2c_255ths(INFINITY) == 0xFFFFFFFF);
	CHECK(gx2c_255ths(1.0f) == 255 && gx2c_255ths(0.5f) == 127);
	CHECK(gx2c_255ths(16843008.0f) == 0xFFFFFF00u); // the last float below 2^32, truncated
	if (s_failed)
	{
		printf("gx2_clear_test: %d failed\n", s_failed);
		return 1;
	}
	printf("gx2_clear_test: all passed\n");
	return 0;
}
