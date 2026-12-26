// coreinit's register interfaces' addresses in C
// (src/Cafe/OS/libs/coreinit/hw_regs.c) against the C++ they replace
// (oracle_wrap.cpp) for every interface and the registers within them;
// and what the old one let through - a kernel register past the sixteen,
// an address past 4 GiB - refused.
#include <stdio.h>

#include "oracle.h"
extern "C" {
#include "Cafe/OS/libs/coreinit/hw_regs.h"
}

static unsigned g_checks, g_fail;

static void check(bool ok, const char* what, uint32_t a, uint32_t b)
{
	g_checks++;
	if (!ok)
	{
		if (g_fail < 20)
			printf("FAIL %s %u %u\n", what, a, b);
		g_fail++;
	}
}

int main()
{
	for (uint32_t iface = 0; iface < 12; iface++)
	{
		for (uint32_t off = 0; off < 0x10000; off += 2)
			check(hw_regs_user(iface, off) == oracle_user(iface, off), "user", iface, off);
		for (uint32_t reg = 0; reg < HW_REGS_SYS_COUNT; reg++)
			check(hw_regs_sys(iface, reg) == oracle_sys(iface, reg), "sys", iface, reg);
		// past the sixteen: the old one read the next interface's
		for (uint32_t reg = HW_REGS_SYS_COUNT; reg < 0x400; reg++)
			check(hw_regs_sys(iface, reg) == 0, "sys past the sixteen", iface, reg);
		check(hw_regs_sys(iface, 0x40000000u) == 0, "sys register wrapping", iface, 0);
	}
	check(hw_regs_sys(3, 15) == 0x0D00021Cu + 60, "ACR VI last", 3, 15);
	check(hw_regs_sys(6, 0) == 0x0D006400u, "SI first", 6, 0);
	// an offset past 4 GiB: the old one wrapped
	check(hw_regs_user(0, 0xFFFFFFF0u) == 0, "user past 4 GiB", 0, 0xFFFFFFF0u);
	check(hw_regs_user(0, 0xFFFFFFFFu - 0x0C1E0000u) == 0xFFFFFFFFu, "user to 4 GiB", 0, 0);
	check(hw_regs_user(1, 4) == 0, "user interface not known", 1, 4);
	printf("%u checks, %s\n", g_checks, g_fail ? "FAIL" : "PASS");
	return g_fail ? 1 : 0;
}
