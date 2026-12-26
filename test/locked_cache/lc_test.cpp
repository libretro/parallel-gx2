// A core's locked cache in C (locked_cache.c) against the old C++
// (oracle_wrap.cpp): a million random calls on three cores' caches - sizes
// and addresses of any kind, the allocator's mask, count and answers
// compared after each; then what the C does where the old code went wrong
// (disabling DMA once more than it was enabled stopped the process, then
// left it enabled for good; a DMA of more than 128 blocks copied past the
// 4 KiB the length can say).
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <vector>

extern "C" {
#include "Cafe/OS/libs/coreinit/locked_cache.h"
}
#include "oracle.h"

static unsigned failures;
static unsigned long long checks;

static uint64_t s_rng = 0x9E3779B97F4A7C15ull;
static uint32_t rnd()
{
	s_rng ^= s_rng << 13;
	s_rng ^= s_rng >> 7;
	s_rng ^= s_rng << 17;
	return (uint32_t)(s_rng >> 16);
}

#define CHECK(c, ...) do { checks++; if (!(c)) { if (failures++ < 20) { printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } } while (0)

int main()
{
	locked_cache_t lc[3];
	std::vector<uint32_t> live[3];
	unsigned allocs = 0;
	for (unsigned c = 0; c < 3; c++)
		lc_init(&lc[c]);
	for (unsigned i = 0; i < 1000000; i++)
	{
		const unsigned c = rnd() % 3;
		const uint32_t base = oracle_lc_addr(c);
		const unsigned r = rnd() % 100;
		if (r < 40)
		{
			uint32_t size;
			switch (rnd() % 4)
			{
			case 0: size = (1 + rnd() % 8) * LC_GRANULE; break;
			case 1: size = rnd() % 0x1000; break;
			case 2: size = rnd() % (LC_SIZE + 0x400); break;
			default: size = rnd() % 8 == 0 ? rnd() : rnd() % 0x800; break;
			}
			const uint32_t o = oracle_lc_alloc(c, size);
			const uint32_t off = lc_alloc(&lc[c], size);
			const uint32_t n = off == LC_NONE ? 0 : base + off;
			CHECK(o == n, "alloc 0x%x: 0x%x, C 0x%x", size, o, n);
			if (n)
			{
				live[c].push_back(n);
				allocs++;
			}
		}
		else if (r < 75)
		{
			// one of its allocations, or anywhere in its window or out of it
			uint32_t addr;
			const unsigned k = rnd() % 8;
			if (k < 5 && !live[c].empty())
			{
				const size_t j = rnd() % live[c].size();
				addr = live[c][j];
				live[c][j] = live[c].back();
				live[c].pop_back();
			}
			else if (k < 7)
				addr = base + rnd() % LC_SIZE / (k == 5 ? LC_GRANULE : 1) * (k == 5 ? LC_GRANULE : 1);
			else
				addr = rnd();
			oracle_lc_dealloc(c, addr);
			// below the window, the offset wraps past LC_SIZE and is ignored
			lc_dealloc(&lc[c], addr - base);
		}
		else if (r < 85)
		{
			CHECK(oracle_lc_unallocated(c) == lc_unallocated(&lc[c]), "unallocated");
			CHECK(oracle_lc_allocatable(c) == lc_allocatable(&lc[c]), "allocatable");
		}
		else if (r < 92)
		{
			oracle_lc_enable(c);
			lc_dma_enable(&lc[c]);
		}
		else
		{
			// only while enabled: once more, the old code stopped the process
			if (lc[c].dma_enabled)
			{
				oracle_lc_disable(c);
				lc_dma_disable(&lc[c]);
			}
			CHECK((oracle_lc_enabled(c) != 0) == (lc[c].dma_enabled != 0), "dma enabled");
		}
		CHECK(!oracle_stopped, "the old code stopped on a call compared");
		CHECK(memcmp(oracle_lc_mask(c), lc[c].mask, LC_GRANULES) == 0 && oracle_lc_blocks(c) == lc[c].allocated,
			"core %u: mask or count differs after call %u", c, i);
		if (failures > 20)
			break;
	}
	// DMA lengths: as before up to 128 blocks, the 7-bit length past them
	for (uint32_t n = 0; n <= 128; n++)
		CHECK(oracle_lc_load_bytes(n) == lc_dma_bytes(n), "dma of %u blocks: %u, C %u", n, oracle_lc_load_bytes(n), lc_dma_bytes(n));
	CHECK(lc_dma_bytes(129) == 32 && lc_dma_bytes(256) == 128 * 32 && lc_dma_bytes(0xFFFFFFFFu) == 127 * 32, "dma past 128 blocks");

	// disabled once more than enabled: still disabled
	locked_cache_t d;
	lc_init(&d);
	lc_dma_disable(&d);
	CHECK(d.dma_enabled == 0, "disabled past 0");
	lc_dma_enable(&d);
	lc_dma_enable(&d);
	lc_dma_disable(&d);
	CHECK(d.dma_enabled == 1, "enabled twice, disabled once");

	printf("%u allocations\n", allocs);
	printf("%llu checks, %u failures\n", checks, failures);
	printf(failures ? "FAIL\n" : "PASS\n");
	return failures ? 1 : 0;
}
