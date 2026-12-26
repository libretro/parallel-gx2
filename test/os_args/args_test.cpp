// The title's arguments in C (src/Cafe/OS/libs/coreinit/os_args.c) against
// the C++ it replaces (oracle_wrap.cpp): random executable paths and launch
// strings to the same argc and the same strings behind argv (the old one
// kept them further apart: it stepped by the rest of the launch string, not
// the argument); and what it wrote past the block - a 33rd argument over
// argc and the strings, strings past the 4 KiB - left out, the block's
// neighbours untouched.
#include <stdio.h>
#include <string.h>
#include <string>
#include <vector>

#include "oracle.h"
extern "C" {
#include "Cafe/OS/libs/coreinit/os_args.h"
}

enum : uint32_t { ADDR = 0x1000, GUARD = 0x200, ARENA = ADDR + OS_ARGS_SIZE + GUARD };
static uint8_t g_a[ARENA], g_b[ARENA];
static unsigned g_checks, g_fail;
static uint64_t g_rng = 0x510E527FADE682D1ull;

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

static uint32_t be32(const uint8_t* p) { return (uint32_t)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }

// argc and the strings behind argv, each kept in the block
static bool args(const uint8_t* m, std::vector<std::string>& out)
{
	const uint8_t* blk = m + ADDR;
	uint32_t argc = be32(blk + OS_ARGS_ARGC);
	out.clear();
	if (argc > OS_ARGS_MAX)
		return false;
	for (uint32_t i = 0; i < argc; i++)
	{
		uint32_t a = be32(blk + 4 * i);
		if (a < ADDR + OS_ARGS_STORAGE || a >= ADDR + OS_ARGS_SIZE)
			return false;
		const uint8_t* z = (const uint8_t*)memchr(m + a, 0, ADDR + OS_ARGS_SIZE - a);
		if (!z)
			return false;
		out.push_back(std::string((const char*)m + a, z - (m + a)));
	}
	return true;
}

static std::string word(unsigned n)
{
	std::string w;
	for (unsigned k = 0; k < n; k++)
		w.push_back("abcXYZ-_=09.,"[rnd() % 13]);
	return w;
}

int main()
{
	std::vector<std::string> va, vb;
	for (unsigned t = 0; t < 30000; t++)
	{
		std::string path, argstr;
		unsigned parts = rnd() % 4;
		for (unsigned k = 0; k < parts; k++)
			path += word(1 + rnd() % 6) + "/";
		path += word(1 + rnd() % 10) + ".rpx";
		if (rnd() % 8)
		{
			argstr = rnd() % 2 ? path : word(rnd() % 8) + ".rpx";
			unsigned n = rnd() % 12;
			for (unsigned k = 0; k < n; k++)
			{
				argstr.append(rnd() % 3, ' ');
				if (rnd() % 6)
					argstr.push_back(' ');
				argstr += word(rnd() % 16);
			}
			argstr.append(rnd() % 3, ' ');
		}
		else if (rnd() % 2)
			argstr = word(rnd() % 20);
		memset(g_a, 0xA5, sizeof(g_a));
		memset(g_b, 0xA5, sizeof(g_b));
		oracle_build(g_a, ADDR, path.c_str(), argstr.c_str());
		bool all = os_args_build(g_b + ADDR, ADDR, path.c_str(), argstr.c_str());
		bool ra = args(g_a, va), rb = args(g_b, vb);
		check(ra && rb && all && va == vb, "arguments", path + " | " + argstr);
		check(g_b[ADDR - 1] == 0xA5 && g_b[ADDR + OS_ARGS_SIZE] == 0xA5, "neighbours");
	}
	// past argv's 32: the first 32 kept
	{
		std::string argstr = "x.rpx";
		for (int k = 0; k < 40; k++)
			argstr += " a" + std::to_string(k);
		memset(g_b, 0xA5, sizeof(g_b));
		check(!os_args_build(g_b + ADDR, ADDR, "/code/x.rpx", argstr.c_str()), "past 32 told");
		check(args(g_b, vb) && vb.size() == 32 && vb[0] == "x.rpx" && vb[1] == "a0" && vb[31] == "a30", "past 32 kept");
		check(memcmp(g_b + ADDR + OS_ARGS_SIZE, std::string(GUARD, (char)0xA5).data(), GUARD) == 0, "past 32 neighbours");
	}
	// past the 4 KiB: what fits kept, a shorter one after a long one too
	{
		std::string argstr = "x.rpx " + std::string(3000, 'p') + " " + std::string(2000, 'q') + " short";
		memset(g_b, 0xA5, sizeof(g_b));
		check(!os_args_build(g_b + ADDR, ADDR, "x.rpx", argstr.c_str()), "past 4 KiB told");
		check(args(g_b, vb) && vb.size() == 3 && vb[1].size() == 3000 && vb[2] == "short", "past 4 KiB kept");
		check(memcmp(g_b + ADDR + OS_ARGS_SIZE, std::string(GUARD, (char)0xA5).data(), GUARD) == 0, "past 4 KiB neighbours");
		// to the last byte
		uint32_t used = 0;
		os_args_clear(g_b + ADDR);
		std::string fill(OS_ARGS_STORE - 1, 'f');
		check(os_args_add(g_b + ADDR, ADDR, &used, fill.c_str(), (uint32_t)fill.size()) && used == OS_ARGS_STORE, "to the last byte");
		check(!os_args_add(g_b + ADDR, ADDR, &used, "", 0), "none past the last byte");
	}
	printf("%u checks, %s\n", g_checks, g_fail ? "FAIL" : "PASS");
	return g_fail ? 1 : 0;
}
