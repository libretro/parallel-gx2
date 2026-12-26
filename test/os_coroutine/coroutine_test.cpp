// The guest's coroutines in C (src/Cafe/OS/libs/coreinit/os_coroutine.c)
// against the C++ they replace (oracle_wrap.cpp): saves of random registers
// to the same bytes, loads of random bytes to the same registers (those a
// coroutine does not keep left as they were), the init's two words; and a
// coroutine at 0 or running past the guest's 4 GiB refused, nothing
// written.
#include <stdio.h>
#include <string.h>

#include "oracle.h"
extern "C" {
#include "Cafe/OS/libs/coreinit/os_coroutine.h"
}

enum { ARENA = 0x10000 };
alignas(8) static uint8_t g_a[ARENA];
alignas(8) static uint8_t g_b[ARENA];
static unsigned g_checks, g_fail;
static uint64_t g_rng = 0x2545F4914F6CDD1Dull;

static uint64_t rnd()
{
	g_rng ^= g_rng << 13;
	g_rng ^= g_rng >> 7;
	g_rng ^= g_rng << 17;
	return g_rng;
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

static void random_regs(oracle_regs_t* r)
{
	for (int i = 0; i < 32; i++)
		r->gpr[i] = (uint32_t)rnd();
	for (int i = 0; i < 64; i++)
		r->fpr[i] = rnd();
	r->lr = (uint32_t)rnd();
	r->cr = (uint32_t)rnd();
	r->gqr1 = (uint32_t)rnd();
}

int main()
{
	oracle_set_base(g_a);
	for (unsigned t = 0; t < 20000; t++)
	{
		// eight-aligned as the old one's struct wants
		uint32_t co = (0x100 + (uint32_t)(rnd() % (ARENA - 0x100 - OS_COROUTINE_SIZE))) & ~7u;
		oracle_regs_t r, ra, rb;
		switch (t % 3)
		{
		case 0:
			random_regs(&r);
			oracle_save(co, &r);
			check(os_coroutine_save(g_b, co, r.lr, r.cr, r.gqr1, r.gpr, r.fpr), "save taken");
			check(memcmp(g_a, g_b, ARENA) == 0, "save");
			break;
		case 1:
			for (uint32_t k = 0; k < OS_COROUTINE_SIZE; k++)
				g_a[co + k] = g_b[co + k] = (uint8_t)rnd();
			random_regs(&r);
			ra = r;
			rb = r;
			oracle_load(co, &ra);
			check(os_coroutine_load(g_b, co, &rb.lr, &rb.cr, &rb.gqr1, rb.gpr, rb.fpr), "load taken");
			check(memcmp(&ra, &rb, sizeof(ra)) == 0, "load");
			break;
		default:
		{
			uint32_t lr = (uint32_t)rnd(), sp = (uint32_t)rnd();
			oracle_init(co, lr, sp);
			check(os_coroutine_init(g_b, co, lr, sp), "init taken");
			check(memcmp(g_a, g_b, ARENA) == 0, "init");
		}
		}
	}
	// at 0 or past the 4 GiB: refused before any byte is touched (a base
	// that would fault if one were)
	{
		uint8_t* nowhere = (uint8_t*)(uintptr_t)16;
		oracle_regs_t r;
		random_regs(&r);
		check(!os_coroutine_valid(0), "0 refused");
		check(os_coroutine_valid(0xFFFFFE80u), "last one taken");
		check(!os_coroutine_valid(0xFFFFFE81u), "past the end refused");
		check(!os_coroutine_valid(0xFFFFFFF0u), "far past the end refused");
		check(!os_coroutine_save(nowhere, 0, r.lr, r.cr, r.gqr1, r.gpr, r.fpr), "save at 0");
		check(!os_coroutine_save(nowhere, 0xFFFFFF00u, r.lr, r.cr, r.gqr1, r.gpr, r.fpr), "save past the end");
		oracle_regs_t keep = r;
		check(!os_coroutine_load(nowhere, 0xFFFFFF00u, &r.lr, &r.cr, &r.gqr1, r.gpr, r.fpr), "load past the end");
		check(memcmp(&keep, &r, sizeof(r)) == 0, "load past the end leaves the registers");
		check(!os_coroutine_init(nowhere, 0, 1, 2), "init at 0");
	}
	printf("%u checks, %s\n", g_checks, g_fail ? "FAIL" : "PASS");
	return g_fail ? 1 : 0;
}
