// gx2_cmdbuf.c (GX2's command pool take, padding, read ahead, submission,
// display list calls and patches) against the C++ it replaces
// (oracle_wrap.cpp)
#include <stdio.h>
#include <string.h>
#include <stdint.h>

#include "Cafe/OS/libs/gx2/gx2_cmdbuf.h"
#include "oracle.h"

static int s_fail;
static int s_checks;

#define CHECK(c, ...) do { s_checks++; if (!(c)) { s_fail++; if (s_fail < 40) { printf("FAIL %s:%d ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } } while (0)

static uint32_t s_rng = 0x600DCAFE;
static uint32_t rnd(void)
{
	s_rng ^= s_rng << 13;
	s_rng ^= s_rng >> 17;
	s_rng ^= s_rng << 5;
	return s_rng;
}

static void put_be(uint8_t* p, uint32_t v)
{
	p[0] = (uint8_t)(v >> 24);
	p[1] = (uint8_t)(v >> 16);
	p[2] = (uint8_t)(v >> 8);
	p[3] = (uint8_t)v;
}

static void test_take(void)
{
	uint32_t taken = 0, waited = 0;
	for (uint32_t iter = 0; iter < 200000; iter++)
	{
		uint32_t pool = 0x400 + rnd() % 0xF0000;
		uint32_t read = rnd() % pool;
		uint32_t write = rnd() % pool;
		if ((iter & 7) == 0)
			write = read;
		else if ((iter & 7) == 1)
			write = read ? read - 1 : 0;
		uint32_t need;
		switch (rnd() % 4)
		{
		case 0: need = rnd() % 0x200; break;
		case 1: need = rnd() % 0x4000; break;
		case 2: need = rnd() % pool; break;
		default: need = rnd() % 0x20000; break;
		}
		uint32_t os = 0, cs = 0;
		// past the most the old one asked room for all it was asked and made a buffer of the most;
		// the room asked is the most now, so a request past the pool no longer waits for ever
		uint32_t osz = oracle_take(0x10000, pool, read, write, need < GX2CB_MAX_WORDS ? need : GX2CB_MAX_WORDS, &os);
		uint32_t csz = gx2cb_take(read, write, pool, gx2cb_need(need), &cs);
		CHECK(osz == csz && (osz == 0 || os == cs), "take pool %x read %x write %x need %x: %x@%x/%x@%x", pool, read, write, need, osz, os, csz, cs);
		if (csz)
		{
			taken++;
			// the new write index never reaches the read one
			CHECK((cs + csz) % pool != read, "write reaches read");
			CHECK(cs + csz <= pool, "past the pool");
		}
		else
			waited++;
	}
	CHECK(taken > 50000 && waited > 20000, "taken %u waited %u", taken, waited);
	// a buffer asked past the most is as big as the most, and fits where that fits
	uint32_t s;
	CHECK(gx2cb_need(0x30000) == GX2CB_MAX_WORDS && gx2cb_need(0xFFFFFFFF) == GX2CB_MAX_WORDS, "past the most");
	CHECK(gx2cb_take(0, 0, 0x100000, gx2cb_need(0x200000), &s) == GX2CB_MAX_WORDS && s == 0, "more than the pool");
	CHECK(gx2cb_need(0x20001) == GX2CB_MAX_WORDS && gx2cb_need(0x20000) == GX2CB_MAX_WORDS, "just past the most");
	CHECK(gx2cb_take(0, 0, 0x100000, 0x30000, &s) == GX2CB_MAX_WORDS, "a take past the most");
	// room of exactly the need, one word kept back, in each of the three places
	CHECK(gx2cb_take(0x1101, 0x1000, 0x10000, 0x100, &s) == 0x100 && s == 0x1000, "wrapped, exactly");
	CHECK(gx2cb_take(0x1100, 0x1000, 0x10000, 0x100, &s) == 0, "wrapped, one short");
	CHECK(gx2cb_take(0x0, 0xFEFF, 0x10000, 0x100, &s) == 0x100 && s == 0xFEFF, "at the end, exactly");
	CHECK(gx2cb_take(0x0, 0xFF00, 0x10000, 0x100, &s) == 0, "at the end, one short");
	CHECK(gx2cb_take(0x101, 0xFF80, 0x10000, 0x100, &s) == 0x100 && s == 0, "from the start, exactly");
	CHECK(gx2cb_take(0x100, 0xFF80, 0x10000, 0x100, &s) == 0, "from the start, one short");
	CHECK(gx2cb_need(0) == 0x100 && gx2cb_need(0x101) == 0x108 && gx2cb_need(0x1FFFF) == 0x20000, "need");
	// a pool too small to hold two of the least buffers: none, where buffers waited for ever
	CHECK(gx2cb_pool_words(0) == 0x100000, "default pool");
	CHECK(gx2cb_pool_words(0x804) == 0x201 && gx2cb_pool_words(0x800) == 0 && gx2cb_pool_words(4) == 0, "small pools");
}

