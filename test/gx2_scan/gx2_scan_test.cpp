// gx2_scan.c (GX2's scan buffer sizes and the words of its scan buffer
// copy, swap, semaphores, GPU fences and user time stamps) against the C++
// it replaces (oracle_wrap.cpp)
#include <stdio.h>
#include <string.h>
#include <stdint.h>

#include "Cafe/OS/libs/gx2/gx2_scan.h"
#include "oracle.h"

static int s_fail;
static int s_checks;

#define CHECK(c, ...) do { s_checks++; if (!(c)) { s_fail++; if (s_fail < 40) { printf("FAIL %s:%d ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } } while (0)

static uint32_t s_rng = 0x13579BDF;
static uint32_t rnd(void)
{
	s_rng ^= s_rng << 13;
	s_rng ^= s_rng >> 17;
	s_rng ^= s_rng << 5;
	return s_rng;
}

static void compare(const char* what, uint32_t on, const uint32_t* ow, uint32_t cn, const uint32_t* cw, uint32_t iter)
{
	CHECK(on == cn, "%s %u: words %u/%u", what, iter, on, cn);
	for (uint32_t i = 0; i < on && i < cn; i++)
		CHECK(ow[i] == cw[i], "%s %u: word %u %08x/%08x", what, iter, i, ow[i], cw[i]);
}

static uint32_t any_size(void)
{
	switch (rnd() % 4)
	{
	case 0: return rnd() % 0x1000;
	case 1: return rnd() % 0x1000000;
	case 2: return 0xFFFFFFFF - rnd() % 0x1000;
	default: return rnd();
	}
}

static void test_sizes(void)
{
	static const uint32_t aligns[] = { 1, 0x100, 0x800, 0x1000, 0x2000, 3, 0x7FFFFFFF, 0x80000000 };
	for (uint32_t iter = 0; iter < 200000; iter++)
	{
		uint32_t image = any_size();
		uint32_t align = aligns[rnd() % 8];
		uint32_t buffering = rnd() % 8;
		if ((iter & 63) == 0)
			buffering = rnd();
		uint32_t mode = rnd() % 6;
		uint32_t ow, oh, cw, ch;
		uint32_t o = oracle_tv_size(mode, image, align, buffering, &ow, &oh);
		gx2v_tv_res(mode, &cw, &ch);
		CHECK(ow == cw && oh == ch, "tv res %u %ux%u/%ux%u", mode, ow, oh, cw, ch);
		CHECK(o == gx2v_tv_size(mode, image, align, buffering), "tv size %u %x %x %u: %x/%x", mode, image, align, buffering, o, gx2v_tv_size(mode, image, align, buffering));
		int32_t drc = (int32_t)(rnd() % 4) - 1;
		if ((iter & 15) == 0)
			drc = (int32_t)rnd();
		o = oracle_drc_size(drc, image, align, buffering, &ow, &oh);
		gx2v_drc_res(drc, &cw, &ch);
		CHECK(ow == cw && oh == ch, "drc res %d %ux%u/%ux%u", drc, ow, oh, cw, ch);
		CHECK(o == gx2v_drc_size(image, align, buffering), "drc size %x %x %u: %x/%x", image, align, buffering, o, gx2v_drc_size(image, align, buffering));
	}
	uint32_t w, h;
	// an unknown mode: as none, where the table was read past its end
	gx2v_tv_res(6, &w, &h);
	CHECK(w == 0 && h == 0, "unknown tv mode %ux%u", w, h);
	gx2v_tv_res(0xFFFFFFFF, &w, &h);
	CHECK(w == 0 && h == 0, "unknown tv mode %ux%u", w, h);
	CHECK(gx2v_tv_size(6, 0x1000, 0x100, 2) == gx2v_tv_size(0, 0x1000, 0x100, 2), "unknown tv mode size");
	// no alignment: no padding, where it divided by 0
	CHECK(gx2v_tv_size(5, 0x1001, 0, 2) == 0x2002, "no alignment %x", gx2v_tv_size(5, 0x1001, 0, 2));
	CHECK(gx2v_drc_size(0x1001, 0, 3) == 0x3003, "no alignment %x", gx2v_drc_size(0x1001, 0, 3));
}

