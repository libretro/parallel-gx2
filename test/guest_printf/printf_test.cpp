// The guest printf in C (src/Cafe/OS/libs/coreinit/guest_printf.c) against
// the C++ it replaces (oracle_wrap.cpp): random formats and va_lists in a
// guest space of 4 GiB (its first MiB and its last 64 KiB in use, a page
// past it that faults), the va_list moved alike, the same text and count;
// and what the old one could not do - fields past its buffer, a format,
// string or va_list running to the end of the space - against what they
// should give. The console's lines against the old ones.
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <string>
#include <vector>
#ifdef _WIN32
#include <windows.h>
#else
#include <sys/mman.h>
#endif

#include "oracle.h"
extern "C" {
#include "Cafe/OS/libs/coreinit/guest_printf.h"
}

static const uint64_t SPACE = (uint64_t)1 << 32;
static const uint32_t LOW = 1 << 20;
static const uint32_t TOP = 0xFFFF0000u;
static uint8_t* g_base;
static unsigned g_checks, g_fail;
static uint64_t g_rng = 0x9E3779B97F4A7C15ull;

static uint32_t rnd()
{
	g_rng ^= g_rng << 13;
	g_rng ^= g_rng >> 7;
	g_rng ^= g_rng << 17;
	return (uint32_t)(g_rng >> 11);
}

static void check(bool ok, const char* what, const std::string& detail = std::string())
{
	g_checks++;
	if (!ok)
	{
		if (g_fail < 20)
			printf("FAIL %s %s\n", what, detail.c_str());
		g_fail++;
	}
}

