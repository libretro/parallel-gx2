// nn_save's paths in C (src/Cafe/OS/libs/nn_save/save_path.c) against the
// C++ they replace (oracle_wrap.cpp): random persistent ids, title ids and
// sub paths of every length up to and past FSA's limit to the same paths
// and the same fit; another title's on the internal storage the same, one
// on USB storage not found (the old one gave it a path never written); and
// SAVEInit's directories.
#include <stdio.h>
#include <string.h>
#include <string>
#include <vector>

#include "oracle.h"
extern "C" {
#include "Cafe/OS/libs/nn_save/save_path.h"
}

static unsigned g_checks, g_fail;
static uint64_t g_rng = 0x1F83D9AB5BE0CD19ull;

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

static std::string sub(unsigned len)
{
	std::string s;
	for (unsigned k = 0; k < len; k++)
		s.push_back("abc/._-XYZ09"[rnd() % 12]);
	return s;
}

int main()
{
	char a[ORACLE_PATH_MAX], b[ORACLE_PATH_MAX];
	for (unsigned t = 0; t < 200000; t++)
	{
		uint32_t pid = rnd() % 4 == 0 ? 0 : (rnd() << 16 ^ rnd());
		uint64_t title = (uint64_t)(rnd() << 16 ^ rnd()) << 32 | (rnd() << 16 ^ rnd());
		unsigned len = rnd() % 3 == 0 ? ORACLE_PATH_MAX - 70 + rnd() % 100 : rnd() % 80;
		std::string s = sub(len);
		const char* sp = rnd() % 8 == 0 ? nullptr : s.c_str();
		memset(a, 0x5A, sizeof(a));
		memset(b, 0x5A, sizeof(b));
		bool ra = oracle_own(a, pid, sp), rb = save_path_own(b, ORACLE_PATH_MAX, pid, sp);
		check(ra == rb && (!ra || strcmp(a, b) == 0), "own", std::to_string(len));
		int ro = oracle_other(a, 3, title, pid, sp);
		bool rc = save_path_other(b, ORACLE_PATH_MAX, title, pid, sp);
		check((ro == 0) == rc && (ro != 0 || strcmp(a, b) == 0), "other", std::to_string(len));
		check(strlen(b) < ORACLE_PATH_MAX, "ended");
	}
	// the limit: size - 2 characters fit, one more does not
	{
		std::string prefix = "/vol/save/common/";
		std::string s(ORACLE_PATH_MAX - 2 - prefix.size(), 'p');
		check(save_path_own(b, ORACLE_PATH_MAX, 0, s.c_str()) && strlen(b) == ORACLE_PATH_MAX - 2, "to the limit");
		s.push_back('q');
		check(!save_path_own(b, ORACLE_PATH_MAX, 0, s.c_str()) && b[0] == '\0', "one past the limit");
		check(!save_path_own(b, 1, 0, nullptr), "no room");
		check(save_path_own(b, ORACLE_PATH_MAX, 0x80000001u, "x") && strcmp(b, "/vol/save/80000001/x") == 0, "own's form");
		check(save_path_other(b, ORACLE_PATH_MAX, 0x0005000010101D00ull, 0, nullptr) && strcmp(b, "/vol/storage_mlc01/usr/save/00050000/10101d00/user/common/") == 0, "other's form");
	}
	// another title on USB storage (box 4): the old one gave a path it
	// never wrote; the core's NOT_FOUND now
	memset(a, 0x5A, sizeof(a));
	check(oracle_other(a, 4, 1, 1, "x") == 0 && (unsigned char)a[0] == 0x5A, "the old one's USB path never written");
	check(oracle_other(a, 0xFF, 1, 1, "x") == -6, "no box not found");
	for (unsigned t = 0; t < 2000; t++)
	{
		uint64_t title = (uint64_t)(rnd() << 16 ^ rnd()) << 32 | (rnd() << 16 ^ rnd());
		std::vector<std::string> made;
		oracle_title_dirs(title, made);
		uint32_t high = (uint32_t)(title >> 32) & ~0xCu, low = (uint32_t)title;
		bool same = made.size() == 3;
		for (int d = 0; d < 3 && same; d++)
			same = save_path_title_dir(b, 256, high, low, d) && made[d] == b;
		check(same, "title dirs");
	}
	printf("%u checks, %s\n", g_checks, g_fail ? "FAIL" : "PASS");
	return g_fail ? 1 : 0;
}
