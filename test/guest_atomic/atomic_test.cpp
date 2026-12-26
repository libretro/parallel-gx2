// The guest's OS*Atomic in C (guest_atomic.c) against the old C++
// (oracle_wrap.cpp): two million random calls on words of the same value,
// every answer and the word after compared; then four threads at once on
// one word - adds, ands, ors and compare-and-swaps counted - to see none is
// lost (and, under ThreadSanitizer, no race).
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <thread>
#include <atomic>
#include <vector>

extern "C" {
#include "Cafe/OS/libs/coreinit/guest_atomic.h"
}
#include "oracle.h"

static unsigned failures;
static unsigned long long checks;

#define CHECK(c, ...) do { checks++; if (!(c)) { if (failures++ < 20) { printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } } while (0)

static uint64_t s_rng = 0x2545F4914F6CDD1Dull;
static uint64_t rnd64()
{
	s_rng ^= s_rng << 13;
	s_rng ^= s_rng >> 7;
	s_rng ^= s_rng << 17;
	return s_rng;
}

static uint64_t pick(uint64_t cur)
{
	// often the word's own value, for the compare-and-swaps to match
	return rnd64() % 3 == 0 ? cur : rnd64() >> (rnd64() % 64);
}

static uint32_t be32(const uint8_t* p) { return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3]; }
static uint64_t be64(const uint8_t* p) { return ((uint64_t)be32(p) << 32) | be32(p + 4); }

alignas(8) static uint8_t s_shared[8];

int main()
{
	alignas(8) uint8_t a[8], b[8];
	for (int k = 0; k < 8; k++)
		a[k] = b[k] = (uint8_t)rnd64();
	for (unsigned i = 0; i < 2000000; i++)
	{
		const unsigned op = (unsigned)(rnd64() % 12);
		const uint64_t c64 = be64(a);
		const uint32_t c32 = be32(a);
		const uint64_t v = pick(op < 4 ? c32 : c64), e = pick(op < 4 ? c32 : c64);
		bool same = true;
		switch (op)
		{
		case 0: same = oracle_swap32(a, (uint32_t)v) == gatomic_swap32(b, (uint32_t)v); break;
		case 1: same = oracle_cas32(a, (uint32_t)e, (uint32_t)v) == gatomic_cas32(b, (uint32_t)e, (uint32_t)v, NULL); break;
		case 2:
		{
			uint32_t po = 0, pc = 0;
			same = oracle_cas32ex(a, (uint32_t)e, (uint32_t)v, &po) == gatomic_cas32(b, (uint32_t)e, (uint32_t)v, &pc) && po == pc;
			break;
		}
		case 3: same = oracle_add32(a, (uint32_t)v) == gatomic_add32(b, (uint32_t)v); break;
		case 4: same = oracle_get64(a) == gatomic_get64(b) && be32(a) == gatomic_load32(b); break;
		case 5: same = oracle_set64(a, v) == gatomic_swap64(b, v); break;
		case 6: same = oracle_swap64(a, v) == gatomic_swap64(b, v); break;
		case 7: same = oracle_add64(a, v) == gatomic_add64(b, v); break;
		case 8:
		{
			// a mask that keeps the high half now and then
			const uint64_t m = v | (rnd64() % 2 ? ~0ull << 32 : 0);
			same = oracle_and64(a, m) == gatomic_and64(b, m);
			break;
		}
		case 9: same = oracle_or64(a, v) == gatomic_or64(b, v); break;
		case 10: same = oracle_cas64(a, e, v) == gatomic_cas64(b, e, v, NULL); break;
		default:
		{
			uint64_t po = 0, pc = 0;
			same = oracle_cas64ex(a, e, v, &po) == gatomic_cas64(b, e, v, &pc) && po == pc;
			break;
		}
		}
		CHECK(same && memcmp(a, b, 8) == 0, "call %u, op %u: the answer or the word differs", i, op);
		if (failures > 20)
			break;
	}

	// four threads at once on one word
	// started together, so they contend
	const unsigned threads = 4, each = 400000;
	static std::atomic<int> go, ready;
	memset(s_shared, 0, 8);
	{
		std::vector<std::thread> t;
		for (unsigned k = 0; k < threads; k++)
			t.emplace_back([] { ready++; while (!go.load()) {} for (unsigned i = 0; i < each; i++) gatomic_add32(s_shared, 3); });
		while (ready.load() != (int)threads) {}
		go = 1;
		for (auto& x : t)
			x.join();
	}
	CHECK(be32(s_shared) == threads * each * 3, "32-bit adds: %u", be32(s_shared));
	memset(s_shared, 0, 8);
	{
		std::vector<std::thread> t;
		for (unsigned k = 0; k < threads; k++)
			t.emplace_back([] {
				ready++;
				while (go.load() != 2) {}
				for (unsigned i = 0; i < each; i++)
				{
					// a compare-and-swap increment, retried on what it was
					uint64_t cur = gatomic_get64(s_shared);
					while (!gatomic_cas64(s_shared, cur, cur + 0x100000001ull, &cur))
						;
				}
			});
		while (ready.load() != 2 * (int)threads) {}
		go = 2;
		for (auto& x : t)
			x.join();
	}
	CHECK(be64(s_shared) == (uint64_t)threads * each * 0x100000001ull, "64-bit swaps: 0x%llx", (unsigned long long)be64(s_shared));
	memset(s_shared, 0, 8);
	{
		// each thread its own bits set and cleared, the others' never lost
		std::vector<std::thread> t;
		for (unsigned k = 0; k < threads; k++)
			t.emplace_back([k] {
				ready++;
				while (go.load() != 3) {}
				const uint64_t mine = 0xFFull << (k * 16);
				for (unsigned i = 0; i < each; i++)
				{
					gatomic_or64(s_shared, mine);
					gatomic_and64(s_shared, ~(1ull << (k * 16)));
					gatomic_add64(s_shared, 0);
				}
			});
		while (ready.load() != 3 * (int)threads) {}
		go = 3;
		for (auto& x : t)
			x.join();
	}
	CHECK(be64(s_shared) == 0x00FE00FE00FE00FEull, "64-bit bits: 0x%llx", (unsigned long long)be64(s_shared));

	printf("%llu checks, %u failures\n", checks, failures);
	printf(failures ? "FAIL\n" : "PASS\n");
	return failures ? 1 : 0;
}
