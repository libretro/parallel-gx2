// A draw's indices in C (src/Cafe/HW/Latte/Core/latte_indices.c) against the
// C++ they replace (oracle_wrap.cpp): every primitive turned and not, every
// index type the old one took and none, counts about the vector widths and
// 0xFFFF, the restart index the largest and not, each vector path, to the
// same bytes, count, size and largest index; and what the old one did not
// take - little-endian indices turned (it left the buffer unwritten), a
// 32-bit little-endian list's index size (it left it unset), sizes past 32
// bits (they wrapped round) - against what they should be. And the vector
// paths against the plain one for speed.
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <string>
#include <vector>
#include <chrono>

#include "oracle.h"
extern "C" {
#include "Cafe/HW/Latte/Core/latte_indices.h"
}

static unsigned g_checks, g_fail;
static uint64_t g_rng = 0x5BE0CD19137E2179ull;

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

// an output buffer 64-byte aligned, as the renderer's (the old one's
// vector stores wanted 32), filled with 0xA5 past its end too
struct Out
{
	std::vector<uint8_t> raw;
	uint8_t* p;
	size_t n;
	explicit Out(size_t size) : raw(size + 128, 0xA5), n(size + 64)
	{
		uintptr_t a = (uintptr_t)raw.data();
		p = (uint8_t*)((a + 63) & ~(uintptr_t)63);
	}
	bool operator==(const Out& o) const { return memcmp(p, o.p, n) == 0; }
};

static const uint32_t prims[] = { 4, LIDX_TRIANGLE_FAN, LIDX_LINE_LOOP, LIDX_QUADS, LIDX_QUAD_STRIP };
static const uint32_t be_types[] = { LIDX_U16_BE, LIDX_U32_BE, LIDX_AUTO };

static uint32_t pick_count()
{
	static const uint32_t edges[] = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 15, 16, 17, 31, 32, 33, 0xFFFE, 0xFFFF, 0x10000, 0x10001 };
	if (rnd() % 3 == 0)
		return edges[rnd() % 20];
	return rnd() % 300;
}

static void fill(std::vector<uint8_t>& in, uint32_t type, uint32_t count, uint32_t restart)
{
	uint32_t w = (type == LIDX_U16_BE || type == LIDX_U16_LE) ? 2 : 4;
	in.assign((size_t)count * w + 64, 0);
	uint32_t range = rnd() % 3 == 0 ? 0xFFFFFFFFu : (rnd() % 4 == 0 ? 0xFFFF : 1 + rnd() % 2000);
	for (uint32_t i = 0; i < count; i++)
	{
		uint32_t v = rnd() << 16 ^ rnd();
		v = range == 0xFFFFFFFFu ? v : v % (range + 1);
		if (rnd() % 10 == 0)
			v = restart;
		if (w == 2)
			v &= 0xFFFF;
		uint8_t* p = &in[(size_t)i * w];
		bool be = type == LIDX_U16_BE || type == LIDX_U32_BE;
		for (uint32_t k = 0; k < w; k++)
			p[k] = (uint8_t)(be ? v >> (8 * (w - 1 - k)) : v >> (8 * k));
	}
}

