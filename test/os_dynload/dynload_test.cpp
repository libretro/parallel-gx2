// OSDynLoad's module name and record in C
// (src/Cafe/OS/libs/coreinit/os_dynload.c) against the C++ they replace
// (oracle_wrap.cpp): random paths of '/', '.' and letters to the same
// names, random modules to the same records; and a path longer than the
// old one's buffer (it copied past it) cut to the one given.
#include <stdio.h>
#include <string.h>
#include <string>

#include "oracle.h"
extern "C" {
#include "Cafe/OS/libs/coreinit/os_dynload.h"
}

static unsigned g_checks, g_fail;
static uint64_t g_rng = 0xA54FF53A5F1D36F1ull;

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

int main()
{
	static uint8_t arena[0x100];
	oracle_set_base(arena);
	for (unsigned t = 0; t < 100000; t++)
	{
		std::string path;
		unsigned len = rnd() % 64;
		for (unsigned k = 0; k < len; k++)
			path.push_back("ab/./.rplx"[rnd() % 10]);
		char a[512], b[512];
		oracle_name(path.c_str(), a);
		os_module_name(path.c_str(), b, sizeof(b));
		check(strcmp(a, b) == 0, "name", path);
	}
	// cut to the buffer given
	{
		std::string path = "/vol/content/";
		path.append(2000, 'x');
		path += ".rpl";
		char b[512];
		memset(b, 0x5A, sizeof(b));
		os_module_name(path.c_str(), b, sizeof(b));
		check(strlen(b) == 511 && b[0] == 'x', "long name cut");
		char s[8];
		os_module_name("dir/nn_act.rpl", s, sizeof(s));
		check(strcmp(s, "nn_act") == 0, "fits");
		os_module_name("dir/nn_acp.rpl", s, 4);
		check(strcmp(s, "nn_") == 0, "cut small");
		os_module_name("dir/x.rpl", s, 1);
		check(s[0] == '\0', "size 1");
	}
	for (unsigned t = 0; t < 100000; t++)
	{
		uint8_t a[OS_DYNLOAD_INFO_SIZE + 4], b[OS_DYNLOAD_INFO_SIZE + 4];
		memset(a, 0x77, sizeof(a));
		memset(b, 0x77, sizeof(b));
		uint32_t v[7];
		for (int k = 0; k < 7; k++)
			v[k] = rnd() << 16 ^ rnd();
		if (t % 7 == 0)
			v[0] = 0;
		oracle_record(a, v[0], v[1], v[2], v[3], v[4], v[5], v[6]);
		os_dynload_info(b, v[0], v[1], v[2], v[3], v[4], v[5], v[6]);
		check(memcmp(a, b, sizeof(a)) == 0, "record");
	}
	printf("%u checks, %s\n", g_checks, g_fail ? "FAIL" : "PASS");
	return g_fail ? 1 : 0;
}
