// A vertex attribute format's size and alignment and the hash of a fetch
// shader's program in C (src/Cafe/HW/Latte/Core/fetch_fmt.c) against Cemu's
// C++ as it was (oracle_fmt.inc): every format value of 32 bits' worth
// that matters and random ones, and random programs of every size.
// --speed times the hash.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <vector>
#include <chrono>
#include "Cafe/HW/Latte/Core/fetch_fmt.h"
#include "oracle.h"

static int s_failed;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); if (++s_failed > 20) exit(1); } } while (0)

static uint64_t s_rng = 0x853C49E6748FEA9Bull;
static uint32_t Rnd()
{
	s_rng ^= s_rng << 13;
	s_rng ^= s_rng >> 7;
	s_rng ^= s_rng << 17;
	return (uint32_t)(s_rng >> 16);
}

int main(int argc, char** argv)
{
	std::vector<uint32_t> prog(1 << 16);
	for (size_t i = 0; i < prog.size(); i++)
		prog[i] = Rnd();
	if (argc > 1 && !strcmp(argv[1], "--speed"))
	{
		volatile uint64_t sink = 0;
		for (int k = 0; k < 2; k++)
		{
			double best[2] = {1e30, 1e30};
			for (int r = 0; r < 9; r++)
				for (int w = 0; w < 2; w++)
				{
					const auto t0 = std::chrono::steady_clock::now();
					for (int n = 0; n < 200; n++)
						sink += w ? oracle_hash(prog.data(), (uint32_t)prog.size() * 4) : fs_program_hash(prog.data(), (uint32_t)prog.size() * 4);
					const double t = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
					if (t < best[w])
						best[w] = t;
				}
			printf("speed: hash C %.3f ms old %.3f ms\n", best[0] * 1e3, best[1] * 1e3);
		}
		return 0;
	}
	uint32_t taken = 0;
	for (uint32_t f = 0; f < 0x1000; f++)
	{
		CHECK(fs_attrib_size(f) == oracle_size(f));
		CHECK(fs_attrib_alignment(f) == oracle_alignment(f));
		taken += fs_attrib_size(f) != 0;
	}
	CHECK(taken == 18);
	for (uint32_t i = 0; i < 100000; i++)
	{
		const uint32_t f = Rnd() << (Rnd() % 24);
		CHECK(fs_attrib_size(f) == oracle_size(f));
		CHECK(fs_attrib_alignment(f) == oracle_alignment(f));
	}
	for (uint32_t i = 0; i < 20000; i++)
	{
		const uint32_t size = i < 64 ? i : Rnd() % 2048;
		const uint32_t at = Rnd() % 1024;
		CHECK(fs_program_hash(prog.data() + at, size) == oracle_hash(prog.data() + at, size));
	}
	if (s_failed)
	{
		printf("fetch_fmt_test: %d failed\n", s_failed);
		return 1;
	}
	printf("fetch_fmt_test: all passed\n");
	return 0;
}