static void against_old()
{
	for (unsigned t = 0; t < 40000; t++)
	{
		uint32_t prim = prims[rnd() % 5], type = be_types[rnd() % 3], count = pick_count();
		bool fan = rnd() % 2;
		int simd = rnd() % 3;
		uint32_t restart = rnd() % 3 == 0 ? 0xFFFFFFFFu : (rnd() % 2 ? 0xFFFF : rnd() % 2001);
		// the old one's non-turned lists of none were drawn without
		if (type == LIDX_AUTO && (prim == 4 || (prim == LIDX_TRIANGLE_FAN && !fan)))
			type = LIDX_U16_BE;
		// with no turn, little-endian ones too
		if (prim == 4 && rnd() % 3 == 0)
			type = rnd() % 2 ? LIDX_U16_LE : LIDX_U32_LE;
		std::vector<uint8_t> in;
		fill(in, type, count, restart);
		uint32_t osz = oracle_size(prim, type, count, fan);
		uint64_t csz = lidx_output_size(prim, type, count, fan);
		check(osz == csz, "size", std::to_string(prim) + " " + std::to_string(type) + " " + std::to_string(count));
		if (!osz)
			continue;
		Out a(osz), b(osz);
		uint32_t omx, ooc, oos, obytes;
		oracle_decode(in.data(), type, count, prim, fan, restart, simd, a.p, &omx, &ooc, &oos, &obytes);
		lidx_result_t r;
		lidx_decode(in.data(), type, count, prim, fan, restart, simd, b.p, &r);
		// the old one's 32-bit little-endian list size was left unset, and
		// its little-endian largest kept the restart index: the largest of
		// the others, as for big-endian
		if (type == LIDX_U32_LE)
			oos = 4;
		if ((type == LIDX_U16_LE || type == LIDX_U32_LE) && omx == (type == LIDX_U16_LE ? (restart & 0xFFFF) : restart) && omx == restart && count)
		{
			uint32_t w = type == LIDX_U16_LE ? 2 : 4;
			uint32_t rr = w == 2 ? (restart & 0xFFFF) : restart;
			auto rd = [&](uint32_t i) { return w == 2 ? (uint32_t)(in[2 * i] | in[2 * i + 1] << 8) : (uint32_t)(in[4 * i] | in[4 * i + 1] << 8 | in[4 * i + 2] << 16 | (uint32_t)in[4 * i + 3] << 24); };
			uint32_t m = rd(0);
			for (uint32_t i = 0; i < count; i++)
				if (rd(i) != rr && rd(i) > m)
					m = rd(i);
			omx = m;
		}
		check(a == b && omx == r.index_max && ooc == r.out_count && oos == r.out_size, "decode",
			std::to_string(prim) + " " + std::to_string(type) + " " + std::to_string(count) + " simd " + std::to_string(simd) + " max " + std::to_string(omx) + "/" + std::to_string(r.index_max) + " count " + std::to_string(ooc) + "/" + std::to_string(r.out_count));
	}
}

// what a turn gives, the plain way
static std::vector<uint32_t> expect(const std::vector<uint32_t>& v, uint32_t prim)
{
	std::vector<uint32_t> o;
	uint32_t n = (uint32_t)v.size();
	if (prim == LIDX_QUADS)
		for (uint32_t q = 0; q + 4 <= n; q += 4)
		{
			uint32_t s[6] = { v[q], v[q + 1], v[q + 2], v[q], v[q + 2], v[q + 3] };
			o.insert(o.end(), s, s + 6);
		}
	else if (prim == LIDX_QUAD_STRIP && n > 3)
		for (uint32_t q = 0; q < (n - 2) / 2; q++)
		{
			uint32_t i = q * 2;
			uint32_t s[6] = { v[i], v[i + 1], v[i + 2], v[i + 2], v[i + 1], v[i + 3] };
			o.insert(o.end(), s, s + 6);
		}
	else if (prim == LIDX_LINE_LOOP && n)
	{
		o = v;
		o.push_back(v[0]);
	}
	else if (prim == LIDX_TRIANGLE_FAN)
		for (uint32_t i = 0; i < n; i++)
			o.push_back(v[i % 2 == 0 ? i / 2 : n - 1 - i / 2]);
	return o;
}