static void test_read_ahead(void)
{
	for (uint32_t iter = 0; iter < 100000; iter++)
	{
		uint32_t size = 1 + rnd() % 0x20000;
		uint32_t words = (iter & 3) ? rnd() % (size + 1) : size - rnd() % 4 % size;
		CHECK(oracle_read_ahead(words, size) == gx2cb_read_ahead(words, size, 512), "read ahead %u of %u", words, size);
	}
	CHECK(gx2cb_read_ahead(0, 0x100, 512) == 0x100 && gx2cb_read_ahead(0, 0x1000, 512) == 512, "first");
	CHECK(gx2cb_read_ahead(0x100, 0x100, 512) == 0, "full");
}

static void test_pad_submit(void)
{
	uint32_t ow[16], cw[GX2CB_SUBMIT_MAX], flags;
	for (uint32_t w = 0; w < 48; w++)
		CHECK(oracle_pad(w) == gx2cb_pad(w), "pad %u: %u/%u", w, oracle_pad(w), gx2cb_pad(w));
	for (uint32_t iter = 0; iter < 20000; iter++)
	{
		uint32_t buffer = 0x1000 + (rnd() % 0x1000) * 4;
		uint32_t words = rnd() % 0x20000;
		uint32_t completion = (rnd() & 1) ? 0 : 0x20000 + (rnd() % 0x100) * 4;
		int marker = rnd() & 1;
		uint32_t on = oracle_submit(buffer, words, completion, marker, ow, &flags);
		uint32_t cn = gx2cb_submit_words(cw, oracle_phys(buffer), words, completion ? oracle_phys(completion) : 0, buffer + words * 4);
		CHECK(on == cn, "submit words %u/%u", on, cn);
		for (uint32_t i = 0; i < on && i < cn; i++)
			CHECK(ow[i] == cw[i], "submit %u word %u %08x/%08x", iter, i, ow[i], cw[i]);
		uint32_t addr = rnd(), size = rnd();
		on = oracle_call(addr, size, ow);
		cn = gx2cb_call_words(cw, oracle_phys(addr), size);
		CHECK(on == cn, "call words %u/%u", on, cn);
		for (uint32_t i = 0; i < on && i < cn; i++)
			CHECK(ow[i] == cw[i], "call %u word %u %08x/%08x", iter, i, ow[i], cw[i]);
	}
}

static void test_patch(void)
{
	uint8_t* m = oracle_memory();
	const uint32_t SH = 0x3000, DL = 0x4000;
	for (uint32_t iter = 0; iter < 50000; iter++)
	{
		for (uint32_t i = 0; i < 0x134; i++)
			m[SH + i] = (uint8_t)rnd();
		static const uint32_t ptrs[] = { 0x0C, 0xD4, 0x58, 0x50, 0xA8 };
		uint32_t type = 1 + rnd() % 5;
		if (rnd() & 1)
			put_be(m + SH + ptrs[type - 1], 0); // the GX2R buffer's program
		uint32_t offset = (rnd() % 0x100) * 4;
		uint32_t o = oracle_patch(DL, type, offset, SH);
		uint32_t addr = 0;
		CHECK(gx2cb_patch_program(type, m + SH, &addr) == 1, "patch type %u", type);
		CHECK(o == oracle_phys(addr) >> 8, "patch %u type %u: %08x/%08x", iter, type, o, oracle_phys(addr) >> 8);
	}
	uint32_t addr;
	for (uint32_t type = 0; type < 10; type++)
		if (type < 1 || type > 5)
			CHECK(gx2cb_patch_program(type, m + SH, &addr) == 0, "unsupported type %u", type);
	CHECK(gx2cb_patch_program(2, NULL, &addr) == 0, "no shader");
}

int main(void)
{
	test_take();
	test_read_ahead();
	test_pad_submit();
	test_patch();
	printf("%s: %d checks, %d failed\n", s_fail ? "FAIL" : "pass", s_checks, s_fail);
	return s_fail ? 1 : 0;
}
