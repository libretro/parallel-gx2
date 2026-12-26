// What coreinit keeps for the GHS C runtime, in C (ghs_rt.c): a thread's
// TLS blocks against the old __tls_get_addr (oracle_wrap.cpp) - four
// threads asking for random modules' data at random offsets on two arenas
// holding the same bytes, every address, every byte and each thread's
// count and table compared - while the modules loaded stay as they were;
// then what the C does where the old code went wrong (a module loaded after
// a thread's table was made was looked up past the table's end, as the
// count was read as a word; module 0 or one with no TLS data stopped the
// process), and the stream table's flags and lock slots.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

extern "C" {
#include "Cafe/OS/libs/coreinit/ghs_rt.h"
}
#include "oracle.h"

extern uint8_t* memory_base;

static const uint32_t ARENA = 0x40000;
static uint8_t A[ARENA]; // the oracle's guest memory
static uint8_t B[ARENA]; // the C's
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

uint32_t oracle_max_module;
static uint8_t s_data[16][256];
static uint32_t s_size[16];
static uint32_t s_next[2]; // each arena's system area, bumped

bool oracle_section(uint32_t module, const uint8_t** data, uint32_t* size)
{
	if (module >= 16 || !s_size[module])
		return false;
	*data = s_data[module];
	*size = s_size[module];
	return true;
}

static uint32_t bump(int arena, uint32_t size, uint32_t align)
{
	s_next[arena] = (s_next[arena] + align - 1) & ~(align - 1);
	const uint32_t at = s_next[arena];
	s_next[arena] += size;
	return at;
}

uint32_t oracle_alloc(uint32_t size, uint32_t align)
{
	return bump(0, size, align);
}

static uint32_t c_alloc(void*, uint32_t size, uint32_t align)
{
	return bump(1, size, align);
}

static bool s_empty_is_data; // a loader that gives an empty section as data

static bool c_section(void*, uint32_t module, const uint8_t** data, uint32_t* size)
{
	if (s_empty_is_data && module < 16 && !s_size[module])
	{
		*data = s_data[module];
		*size = 0;
		return true;
	}
	return oracle_section(module, data, size);
}

static uint32_t c_get(uint8_t* thread, uint32_t module, uint32_t offset)
{
	ghs_tls_env_t env;
	env.alloc = c_alloc;
	env.section = c_section;
	env.user = NULL;
	env.max_module = oracle_max_module;
	return ghs_tls_get_addr(B, thread, thread + 4, module, offset, &env);
}

static uint32_t rd32(const uint8_t* p)
{
	return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
}

int main()
{
	unsigned made = 0;
	for (unsigned run = 0; run < 3000; run++)
	{
		for (uint32_t i = 0; i < ARENA; i++)
			A[i] = B[i] = (uint8_t)rnd();
		memory_base = A;
		s_next[0] = s_next[1] = 0x1000 + rnd() % 0x100;
		oracle_max_module = 1 + rnd() % 12;
		for (uint32_t m = 0; m < 16; m++)
		{
			s_size[m] = rnd() % 6 == 0 ? 0 : 1 + rnd() % 256;
			for (uint32_t k = 0; k < 256; k++)
				s_data[m][k] = (uint8_t)rnd();
		}
		uint8_t to[4][8], tc[4][8];
		memset(to, 0, sizeof(to));
		memset(tc, 0, sizeof(tc));
		for (unsigned op = 0; op < 60; op++)
		{
			const unsigned t = rnd() % 4;
			const uint32_t module = rnd() % (oracle_max_module + 1);
			const uint32_t offset = rnd() % 64;
			oracle_stopped = false;
			const uint32_t o = oracle_tls_get_addr(to[t], module, offset);
			const uint32_t c = c_get(tc[t], module, offset);
			if (oracle_stopped)
			{
				// module 0, or one with no TLS data: the old code stopped
				CHECK(c == 0 && (module == 0 || s_size[module] == 0), "module %u: 0x%x where the old code stopped", module, c);
				break;
			}
			CHECK(o == c, "thread %u module %u at %u: 0x%x, C 0x%x", t, module, offset, o, c);
			CHECK(memcmp(to[t], tc[t], 8) == 0 && memcmp(A, B, ARENA) == 0 && s_next[0] == s_next[1], "run %u op %u: memory differs", run, op);
			if (c && memcmp(B + c - offset, s_data[module], s_size[module]) != 0)
				CHECK(false, "module %u's data not copied", module);
			made += c != 0;
			if (failures > 20)
				break;
		}
	}

	// a module loaded after a thread's table was made: the table grows, the
	// blocks made before kept
	memset(B, 0, ARENA);
	s_next[1] = 0x1000;
	for (uint32_t m = 0; m < 16; m++)
		s_size[m] = 16 + m;
	oracle_max_module = 2;
	uint8_t th[8] = {0};
	const uint32_t first = c_get(th, 2, 0);
	CHECK(first && th[0] == 0 && th[1] == 3, "a table of 3 blocks: %u", (th[0] << 8) | th[1]);
	oracle_max_module = 9;
	const uint32_t later = c_get(th, 9, 4);
	CHECK(later && th[1] == 10 && c_get(th, 2, 0) == first, "grown to 10, module 2 kept: %u", (th[0] << 8) | th[1]);
	CHECK(memcmp(B + later - 4, s_data[9], s_size[9]) == 0, "module 9's data");
	CHECK(c_get(th, 10, 0) == 0 && c_get(th, 0, 0) == 0, "past those loaded, and module 0");
	s_size[5] = 0;
	CHECK(c_get(th, 5, 0) == 0, "a module of no TLS data");
	s_empty_is_data = true;
	CHECK(c_get(th, 5, 0) == 0, "a module of empty TLS data");

	// the stream table: stdin in, stdout and stderr out
	memset(B, 0xEE, ARENA);
	ghs_iob_init(B, 0x100);
	CHECK(rd32(B + 0x10C) == 0x1 && rd32(B + 0x11C) == (0x2 | 1u << 18) && rd32(B + 0x12C) == (0x2 | 2u << 18), "stream flags");
	CHECK(rd32(B + 0x100) == 0xEEEEEEEE && rd32(B + 0x130) == 0xEEEEEEEE, "nothing else written");
	// a stream's lock slot, its index in the table times 4
	for (uint32_t i = 0; i < GHS_FOPEN_MAX; i++)
		CHECK(ghs_flock_slot(0x1000, 0x2000, 0x1000 + i * GHS_IOB_SIZE) == 0x2000 + i * 4, "slot %u", i);
	CHECK(ghs_flock_slot(0x1000, 0x2000, 0x1000 + 0x18) == 0x2004, "inside an entry");

	printf("%u TLS addresses compared\n", made);
	printf("%llu checks, %u failures\n", checks, failures);
	printf(failures ? "FAIL\n" : "PASS\n");
	return failures ? 1 : 0;
}
