// proc_ui's callback entries and lists in C
// (src/Cafe/OS/libs/proc_ui/procui_cb.c) against the C++ they replace
// (oracle_wrap.cpp): lists of random entries and priorities (ties among
// them) built in the same order to the same bytes; and the memory asked
// for to the same sizes, the largest where the old sum wrapped round.
#include <stdio.h>
#include <string.h>
#include <string>

#include "oracle.h"
extern "C" {
#include "Cafe/OS/libs/proc_ui/procui_cb.h"
}

enum : uint32_t { ARENA = 0x40000, ENTRY0 = 0x1000, ENTRIES = 256 };
alignas(8) static uint8_t g_a[ARENA];
alignas(8) static uint8_t g_b[ARENA];
static unsigned g_checks, g_fail;
static uint64_t g_rng = 0xCBBB9D5DC1059ED8ull;

static uint32_t rnd()
{
	g_rng ^= g_rng << 13;
	g_rng ^= g_rng >> 7;
	g_rng ^= g_rng << 17;
	return (uint32_t)(g_rng >> 16);
}

static void check(bool ok, const char* what, const std::string& d = std::string())
{
	g_checks++;
	if (!ok)
	{
		if (g_fail < 20)
			printf("FAIL %s %s\n", what, d.c_str());
		g_fail++;
	}
}

static int32_t prio()
{
	switch (rnd() % 4)
	{
	case 0: return (int32_t)(rnd() % 5);
	case 1: return -(int32_t)(rnd() % 5);
	case 2: return (int32_t)(rnd() << 16 ^ rnd());
	default: return rnd() % 2 ? 0x7FFFFFFF : (int32_t)0x80000000;
	}
}

static void lists()
{
	for (unsigned run = 0; run < 500; run++)
	{
		for (uint32_t k = 0; k < ARENA; k++)
			g_a[k] = g_b[k] = (uint8_t)rnd();
		oracle_set_base(g_a);
		uint32_t head = 0;
		unsigned n = 1 + rnd() % ENTRIES;
		for (unsigned i = 0; i < n; i++)
		{
			uint32_t e = ENTRY0 + i * PROCUI_CB_SIZE, f = rnd() << 16 ^ rnd(), p = rnd() << 16 ^ rnd();
			uint64_t d = (uint64_t)rnd() << 40 ^ rnd();
			int32_t pr = prio();
			oracle_add(e, f, p, d, pr);
			procui_cb_fill(g_b, e, f, p, d, pr);
			head = procui_cb_insert(g_b, head, e);
		}
		check(head == oracle_head() && memcmp(g_a, g_b, ARENA) == 0, "list", std::to_string(run));
	}
}

static void sizes()
{
	for (unsigned t = 0; t < 200000; t++)
	{
		uint32_t s = rnd() % 4 ? rnd() % 0x100000 : rnd() << 16 ^ rnd(), c = rnd() % 4 ? rnd() % 0x1000 : rnd() << 16 ^ rnd();
		uint64_t want = (uint64_t)4 * s + (uint64_t)0x8C0 * c + 100;
		uint32_t b = procui_memory_size(s, c);
		if (want <= 0xFFFFFFFFu)
			check(b == oracle_memory_size(s, c), "size");
		else
			check(b == 0xFFFFFFFFu, "size past 32 bits");
	}
	check(procui_memory_size(0x4000, 4) == 0x4000 * 4 + 0x8C0 * 4 + 100, "size of a title's");
}

int main()
{
	lists();
	sizes();
	printf("%u checks, %s\n", g_checks, g_fail ? "FAIL" : "PASS");
	return g_fail ? 1 : 0;
}