static void little_endian_turned()
{
	static const uint32_t turned[] = { LIDX_TRIANGLE_FAN, LIDX_LINE_LOOP, LIDX_QUADS, LIDX_QUAD_STRIP };
	for (unsigned t = 0; t < 4000; t++)
	{
		uint32_t prim = turned[rnd() % 4], type = rnd() % 2 ? LIDX_U16_LE : LIDX_U32_LE, count = pick_count() % 200;
		uint32_t w = type == LIDX_U16_LE ? 2 : 4;
		std::vector<uint8_t> in;
		fill(in, type, count, 7);
		std::vector<uint32_t> v(count);
		for (uint32_t i = 0; i < count; i++)
			v[i] = w == 2 ? (uint32_t)(in[2 * i] | in[2 * i + 1] << 8) : (uint32_t)(in[4 * i] | in[4 * i + 1] << 8 | in[4 * i + 2] << 16 | (uint32_t)in[4 * i + 3] << 24);
		// a loop of none: the old one's one index, kept (against_old)
		if (prim == LIDX_LINE_LOOP && count == 0)
			continue;
		std::vector<uint32_t> e = expect(v, prim);
		uint64_t sz = lidx_output_size(prim, type, count, 1);
		check(sz == e.size() * w, "little-endian size", std::to_string(prim) + " " + std::to_string(count));
		if (!sz)
			continue;
		std::vector<uint8_t> out(sz + 8);
		lidx_result_t r;
		lidx_decode(in.data(), type, count, prim, 1, 7, 0, out.data(), &r);
		bool same = r.out_count == e.size() && r.out_size == w;
		for (size_t i = 0; same && i < e.size(); i++)
		{
			uint32_t g = w == 2 ? ((uint16_t*)out.data())[i] : ((uint32_t*)out.data())[i];
			same = g == e[i];
		}
		check(same, "little-endian turned", std::to_string(prim) + " " + std::to_string(count));
	}
}

static void past_32_bits()
{
	check(lidx_output_size(LIDX_QUADS, LIDX_U32_BE, 0xFFFFFFFFu, 0) == (uint64_t)(0xFFFFFFFFu / 4) * 6 * 4, "quads past 32 bits");
	check(lidx_output_size(LIDX_QUADS, LIDX_U32_BE, 0xFFFFFFFFu, 0) > 0xFFFFFFFFull, "quads past 32 bits is past");
	check(lidx_output_size(LIDX_LINE_LOOP, LIDX_U32_BE, 0xFFFFFFFFu, 0) == ((uint64_t)1 << 32) * 4, "line loop of all");
	check(lidx_output_size(4, LIDX_U32_BE, 0x40000000u, 0) == ((uint64_t)1 << 32), "a list of 2^30");
	check(lidx_output_size(4, LIDX_AUTO, 100, 0) == 0 && lidx_output_size(4, 2, 100, 0) == 0, "none and a type not known");
}

static void speed()
{
	enum { N = 1 << 16 };
	std::vector<uint8_t> in;
	fill(in, LIDX_U16_BE, N, 0xFFFFFFFFu);
	Out a(N * 4), b(N * 4);
	for (int simd = 0; simd < 3; simd++)
	{
		uint32_t omx, ooc, oos, obytes;
		lidx_result_t r;
		long long best_o = 1LL << 62, best_c = 1LL << 62;
		for (int rep = 0; rep < 9; rep++)
		{
			auto t0 = std::chrono::steady_clock::now();
			for (int k = 0; k < 40; k++)
				oracle_decode(in.data(), LIDX_U16_BE, N, 4, false, 0xFFFFFFFFu, simd, a.p, &omx, &ooc, &oos, &obytes);
			auto t1 = std::chrono::steady_clock::now();
			for (int k = 0; k < 40; k++)
				lidx_decode(in.data(), LIDX_U16_BE, N, 4, 0, 0xFFFFFFFFu, simd, b.p, &r);
			auto t2 = std::chrono::steady_clock::now();
			long long o = std::chrono::duration_cast<std::chrono::microseconds>(t1 - t0).count();
			long long c = std::chrono::duration_cast<std::chrono::microseconds>(t2 - t1).count();
			if (o < best_o) best_o = o;
			if (c < best_c) best_c = c;
		}
		printf("u16 list, path %d: old %lld us, C %lld us\n", simd, best_o, best_c);
	}
}

int main(int argc, char** argv)
{
	against_old();
	little_endian_turned();
	past_32_bits();
	if (argc > 1 && strcmp(argv[1], "--speed") == 0)
		speed();
	printf("%u checks, %s\n", g_checks, g_fail ? "FAIL" : "PASS");
	return g_fail ? 1 : 0;
}
