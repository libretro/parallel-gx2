// sysapp's argument walk, title ids and UPIDs in C
// (src/Cafe/OS/libs/sysapp/sys_args.c) against the C++ they replace
// (oracle_wrap.cpp): random copy data of arguments, and of them broken
// byte by byte, to the same arguments and results - where the old one
// stopped the process (its asserts raise SIGTRAP) the C stops the walk at
// the same argument; every system application in every region; and title
// ids of every kind to the same UPID, those that stopped it -1.
#include <stdio.h>
#include <string.h>
#include <string>
#include <vector>

#include "oracle.h"
extern "C" {
#include "Cafe/OS/libs/sysapp/sys_args.h"
}

static unsigned g_checks, g_fail;
static uint64_t g_rng = 0x9B05688C2B3E6C1Full;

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

static void each(void* ctx, const char* name, const uint8_t* data, uint32_t size)
{
	oracle_arg_t a;
	a.name = name;
	a.data.assign(data, data + size);
	((std::vector<oracle_arg_t>*)ctx)->push_back(a);
}

static bool same(const std::vector<oracle_arg_t>& a, const std::vector<oracle_arg_t>& b)
{
	if (a.size() != b.size())
		return false;
	for (size_t i = 0; i < a.size(); i++)
		if (a[i].name != b[i].name || a[i].data != b[i].data)
			return false;
	return true;
}

static std::string show(const std::vector<uint8_t>& d)
{
	std::string s;
	for (size_t i = 0; i < d.size() && i < 120; i++)
		s += (d[i] >= 32 && d[i] < 127) ? (char)d[i] : '.';
	return s;
}

static void add_arg(std::vector<uint8_t>& buf)
{
	static const char* names[] = { "sys:anchor", "sys:pack", "mode", "slot_id", "mii", "jump_to", "a", "x y" };
	std::string name = rnd() % 10 ? names[rnd() % 8] : std::string(55 + rnd() % 8, 'n');
	unsigned size = rnd() % 4 == 0 ? 0 : rnd() % 64;
	for (unsigned k = 0; k < size; k++)
		buf.push_back((uint8_t)rnd());
	std::string tag;
	if (size == 0 && rnd() % 2)
		tag = "<" + name + ">";
	else
	{
		const char* fmt[] = { " size=", "  size =", " size==", " size= " };
		tag = "<" + name + fmt[rnd() % 4] + (rnd() % 20 == 0 ? "+" : "") + std::to_string(size) + (rnd() % 20 == 0 ? "x" : "") + ">";
	}
	buf.insert(buf.end(), tag.begin(), tag.end());
}

