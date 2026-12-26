// OSGetSystemInfo's record in C (src/Cafe/OS/libs/coreinit/os_sysinfo.c)
// against the C++ it replaces (oracle_wrap.cpp) for random cycle counts,
// byte for byte but for core 1's L2: 2 MiB, where the old one had a typo
// (2 * 1024 * 1924).
#include <stdio.h>
#include <string.h>

#include "oracle.h"
extern "C" {
#include "Cafe/OS/libs/coreinit/os_sysinfo.h"
}

static unsigned g_checks, g_fail;
static uint64_t g_rng = 0x3C6EF372FE94F82Bull;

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

int main()
{
	alignas(8) uint8_t a[OS_SYSINFO_SIZE + 8], b[OS_SYSINFO_SIZE + 8];
	for (unsigned t = 0; t < 10000; t++)
	{
		uint64_t cycles = t < 3 ? t : (t & 1 ? rnd() : rnd() >> 20);
		memset(a, 0x5A, sizeof(a));
		memset(b, 0x5A, sizeof(b));
		oracle_sysinfo(a, cycles);
		os_sysinfo_init(b, cycles);
		check(memcmp(a, b, 0x14) == 0 && memcmp(a + 0x18, b + 0x18, sizeof(a) - 0x18) == 0, "record");
		check(b[0x14] == 0 && b[0x15] == 0x20 && b[0x16] == 0 && b[0x17] == 0, "core 1's L2 2 MiB");
	}
	printf("%u checks, %s\n", g_checks, g_fail ? "FAIL" : "PASS");
	return g_fail ? 1 : 0;
}