static void test_copy(void)
{
	uint32_t ow[32], cw[GX2V_COPY_WORDS];
	uint8_t* m = oracle_memory();
	for (uint32_t iter = 0; iter < 20000; iter++)
	{
		for (uint32_t i = 0; i < 0x9C; i++)
			m[0x1000 + i] = (uint8_t)rnd();
		uint32_t target = rnd() % 8;
		uint32_t on = oracle_copy(0x1000, target, ow);
		uint32_t image = (uint32_t)m[0x1024] << 24 | (uint32_t)m[0x1025] << 16 | (uint32_t)m[0x1026] << 8 | m[0x1027];
		uint32_t cn = gx2v_copy_words(cw, m + 0x1000, oracle_phys(image), target);
		compare("copy", on, ow, cn, cw, iter);
	}
}

static void test_semaphore(void)
{
	uint32_t ow[32], cw[GX2V_SEM_WORDS];
	for (uint32_t iter = 0; iter < 20000; iter++)
	{
		uint32_t addr = rnd() & ~7u;
		int32_t mode = (int32_t)(rnd() % 4) - 1;
		if ((iter & 15) == 0)
			mode = (int32_t)rnd();
		uint32_t on = oracle_semaphore(addr, mode, ow);
		uint32_t cn = gx2v_semaphore_words(cw, oracle_phys(addr), mode);
		compare("semaphore", on, ow, cn, cw, iter);
	}
}

static void test_fence(void)
{
	uint32_t ow[32], cw[GX2V_FENCE_WORDS];
	for (uint32_t iter = 0; iter < 20000; iter++)
	{
		uint32_t addr = 0x100 + (rnd() % 0x1000) * 4;
		uint32_t mask = rnd(), op = (iter & 1) ? rnd() % 8 : rnd(), value = rnd();
		uint32_t on = oracle_fence(addr, mask, op, value, ow);
		uint32_t cn = gx2v_fence_words(cw, oracle_phys(addr), mask, op, value);
		compare("fence", on, ow, cn, cw, iter);
	}
}

static void test_stamp(void)
{
	uint32_t ow[32], cw[GX2V_STAMP_MAX];
	for (uint32_t iter = 0; iter < 40000; iter++)
	{
		uint32_t addr = 0x100 + (rnd() % 0x1000) * 8;
		uint64_t value = (uint64_t)rnd() << 32 | rnd();
		uint32_t type = rnd() % 3;
		uint32_t interrupt = (rnd() & 1) ? 0 : rnd();
		uint32_t on = oracle_stamp(addr, value, type, interrupt, ow);
		uint32_t cn = gx2v_stamp_words(cw, oracle_phys(addr), (uint32_t)(value >> 32), (uint32_t)value, type, interrupt != 0);
		CHECK(cn <= GX2V_STAMP_MAX, "stamp %u words", cn);
		compare("stamp", on, ow, cn, cw, iter);
	}
	CHECK(gx2v_stamp_words(cw, 0x100, 1, 2, 3, 1) == 0, "unknown event type");
	CHECK(gx2v_stamp_words(cw, 0x100, 1, 2, 0xFFFFFFFF, 0) == 0, "unknown event type");
}

static void test_swap(void)
{
	uint32_t w[GX2V_SWAP_WORDS];
	CHECK(gx2v_swap_words(w) == 4, "swap words");
	CHECK(w[0] == 0xC000F000u && w[1] == 0 && w[2] == 0xC000F800u && w[3] == 0, "swap %08x %08x %08x %08x", w[0], w[1], w[2], w[3]);
}

int main(void)
{
	test_sizes();
	test_copy();
	test_semaphore();
	test_fence();
	test_stamp();
	test_swap();
	printf("%s: %d checks, %d failed\n", s_fail ? "FAIL" : "pass", s_checks, s_fail);
	return s_fail ? 1 : 0;
}
