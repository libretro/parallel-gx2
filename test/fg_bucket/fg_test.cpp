// The foreground bucket's areas and copy data in C
// (src/Cafe/OS/libs/coreinit/fg_bucket.c) against the C++ they replace
// (oracle_wrap.cpp): the areas, the save area set up or kept, and random
// appends, cuts and clears of the copy data to the same bytes and results;
// and what the old one let through - a negative length, a count the guest
// wrote past the area - refused or cut.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "oracle.h"
extern "C" {
#include "Cafe/OS/libs/coreinit/fg_bucket.h"
}

enum : uint32_t { BUCKET = 0x10000, BUCKET_SIZE = 0x04000000 };
static uint8_t* g_a;
static uint8_t* g_b;
static unsigned g_checks, g_fail;
static uint64_t g_rng = 0xD1B54A32D192ED03ull;

static uint32_t rnd()
{
	g_rng ^= g_rng << 13;
	g_rng ^= g_rng >> 7;
	g_rng ^= g_rng << 17;
	return (uint32_t)(g_rng >> 16);
}

static void check(bool ok, const char* what)
{
	g_checks++;
	if (!ok)
	{
		if (g_fail < 20)
			printf("FAIL %s\n", what);
		g_fail++;
	}
}

static uint8_t* area(uint8_t* bucket, uint32_t id)
{
	uint32_t off = 0;
	fg_area(id, &off, nullptr);
	return bucket + off;
}

static bool same()
{
	return memcmp(g_a + BUCKET, g_b, BUCKET_SIZE) == 0;
}

static void scribble(uint32_t off, uint32_t len)
{
	for (uint32_t k = 0; k < len; k += 4)
	{
		uint32_t v = rnd();
		memcpy(g_a + BUCKET + off + k, &v, 4);
		memcpy(g_b + off + k, &v, 4);
	}
}

int main()
{
	g_a = (uint8_t*)calloc(1, BUCKET + BUCKET_SIZE);
	g_b = (uint8_t*)calloc(1, BUCKET_SIZE);
	oracle_set(g_a, BUCKET);
	for (uint32_t id = 0; id < 12; id++)
	{
		uint32_t off = 0xFFFFFFFFu, size = 0;
		bool has = fg_area(id, &off, &size);
		check(has == (id < FG_AREA_COUNT), "area known");
		check((has ? off : 0xFFFFFFFFu) == oracle_area(id), "area offset");
		if (has)
			check((uint64_t)off + size <= BUCKET_SIZE, "area in the bucket");
	}
	// the save area: set up (the copy area cleared) when not, kept when so
	for (int pass = 0; pass < 3; pass++)
	{
		scribble(0, BUCKET_SIZE);
		if (pass == 2)
		{
			memcpy(g_a + BUCKET + 0x3FFF000, "Save", 4);
			memcpy(g_b + 0x3FFF000, "Save", 4);
		}
		oracle_init();
		memset(area(g_b, FG_AREA_FREE), 0, FG_FREE_SIZE);
		fg_save_init(area(g_b, FG_AREA_SAVE), area(g_b, FG_AREA_COPY));
		check(same(), "save area");
	}
	// random copy data, from none (the kept area's count is the scribble's:
	// the old one copied to wherever it pointed)
	static uint8_t data[0x2000];
	oracle_clear();
	fg_copy_clear(area(g_b, FG_AREA_COPY));
	for (unsigned t = 0; t < 30000; t++)
	{
		uint8_t* copy = area(g_b, FG_AREA_COPY);
		bool ra, rb;
		switch (rnd() % 8)
		{
		case 0:
			oracle_clear();
			fg_copy_clear(copy);
			break;
		case 1:
		case 2:
		{
			// not negative: the old one took it for the count
			int32_t r = (int32_t)(rnd() % (oracle_size() + 2));
			ra = oracle_resize(r);
			rb = fg_copy_resize(copy, r);
			check(ra == rb, "resize");
			break;
		}
		default:
		{
			int32_t len = (int32_t)(rnd() % sizeof(data));
			for (int32_t k = 0; k < len; k++)
				data[k] = (uint8_t)rnd();
			ra = oracle_append(data, len);
			rb = fg_copy_append(copy, data, len);
			check(ra == rb, "append");
		}
		}
		check(oracle_size() == fg_copy_size(copy), "size");
		if (t % 1000 == 0)
			check(same(), "copy area");
	}
	check(same(), "copy area at the end");
	// filling it to the last byte, and one past
	{
		uint8_t* copy = area(g_b, FG_AREA_COPY);
		static uint8_t big[FG_COPY_MAX];
		fg_copy_clear(copy);
		oracle_clear();
		check(fg_copy_append(copy, big, FG_COPY_MAX) && oracle_append(big, FG_COPY_MAX), "fill");
		check(!fg_copy_append(copy, big, 1) && !oracle_append(big, 1), "one past full");
		check(fg_copy_size(copy) == FG_COPY_MAX, "full count");
	}
	// past the old one
	{
		uint8_t* copy = area(g_b, FG_AREA_COPY);
		fg_copy_clear(copy);
		check(fg_copy_append(copy, data, 16), "append 16");
		check(!fg_copy_append(copy, data, -8), "negative append refused");
		check(fg_copy_size(copy) == 16, "negative append leaves the count");
		check(!fg_copy_resize(copy, -1), "negative cut refused");
		check(fg_copy_size(copy) == 16, "negative cut leaves the count");
		// a count the guest wrote past the area
		memcpy(copy, "\xFF\xFF\xFF\xF0", 4);
		check(fg_copy_size(copy) == FG_COPY_MAX, "count past the area cut");
		uint8_t keep[16];
		memcpy(keep, g_b + BUCKET_SIZE - 16, 16);
		check(!fg_copy_append(copy, data, 0x20), "append past a bad count refused");
		check(memcmp(keep, g_b + BUCKET_SIZE - 16, 16) == 0, "nothing written");
		memcpy(copy, "\x00\x3F\xFF\xF0", 4);
		check(!fg_copy_append(copy, data, 0x20), "append past the end refused");
	}
	free(g_a);
	free(g_b);
	printf("%u checks, %s\n", g_checks, g_fail ? "FAIL" : "PASS");
	return g_fail ? 1 : 0;
}
