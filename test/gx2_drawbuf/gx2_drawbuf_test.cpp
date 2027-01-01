// GX2's draw and GX2R buffer computations in C
// (src/Cafe/OS/libs/gx2/gx2_drawbuf.c) against Cemu's C++ as it was
// (oracle_drawbuf.inc): the indices of immediate draws of every index type
// and count to the packet's limit and past it, random indices, to the same
// words; attribute buffers to the same resource words; GX2R buffers' sizes
// allocated and alignments for every use. An index type neither 16 nor 32
// bits, which left the C++'s count unset, is refused; a buffer's size past
// what 32 bits hold, which wrapped round (to a size of 0 allocated), is
// held to the most; an attribute buffer past its buffer's end has none.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include "Cafe/OS/libs/gx2/gx2_drawbuf.h"
#include "oracle.h"

static int s_failed;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); if (++s_failed > 20) exit(1); } } while (0)

static uint64_t s_rng = 0xBB67AE8584CAA73Bull;
static uint32_t Rnd()
{
	s_rng ^= s_rng << 13;
	s_rng ^= s_rng >> 7;
	s_rng ^= s_rng << 17;
	return (uint32_t)(s_rng >> 16);
}

static uint32_t Swap(uint32_t v)
{
	return (v >> 24) | ((v >> 8) & 0xFF00) | ((v << 8) & 0xFF0000) | (v << 24);
}

static uint32_t s_words[0x4100];
static uint32_t s_packed[0x4000];

int main()
{
	uint8_t* mem = oracle_memory();
	for (uint32_t i = 0; i < 0x20000; i++)
		mem[i] = (uint8_t)Rnd();
	static const uint32_t kTypes[] = {0, 1, 4, 9};
	uint32_t draws = 0, refused = 0;
	for (uint32_t r = 0; r < 3000 && !s_failed; r++)
	{
		const uint32_t type = kTypes[Rnd() % 4];
		uint32_t count;
		switch (Rnd() % 4)
		{
		case 0: count = Rnd() % 41; break;
		case 1: count = 0x3FFE - 2 + Rnd() % 5; break; // about the 32-bit limit
		case 2: count = 0x7FFC - 4 + Rnd() % 9; break; // about the 16-bit limit
		default: count = Rnd() % 0x8000; break;
		}
		const uint32_t addr = (Rnd() % 0x400) * 4 + (Rnd() % 4 == 0 ? 2 : 0);
		const uint32_t n = oracle_immediate(s_words, count, type, addr);
		const uint32_t w = gx2d_immediate_words(type, count);
		if (w == GX2D_IMMEDIATE_REFUSED)
		{
			CHECK(n == 0); // the C++ wrote nothing either
			refused++;
			continue;
		}
		CHECK(n == 13 + w);
		if (n != 13 + w)
			printf("  type %u count %u: old %u words, C %u\n", type, count, n, w);
		gx2d_immediate_pack(s_packed, mem + addr, 0, w, type);
		CHECK(memcmp(s_packed, s_words + 13, (size_t)w * 4) == 0);
		// in runs, as the core writes them
		for (uint32_t i = 0; i < w; i += 256)
		{
			const uint32_t k = w - i < 256 ? w - i : 256;
			uint32_t run[256];
			gx2d_immediate_pack(run, mem + addr, i, k, type);
			CHECK(memcmp(run, s_words + 13 + i, (size_t)k * 4) == 0);
		}
		draws++;
	}
	printf("gx2_drawbuf: %u immediate draws, %u refused past the packet\n", draws, refused);
	CHECK(draws > 1000 && refused > 100);
	for (uint32_t t = 0; t < 16; t++)
		if (t != 0 && t != 1 && t != 4 && t != 9)
			CHECK(gx2d_immediate_words(t, 1) == GX2D_IMMEDIATE_REFUSED);
	CHECK(gx2d_immediate_words(0, 0xFFFFFFFF) == GX2D_IMMEDIATE_REFUSED); // the count + 1 wrapped round

	for (uint32_t r = 0; r < 100000 && !s_failed; r++)
	{
		uint32_t c[7];
		const uint32_t index = Rnd() % 16, size = Rnd() % 8 ? Rnd() % 0x10000 : Rnd(), stride = Rnd() % 8 ? Rnd() % 256 : Rnd();
		const uint32_t addr = Rnd() % 0x10000;
		const uint32_t n = oracle_attrib(s_words, index, size, stride, addr);
		gx2d_attrib_words(c, addr, size, stride);
		CHECK(n == 9 && Swap(s_words[1]) == 0x8C0 + index * 7);
		for (int i = 0; i < 7; i++)
			CHECK(Swap(s_words[2 + i]) == c[i]);

		const uint32_t es = Rnd() % 4 ? Rnd() % 0x1000 : Rnd(), ec = Rnd() % 4 ? Rnd() % 0x10000 : Rnd();
		const uint64_t bytes = (uint64_t)es * ec;
		if (bytes <= 0xFFFFFFC0u)
			CHECK(gx2r_allocation_size(es, ec) == oracle_allocation_size(es, ec));
		else
			CHECK(gx2r_allocation_size(es, ec) == 0xFFFFFFC0u);
		const uint32_t flags = Rnd() & 0x7FF0;
		CHECK(gx2r_alignment(flags) == oracle_alignment(flags));
		const uint32_t off = Rnd() % 4 ? Rnd() % (size + 1) : Rnd();
		CHECK(gx2r_attrib_size(size, off) == (off < size ? size - off : 0));
	}
	// sizes that fit 32 bits but not rounded up to 64
	CHECK(gx2r_allocation_size(1, 0xFFFFFFC0u) == 0xFFFFFFC0u);
	CHECK(gx2r_allocation_size(1, 0xFFFFFFC1u) == 0xFFFFFFC0u && oracle_allocation_size(1, 0xFFFFFFC1u) == 0);
	CHECK(gx2r_allocation_size(1, 0xFFFFFFFFu) == 0xFFFFFFC0u);
	// a size the C++ wrapped round to 0 allocated
	CHECK(oracle_allocation_size(0x10000, 0x10000) == 0 && gx2r_allocation_size(0x10000, 0x10000) == 0xFFFFFFC0u);
	if (s_failed)
	{
		printf("gx2_drawbuf_test: %d failed\n", s_failed);
		return 1;
	}
	printf("gx2_drawbuf_test: all passed\n");
	return 0;
}