static bool map_space()
{
#ifdef _WIN32
	g_base = (uint8_t*)VirtualAlloc(nullptr, SPACE + 0x10000, MEM_RESERVE, PAGE_NOACCESS);
	if (!g_base)
		return false;
	return VirtualAlloc(g_base, LOW, MEM_COMMIT, PAGE_READWRITE) && VirtualAlloc(g_base + TOP, 0x10000, MEM_COMMIT, PAGE_READWRITE);
#else
	void* p = mmap(nullptr, SPACE + 0x10000, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
	if (p == MAP_FAILED)
		return false;
	g_base = (uint8_t*)p;
	return mprotect(g_base, LOW, PROT_READ | PROT_WRITE) == 0 && mprotect(g_base + TOP, 0x10000, PROT_READ | PROT_WRITE) == 0;
#endif
}

static void put32(uint32_t a, uint32_t v)
{
	g_base[a] = (uint8_t)(v >> 24);
	g_base[a + 1] = (uint8_t)(v >> 16);
	g_base[a + 2] = (uint8_t)(v >> 8);
	g_base[a + 3] = (uint8_t)v;
}

static void put64(uint32_t a, uint64_t v)
{
	put32(a, (uint32_t)(v >> 32));
	put32(a + 4, (uint32_t)v);
}

// guest regions
static const uint32_t STR_AREA = 0x10000;   // 0x10000..0x80000 strings
static const uint32_t FMT_AREA = 0x90000;
static const uint32_t VA_AREA = 0xA0000;    // the va_list
static const uint32_t REGS = 0xA0100;       // its save area
static const uint32_t OVER = 0xA1000;       // its overflow area, 0x1000

// a 32-bit argument: a small number either way (the space's two ends) or
// a string in either end
static uint32_t slot()
{
	switch (rnd() % 6)
	{
	case 0: return (uint32_t)((int32_t)(rnd() % 101) - 50);
	case 1: return rnd() % 4000;
	case 2: return STR_AREA + rnd() % 0x70000;
	case 3: return TOP + rnd() % 0xFF00;
	case 4: return 0;
	default: return rnd();
	}
}

static uint32_t slot_safe()
{
	uint32_t v;
	for (;;)
	{
		v = slot();
		if (v < LOW || v >= TOP)
			return v;
	}
}

static uint64_t dbl()
{
	static const double picks[] = { 0.0, -0.0, 1.5, -2.25, 3.14159265358979, 1e10, -1e-7, 123456.789, 1e300, -1e300, 0.1, 99.995, 1e-300 };
	double d;
	if (rnd() % 3)
		d = picks[rnd() % (sizeof(picks) / sizeof(picks[0]))];
	else
		d = ((double)(int32_t)rnd()) / (double)(1 + rnd() % 1000);
	uint64_t b;
	memcpy(&b, &d, 8);
	return b;
}

static void fill_va(bool ints_only)
{
	g_base[VA_AREA] = (uint8_t)(rnd() % 10 == 0 ? 255 : rnd() % 11);
	g_base[VA_AREA + 1] = (uint8_t)(rnd() % 11);
	g_base[VA_AREA + 2] = 0;
	g_base[VA_AREA + 3] = 0;
	put32(VA_AREA + 4, OVER + 4 * (rnd() % 2));
	put32(VA_AREA + 8, REGS);
	for (int i = 0; i < 8; i++)
		put32(REGS + 4 * i, slot_safe());
	for (int i = 0; i < 8; i++)
		put64(REGS + 0x20 + 8 * i, ints_only ? (uint64_t)slot_safe() : dbl());
	// an integer read from it may be taken for a string's address: the
	// overflow area's words are all ones that can be
	for (uint32_t a = OVER; a < OVER + 0x1000; a += 4)
		put32(a, slot_safe());
}

static void fill_strings()
{
	static const char chars[] = "abcXYZ019 -+%#.:";
	for (uint32_t a = STR_AREA; a < 0x80000; a++)
		g_base[a] = (rnd() % 12) ? (uint8_t)chars[rnd() % (sizeof(chars) - 1)] : 0;
	g_base[0x7FFFF] = 0;
	for (uint32_t a = TOP; a < 0xFFFFFFFFu; a++)
		g_base[a] = (rnd() % 12) ? (uint8_t)chars[rnd() % (sizeof(chars) - 1)] : 0;
	g_base[0xFFFFFFFFu] = 0;
	memset(g_base, 0, 0x10000);
	for (uint32_t a = 0; a < 0x10000; a += 7)
		g_base[a] = 'q';
	g_base[0xFFFF] = 0;
}

// a random format, its specifiers as the old one reads them; floats only
// with widths and precisions of digits (the old one handed a '*' to the
// host's sprintf with no argument for it)
static std::string make_format(bool floats)
{
	static const char* convs[] = { "d", "i", "ld", "li", "u", "lu", "lld", "lli", "llu", "llx", "llX", "x", "X", "p", "s", "c" };
	static const char* fconvs[] = { "f", "g", "G", "lf" };
	static const char* bad[] = { "q", "hd", "lx", "ll", "l", "" };
	std::string f;
	unsigned n = 1 + rnd() % 6;
	for (unsigned k = 0; k < n; k++)
	{
		if (rnd() % 3 == 0)
		{
			unsigned len = rnd() % 8;
			for (unsigned j = 0; j < len; j++)
				f.push_back("ab Z9_\n"[rnd() % 7]);
		}
		if (rnd() % 12 == 0)
		{
			f += "%%";
			continue;
		}
		f.push_back('%');
		bool isfloat = floats && rnd() % 3 == 0;
		if (rnd() % 3 == 0) f.push_back('-');
		if (rnd() % 5 == 0) f.push_back('+');
		if (rnd() % 5 == 0) f.push_back(' ');
		if (rnd() % 3 == 0) f.push_back('#');
		if (rnd() % 3 == 0) f.push_back('0');
		unsigned wk = rnd() % 4;
		if (wk == 1 && !isfloat)
			f.push_back('*');
		else if (wk >= 2)
			f += std::to_string(rnd() % 41);
		unsigned pk = rnd() % 4;
		if (pk == 1)
			f.push_back('.');
		else if (pk == 2 && !isfloat)
			f += ".*";
		else if (pk == 3)
			f += "." + std::to_string(rnd() % 41);
		if (isfloat)
			f += fconvs[rnd() % 4];
		else if (rnd() % 25 == 0)
			f += bad[rnd() % 6];
		else
			f += convs[rnd() % 16];
	}
	return f;
}

static void put_fmt(uint32_t a, const std::string& f)
{
	memcpy(g_base + a, f.c_str(), f.size() + 1);
}

static std::string show(const char* s, int32_t n)
{
	std::string r;
	for (int32_t i = 0; i < n; i++)
		r += (s[i] >= 32 && s[i] < 127) ? s[i] : '?';
	return r;
}

static void random_formats()
{
	enum { GUARD = 64 };
	static char a[2048 + GUARD], b[2048 + GUARD];
#ifdef _WIN32
	// the C's sprintf (msvcrt) and the C++'s (MinGW's) write floats apart
	const bool floats = false;
#else
	const bool floats = true;
#endif
	uint8_t va_a[GVA_SIZE];
	for (unsigned t = 0; t < 40000; t++)
	{
		std::string f = make_format(floats);
		fill_va(!floats);
		put_fmt(FMT_AREA, f);
		int32_t max = (int32_t)(rnd() % 4 == 0 ? rnd() % 8 : rnd() % 2048);
		if (rnd() % 50 == 0)
			max = -(int32_t)(rnd() % 3);
		memset(a, 0x5A, sizeof(a));
		memset(b, 0x5A, sizeof(b));
		uint8_t saved[GVA_SIZE];
		memcpy(saved, g_base + VA_AREA, GVA_SIZE);
		int32_t ra = oracle_format(FMT_AREA, a, max, VA_AREA);
		memcpy(va_a, g_base + VA_AREA, GVA_SIZE);
		memcpy(g_base + VA_AREA, saved, GVA_SIZE);
		int32_t rb = gprintf_format(g_base, FMT_AREA, b, max, VA_AREA);
		bool same = ra == rb && memcmp(a, b, sizeof(a)) == 0 && memcmp(va_a, g_base + VA_AREA, GVA_SIZE) == 0;
		check(same, "format", "\"" + show(f.c_str(), (int32_t)f.size()) + "\" max " + std::to_string(max) + " old " + std::to_string(ra) + " [" + show(a, ra > 0 ? ra : 0) + "] new " + std::to_string(rb) + " [" + show(b, rb > 0 ? rb : 0) + "]");
	}
}

static void va_args()
{
	for (unsigned t = 0; t < 20000; t++)
	{
		fill_va(false);
		int type = 1 + (int)(rnd() % 3);
		uint8_t saved[GVA_SIZE], va_a[GVA_SIZE];
		memcpy(saved, g_base + VA_AREA, GVA_SIZE);
		uint32_t ra = oracle_va_arg(VA_AREA, type);
		memcpy(va_a, g_base + VA_AREA, GVA_SIZE);
		memcpy(g_base + VA_AREA, saved, GVA_SIZE);
		uint32_t rb = gva_arg(g_base, VA_AREA, type);
		check(ra == rb && memcmp(va_a, g_base + VA_AREA, GVA_SIZE) == 0, "va_arg", std::to_string(type));
	}
	// a va_list running past the space is not read
	check(gva_arg(g_base, 0xFFFFFFF8u, GVA_INT32) == 0, "va_list at the end");
}

// a format of one specifier and the arguments in the save area
static int32_t fmt1(const char* f, char* out, int32_t max, const uint32_t* gprs, unsigned ngpr, const double* fprs, unsigned nfpr)
{
	put_fmt(FMT_AREA, f);
	g_base[VA_AREA] = 0;
	g_base[VA_AREA + 1] = 0;
	put32(VA_AREA + 4, OVER);
	put32(VA_AREA + 8, REGS);
	for (unsigned i = 0; i < ngpr; i++)
		put32(REGS + 4 * i, gprs[i]);
	for (unsigned i = 0; i < nfpr; i++)
	{
		uint64_t bits;
		memcpy(&bits, &fprs[i], 8);
		put64(REGS + 0x20 + 8 * i, bits);
	}
	return gprintf_format(g_base, FMT_AREA, out, max, VA_AREA);
}

static void past_the_old()
{
	static char out[8192];
	static char want[8192];
	int32_t n;
	// a float wider than the old one's buffer (4 KiB: it wrote past it)
	{
		double d = 1.5;
		n = fmt1("%5000f", out, sizeof(out), nullptr, 0, &d, 1);
		sprintf(want, "%5000f", 1.5);
		check(n == 5000 && strcmp(out, want) == 0, "float wider than 4 KiB");
		n = fmt1("%-6000.2f|", out, sizeof(out), nullptr, 0, &d, 1);
		check(n == 6001 && out[0] == '1' && out[3] == '0' && out[4] == ' ' && out[5999] == ' ' && out[6000] == '|', "float wider than 4 KiB, left");
		n = fmt1("%05000.1f", out, 100, nullptr, 0, &d, 1);
		check(n == 99 && out[0] == '0' && out[98] == '0', "float wider than the output");
		d = -1.5;
		n = fmt1("%08.1f", out, sizeof(out), nullptr, 0, &d, 1);
		check(strcmp(out, "-00001.5") == 0, "float zeroes after its sign", out);
		// precision past the old one's buffer: at most GPRINTF_FLOAT_PREC_MAX
		d = 1e300;
		n = fmt1("%.9000f", out, sizeof(out), nullptr, 0, &d, 1);
		check(n == 301 + 1 + GPRINTF_FLOAT_PREC_MAX, "float precision kept");
	}
	// a float's width and precision from the arguments (the old one passed
	// the '*' to sprintf with nothing for it)
	{
		double d = 1.5;
		uint32_t g[2] = { 3, 0 };
		n = fmt1("%.*f", out, sizeof(out), g, 1, &d, 1);
		check(strcmp(out, "1.500") == 0, "%.*f", out);
		g[0] = 10;
		n = fmt1("%*f|", out, sizeof(out), g, 1, &d, 1);
		check(strcmp(out, "  1.500000|") == 0, "%*f", out);
		g[0] = (uint32_t)-10;
		n = fmt1("%*f|", out, sizeof(out), g, 1, &d, 1);
		check(strcmp(out, "1.500000  |") == 0, "%*f negative", out);
		g[0] = 9; g[1] = 2;
		n = fmt1("%-*.*f|", out, sizeof(out), g, 2, &d, 1);
		check(strcmp(out, "1.50     |") == 0, "%-*.*f", out);
		(void)n;
	}
	// a width of more digits than an int holds: as GPRINTF_FIELD_MAX
	{
		uint32_t g[1] = { 7 };
		n = fmt1("%99999999999999d", out, 50, g, 1, nullptr, 0);
		check(n == 49 && out[0] == ' ' && out[48] == ' ', "width of many digits");
		// 2^32 + 10: not 10 once it wraps
		n = fmt1("%4294967306d", out, 50, g, 1, nullptr, 0);
		check(n == 49, "width past 2^32");
		n = fmt1("%-99999999999999d|", out, 50, g, 1, nullptr, 0);
		check(n == 49 && out[0] == '7' && out[48] == ' ', "width of many digits, left");
		uint32_t g2[2] = { 0x80000000u, 5 };
		n = fmt1("%-*d|", out, 50, g2, 2, nullptr, 0);
		check(n == 49 && out[0] == '5' && out[48] == ' ', "a width of INT_MIN");
		n = fmt1("%*d|", out, 50, g2, 2, nullptr, 0);
		check(n == 49 && out[0] == '5' && out[48] == ' ', "a width of INT_MIN, right");
		n = fmt1("%.99999999999999d", out, 50, g, 1, nullptr, 0);
		check(n == 49 && out[0] == '0' && out[48] == '0', "precision of many digits");
	}
	// a string running to the end of the space stops there
	{
		uint8_t keep = g_base[0xFFFFFFFFu];
		memset(g_base + 0xFFFFFFF0u, 'e', 16);
		uint32_t g[1] = { 0xFFFFFFF0u };
		n = fmt1("[%s]", out, sizeof(out), g, 1, nullptr, 0);
		check(n == 18 && strcmp(out, "[eeeeeeeeeeeeeeee]") == 0, "string to the end", out);
		n = fmt1("[%.40s]", out, sizeof(out), g, 1, nullptr, 0);
		check(n == 18, "string to the end, precision");
		// a format running to the end
		n = gprintf_format(g_base, 0xFFFFFFF8u, out, sizeof(out), VA_AREA);
		check(n == 8 && strcmp(out, "eeeeeeee") == 0, "format to the end", out);
		memcpy(g_base + 0xFFFFFFFCu, "%llx", 4);
		n = gprintf_format(g_base, 0xFFFFFFFCu, out, sizeof(out), VA_AREA);
		check(n >= 1, "format of a specifier at the end");
		memcpy(g_base + 0xFFFFFFFEu, "%l", 2);
		n = gprintf_format(g_base, 0xFFFFFFFEu, out, sizeof(out), VA_AREA);
		check(n == 0, "format cut at the end");
		g_base[0xFFFFFFFFu] = keep;
		g_base[0xFFFFFFFEu] = 0;
	}
	// arguments read past the end are 0
	{
		g_base[VA_AREA] = 8;
		g_base[VA_AREA + 1] = 0;
		put32(VA_AREA + 4, 0xFFFFFFFEu);
		put32(VA_AREA + 8, 0xFFFFFFDAu);
		put_fmt(FMT_AREA, "%x %lf");
		n = gprintf_format(g_base, FMT_AREA, out, sizeof(out), VA_AREA);
		check(strcmp(out, "0 0.000000") == 0, "arguments past the end", out);
		g_base[VA_AREA] = 0;
		put32(VA_AREA + 8, 0xFFFFFFFAu);
		put_fmt(FMT_AREA, "%llx");
		n = gprintf_format(g_base, FMT_AREA, out, sizeof(out), VA_AREA);
		check(strcmp(out, "0") == 0, "a 64-bit argument past the end", out);
	}
	// no format
	n = gprintf_format(g_base, 0, out, sizeof(out), VA_AREA);
	check(n == 0 && out[0] == '\0', "no format");
	// none of max
	out[0] = 'z';
	n = gprintf_format(g_base, FMT_AREA, out, 0, VA_AREA);
	check(n == 0 && out[0] == 'z', "nothing written with max 0");
}

static std::string s_new;

static void flush_new(void* ctx, const char* line, uint32_t len)
{
	s_new.append((const char*)ctx);
	s_new.push_back('|');
	s_new.append(line, len);
	s_new.push_back('\n');
}

static void console()
{
	static gconsole_line_t line;
	char msg[1200];
	for (unsigned t = 0; t < 3000; t++)
	{
		int32_t len = (int32_t)(rnd() % sizeof(msg));
		unsigned nl = 1 + rnd() % 400;
		for (int32_t i = 0; i < len; i++)
		{
			unsigned r = rnd() % nl;
			msg[i] = r == 0 ? '\n' : (r == 1 ? '\r' : (char)('a' + rnd() % 26));
		}
		oracle_console(msg, len);
		gconsole_write(&line, msg, (uint32_t)len, flush_new, (void*)"OSConsole");
		std::string old = oracle_take_flushed();
		check(old == s_new, "console lines");
		s_new.clear();
	}
}

int main()
{
	if (!map_space())
	{
		printf("FAIL no 4 GiB space\n");
		return 1;
	}
	oracle_set_base(g_base);
	fill_strings();
	va_args();
	random_formats();
	past_the_old();
	console();
	printf("%u checks, %s\n", g_checks, g_fail ? "FAIL" : "PASS");
	return g_fail ? 1 : 0;
}