static void walks()
{
	for (unsigned t = 0; t < 60000; t++)
	{
		std::vector<uint8_t> buf;
		unsigned n = rnd() % 6;
		for (unsigned k = 0; k < n; k++)
			add_arg(buf);
		// broken: bytes changed, cut, or garbage
		unsigned kind = rnd() % 4;
		if (kind == 1 && !buf.empty())
		{
			unsigned m = 1 + rnd() % 3;
			for (unsigned k = 0; k < m; k++)
				buf[rnd() % buf.size()] = (uint8_t)"<> =]s9-+\0a"[rnd() % 11];
		}
		else if (kind == 2 && !buf.empty())
			buf.erase(buf.begin(), buf.begin() + rnd() % buf.size());
		else if (kind == 3)
			for (unsigned k = rnd() % 40; k; k--)
				buf.push_back((uint8_t)"<>size= 0123456789-ab]"[rnd() % 22]);
		std::vector<oracle_arg_t> a, b;
		int ra = oracle_parse(buf.data(), (int32_t)buf.size(), a);
		int rb = sys_args_parse(buf.data(), (int32_t)buf.size(), each, &b);
		check((ra == -1 ? rb == 1 : ra == rb) && same(a, b), "walk", std::to_string(ra) + " " + std::to_string(rb) + " " + show(buf));
	}
	// ones the old one stopped the process at
	{
		struct { const char* s; size_t len; unsigned args; } cases[] = {
			{ "]", 1, 0 },
			{ "ab<x size=5>", 12, 0 },                 // more data than there is
			{ "<x size=-3>", 11, 0 },                  // a negative size
			{ "<x size=99999999>", 17, 0 },            // past 8 MiB
			{ "<x foo>", 7, 0 },                       // not a size
			{ "<a><b size=1>", 13, 1 },                // b's data is a's '>', then 'a'
			{ "zz<a>]<b>", 9, 1 },
		};
		for (auto& c : cases)
		{
			std::vector<oracle_arg_t> b;
			check(sys_args_parse((const uint8_t*)c.s, (int32_t)c.len, each, &b) == 1 && b.size() == c.args, "stops", c.s);
		}
		// atol's spaces before the digits, a tab among them
		{
			std::vector<oracle_arg_t> a, b2;
			const char* s = "abcde<x size=\t5>";
			int32_t n = (int32_t)strlen(s);
			check(oracle_parse((const uint8_t*)s, n, a) == 0 && sys_args_parse((const uint8_t*)s, n, each, &b2) == 0 && same(a, b2) && b2.size() == 1 && b2[0].data.size() == 5, "a tab before the size");
		}
		// the largest data taken, one byte more not (the old one stopped)
		{
			std::vector<uint8_t> big(SYS_ARG_DATA_MAX - 1, 'd');
			std::string tag = "<big size=" + std::to_string(SYS_ARG_DATA_MAX - 1) + ">";
			big.insert(big.end(), tag.begin(), tag.end());
			std::vector<oracle_arg_t> a, b2;
			check(oracle_parse(big.data(), (int32_t)big.size(), a) == 0 && sys_args_parse(big.data(), (int32_t)big.size(), each, &b2) == 0 && same(a, b2), "largest data");
			big.assign(SYS_ARG_DATA_MAX, 'd');
			tag = "<big size=" + std::to_string(SYS_ARG_DATA_MAX) + ">";
			big.insert(big.end(), tag.begin(), tag.end());
			b2.clear();
			check(oracle_parse(big.data(), (int32_t)big.size(), a) == -1 && sys_args_parse(big.data(), (int32_t)big.size(), each, &b2) == 1 && b2.empty(), "past the largest data");
		}
		std::vector<oracle_arg_t> b;
		check(sys_args_parse((const uint8_t*)"", 0, each, &b) == 0 && b.empty(), "none");
		check(sys_args_parse((const uint8_t*)"q<a size=1>", 11, nullptr, nullptr) == 0, "no callback");
	}
}

static void title_ids()
{
	for (uint32_t app = 0; app < SYS_APP_COUNT + 4; app++)
		for (uint32_t region = 0; region < 12; region++)
		{
			uint64_t a = oracle_title_id(app, region), b = sys_app_title_id(app, region);
			if (app < SYS_APP_COUNT)
				check(a == b, "title id", std::to_string(app));
			else
				check(a == ~0ull && b == 0, "title id past the table", std::to_string(app));
		}
	check(sys_app_title_id(0xFFFFFFFFu, 1) == 0, "title id far past");
}

static void upids()
{
	for (unsigned t = 0; t < 200000; t++)
	{
		uint32_t hi = rnd() % 4 ? (0x50000u | ((rnd() % 3 == 0 ? rnd() : rnd() % 4 ? 0x30 : 0x10) & 0xFF)) : rnd() << 16 ^ rnd();
		if (rnd() % 6 == 0)
			hi = 0x50000u | (rnd() % 3);
		uint32_t lo = (rnd() % 4 ? 0x10000000u : (rnd() << 16 ^ rnd()) & 0xF0000000u) | (((rnd() % 0x40) & 0xFFFF) << 12) | (rnd() & 0xFFF);
		uint64_t id = (uint64_t)hi << 32 | lo;
		int64_t a = oracle_upid(id);
		int32_t b = sys_upid(id);
		if (a == INT64_MIN)
			check(b == -1, "upid that stopped it");
		else
			check(a == b, "upid");
	}
	check(sys_upid(0x0005003010020000ull) == -1 && sys_upid(0x0005003010030000ull) == -1, "applets past the tables");
	check(sys_upid(0x0005001010040000ull) == 2 && sys_upid(0x0005001010047000ull) == 0xF, "system applications");
}

int main()
{
	walks();
	title_ids();
	upids();
	printf("%u checks, %s\n", g_checks, g_fail ? "FAIL" : "PASS");
	return g_fail ? 1 : 0;
}
