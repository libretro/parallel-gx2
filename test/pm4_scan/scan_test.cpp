// The command buffer read ahead in C (src/Cafe/HW/Latte/Core/pm4_scan.c)
// against Cemu's C++ as it was (oracle_scan.inc): random command buffers,
// buffers they call, register loads, waits on memory and semaphores, in
// guest memory some of which cannot be read, each read by both from the
// same register file; the registers, the draws and the registers at each,
// the guest memory each asked for, the end, the counts and the semaphore
// waits must agree. Then the packet count, the wait test and the shader
// input digests and copies. --speed times both.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <vector>
#include <chrono>
#include "Cafe/HW/Latte/Core/LattePM4.h"
#include "Cafe/HW/Latte/Core/pm4_scan.h"
#include "oracle.h"

static int s_failed;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); if (++s_failed > 20) exit(1); } } while (0)

static uint64_t s_rng = 0x9E3779B97F4A7C15ull;
static uint32_t Rnd()
{
	s_rng ^= s_rng << 13;
	s_rng ^= s_rng >> 7;
	s_rng ^= s_rng << 17;
	return (uint32_t)(s_rng >> 16);
}

static uint32_t Be(uint32_t v)
{
	return (v >> 24) | ((v >> 8) & 0xFF00) | ((v << 8) & 0xFF0000) | (v << 24);
}

// guest memory, words at physical addresses from 0, big-endian
static const uint32_t kGuestWords = 1u << 16;
static std::vector<uint32_t> s_guest(kGuestWords);
static uint32_t s_used;
static uint32_t s_holeLo, s_holeHi; // a range that cannot be read
// semaphores not word-aligned: only these map unaligned (the old code read
// an unaligned register load through an unaligned word)
static std::vector<uint32_t> s_unaligned;

struct Ctx
{
	std::vector<uint64_t> log; // what was asked for, and the draws
	uint32_t stopAfter;
	uint32_t seen;
};

static const uint32_t* Map(void* ctx, uint32_t phys, uint32_t count)
{
	Ctx* c = (Ctx*)ctx;
	c->log.push_back(((uint64_t)phys << 32) | count);
	if (phys & 3)
	{
		bool sem = false;
		for (size_t i = 0; i < s_unaligned.size() && !sem; i++)
			sem = s_unaligned[i] == phys;
		if (!sem || count != 2)
			return NULL;
	}
	if (phys < s_holeHi && phys + (uint64_t)count * 4 > s_holeLo)
		return NULL;
	if ((uint64_t)phys + (uint64_t)count * 4 + 8 > (uint64_t)kGuestWords * 4)
		return NULL;
	return (const uint32_t*)((const uint8_t*)s_guest.data() + phys);
}

static bool Draw(void* ctx, uint32_t* regs)
{
	Ctx* c = (Ctx*)ctx;
	c->log.push_back(0xD000000000000000ull ^ pm4_pixel_inputs(regs));
	c->log.push_back(pm4_vertex_inputs(regs) ^ pm4_geometry_inputs(regs));
	c->log.push_back(((uint64_t)regs[0xA0E5] << 32) | regs[0xF3FD]);
	return ++c->seen < c->stopAfter;
}

static uint32_t Place(const std::vector<uint32_t>& w)
{
	if (s_used + w.size() + 4 > kGuestWords)
		s_used = 0x100;
	const uint32_t at = s_used;
	for (size_t i = 0; i < w.size(); i++)
		s_guest[at + i] = Be(w[i]);
	s_used += (uint32_t)w.size() + (Rnd() % 3);
	return at * 4;
}

static uint32_t Header3(uint32_t it, uint32_t n)
{
	return 0xC0000000u | (((n - 1) & 0x3FFF) << 16) | (it << 8);
}

static uint32_t GuestAddr()
{
	switch (Rnd() % 8)
	{
	case 0: return Rnd(); // anywhere
	case 1: return (Rnd() % kGuestWords) * 4 + (Rnd() % 4);
	default: return (Rnd() % (kGuestWords - 64)) * 4;
	}
}

static void Buffer(std::vector<uint32_t>& w, int depth)
{
	static const uint32_t kIts[] = {IT_SET_CONTEXT_REG, IT_SET_ALL_CONTEXTS, IT_SET_RESOURCE, IT_SET_ALU_CONST,
		IT_SET_CTL_CONST, IT_SET_SAMPLER, IT_SET_CONFIG_REG, IT_LOAD_CONFIG_REG, IT_LOAD_CONTEXT_REG, IT_LOAD_ALU_CONST,
		IT_LOAD_LOOP_CONST, IT_LOAD_RESOURCE, IT_LOAD_SAMPLER, IT_INDIRECT_BUFFER_PRIV, IT_DRAW_INDEX_2,
		IT_DRAW_INDEX_AUTO, IT_DRAW_INDEX_IMMD, IT_WAIT_REG_MEM, IT_MEM_SEMAPHORE, IT_HLE_WAIT_FOR_FLIP,
		IT_HLE_SYNC_ASYNC_OPERATIONS};
	const uint32_t packets = Rnd() % 24;
	for (uint32_t p = 0; p < packets; p++)
	{
		const uint32_t r = Rnd() % 100;
		if (r < 3)
		{
			w.push_back(0x80000000u | (Rnd() & 0x3FFFFFFF)); // filler
			continue;
		}
		if (r < 6)
		{
			const uint32_t n = 1 + Rnd() % 3;
			const uint32_t reg = Rnd() % 4 ? 0x304A + (Rnd() & 1) : Rnd() & 0xFFFF;
			w.push_back(((n - 1) << 16) | reg);
			for (uint32_t i = 0; i < n; i++)
				w.push_back(Rnd());
			continue;
		}
		if (r < 7)
		{
			w.push_back(Rnd() % 2 ? (0x40000000u | Rnd() % 0x3FFFFFFF) : Rnd());
			continue;
		}
		const uint32_t it = r < 9 ? (Rnd() & 0xFF) : kIts[Rnd() % (sizeof(kIts) / sizeof(kIts[0]))];
		std::vector<uint32_t> d;
		switch (it)
		{
		case IT_SET_CONTEXT_REG:
		case IT_SET_ALL_CONTEXTS:
		case IT_SET_RESOURCE:
		case IT_SET_ALU_CONST:
		case IT_SET_CTL_CONST:
		case IT_SET_SAMPLER:
		case IT_SET_CONFIG_REG:
		{
			const uint32_t k = Rnd() % 6;
			d.push_back(k == 0 ? Rnd() : k == 1 ? 0x238 - Rnd() % 8 : k == 2 ? 0x5FF0 + Rnd() % 32 : Rnd() % 0x400);
			const uint32_t n = Rnd() % 10 == 0 ? 0 : Rnd() % 12;
			for (uint32_t i = 0; i < n; i++)
				d.push_back(Rnd());
			break;
		}
		case IT_LOAD_CONFIG_REG:
		case IT_LOAD_CONTEXT_REG:
		case IT_LOAD_ALU_CONST:
		case IT_LOAD_LOOP_CONST:
		case IT_LOAD_RESOURCE:
		case IT_LOAD_SAMPLER:
		{
			d.push_back(GuestAddr());
			d.push_back(Rnd());
			const uint32_t e = Rnd() % 4;
			for (uint32_t i = 0; i < e; i++)
			{
				d.push_back(Rnd() % 8 ? Rnd() % 0x400 : Rnd());
				d.push_back(Rnd() % 8 ? Rnd() % 16 : Rnd());
			}
			if (Rnd() % 6 == 0)
				d.push_back(Rnd()); // odd
			break;
		}
		case IT_INDIRECT_BUFFER_PRIV:
		{
			std::vector<uint32_t> sub;
			if (depth < 9)
				Buffer(sub, depth + 1);
			const uint32_t addr = Place(sub);
			d.push_back(Rnd() % 10 ? addr : GuestAddr());
			d.push_back(Rnd());
			d.push_back(Rnd() % 10 ? (uint32_t)sub.size() : Rnd() % 10 == 0 ? Rnd() : (uint32_t)sub.size() + Rnd() % 4);
			if (Rnd() % 10 == 0)
				d.resize(Rnd() % 3);
			break;
		}
		case IT_WAIT_REG_MEM:
		{
			const uint32_t n = Rnd() % 8 ? 6 : Rnd() % 7;
			const uint32_t at = (Rnd() % (kGuestWords - 8)) * 4;
			s_guest[at / 4] = Be(Rnd() % 4);
			d.push_back((Rnd() & 7) | (Rnd() % 4 ? 0x10 : 0) | (Rnd() & ~0x1Fu));
			d.push_back(Rnd() % 8 ? at | (Rnd() & 3) : GuestAddr());
			d.push_back(Rnd());
			d.push_back(Rnd() % 4);
			d.push_back(Rnd() % 2 ? 0xFFFFFFFF : Rnd());
			d.push_back(Rnd());
			d.resize(n);
			break;
		}
		case IT_MEM_SEMAPHORE:
		{
			const uint32_t at = (Rnd() % (kGuestWords - 8)) * 4 + (Rnd() % 8 == 0 ? Rnd() % 4 : 0);
			uint8_t* b = (uint8_t*)s_guest.data() + at;
			if (at & 3)
				s_unaligned.push_back(at);
			const uint64_t count = Rnd() % 3 ? Rnd() % 6 : ((uint64_t)Rnd() << 32) | Rnd();
			for (int i = 0; i < 8; i++)
				b[i] = (uint8_t)(count >> (8 * i));
			d.push_back(Rnd() % 8 ? at : GuestAddr());
			const uint32_t sig = Rnd() % 3 ? (Rnd() % 2 ? 6 : 7) : Rnd() % 8;
			d.push_back((sig << 29) | (Rnd() & 0x1FFFFFFF));
			if (Rnd() % 10 == 0)
				d.resize(Rnd() % 2);
			break;
		}
		default:
		{
			const uint32_t n = 1 + Rnd() % 4;
			for (uint32_t i = 0; i < n; i++)
				d.push_back(Rnd());
			break;
		}
		}
		if (d.empty())
			d.push_back(Rnd()); // a packet has a word at least
		w.push_back(Header3(it, (uint32_t)d.size()));
		w.insert(w.end(), d.begin(), d.end());
		if (Rnd() % 40 == 0)
			w.push_back(Header3(Rnd() & 0xFF, 1 + Rnd() % 0x3FFF)); // runs past the end
	}
}

static std::vector<uint32_t> s_regsC(PM4_MAX_REGISTER), s_regsO(PM4_MAX_REGISTER);

static void Scans(uint32_t rounds)
{
	uint32_t ends[5] = {0, 0, 0, 0, 0};
	uint64_t draws = 0;
	for (uint32_t i = 0; i < PM4_MAX_REGISTER; i++)
		s_regsC[i] = s_regsO[i] = Rnd();
	for (uint32_t round = 0; round < rounds; round++)
	{
		for (uint32_t i = 0; i < 64; i++)
			s_guest[Rnd() % kGuestWords] = Rnd();
		s_holeLo = Rnd() % 2 ? (Rnd() % kGuestWords) * 4 : 0;
		s_holeHi = s_holeLo ? s_holeLo + (Rnd() % 4096) * 4 : 0;
		std::vector<uint32_t> top;
		s_unaligned.clear();
		Buffer(top, 0);
		const uint32_t topAddr = Place(top);
		const uint32_t count = Rnd() % 8 ? (uint32_t)top.size() : (uint32_t)(Rnd() % (top.size() + 1));
		const uint32_t* words = s_guest.data() + topAddr / 4;
		const uint32_t depth = Rnd() % 4 ? 4 : Rnd() % 12;
		const uint32_t maxPackets = Rnd() % 4 ? (1u << 20) : Rnd() % 64;
		const uint32_t waits = Rnd() % 4;
		Ctx cc, co;
		cc.stopAfter = co.stopAfter = Rnd() % 4 ? 0xFFFFFFFF : Rnd() % 6;
		cc.seen = co.seen = 0;

		pm4_scan_t s;
		memset(&s, 0xA5, sizeof(s));
		s.regs = s_regsC.data();
		s.map = Map;
		s.on_draw = Draw;
		s.ctx = &cc;
		s.max_depth = depth;
		s.semaphore_waits = waits;
		s.max_packets = maxPackets;
		pm4_scan(&s, words, count);

		uint32_t oWaits = waits, oDraws = 0xEEEE, oCalled = 0xEEEE;
		const int oEnd = oracle_scan(s_regsO.data(), Map, Draw, &co, depth, &oWaits, maxPackets, words, count, &oDraws, &oCalled);

		CHECK(s.end == oEnd);
		CHECK(s.draws == oDraws);
		CHECK(s.called == oCalled);
		CHECK(s.semaphore_waits == oWaits);
		CHECK(cc.log == co.log);
		CHECK(memcmp(s_regsC.data(), s_regsO.data(), PM4_MAX_REGISTER * 4) == 0);
		if (s.end >= 0 && s.end < 5)
			ends[s.end]++;
		draws += s.draws;

		uint32_t callsC = 0xEEEE, callsO = 0xEEEE;
		const uint32_t n = Rnd() % 4 ? count : Rnd() % (count + 1);
		CHECK(pm4_whole_packets(words, n, &callsC) == oracle_whole_packets(words, n, &callsO));
		CHECK(callsC == callsO);
		if (s_failed)
			return;
	}
	printf("pm4_scan: %u scans, %llu draws; ends done %u stopped %u waited %u unreadable %u limit %u\n", rounds,
		(unsigned long long)draws, ends[0], ends[1], ends[2], ends[3], ends[4]);
	// each end reached
	for (int e = 0; e < 5; e++)
		CHECK(ends[e] > 0);
}

static void Waits()
{
	static const uint32_t kEdge[] = {0, 1, 2, 0x7FFFFFFF, 0x80000000, 0xFFFFFFFE, 0xFFFFFFFF};
	for (uint32_t op = 0; op < 16; op++)
		for (uint32_t a = 0; a < 7; a++)
			for (uint32_t b = 0; b < 7; b++)
				CHECK(pm4_wait_passes(op, kEdge[a], kEdge[b]) == oracle_wait_passes(op, kEdge[a], kEdge[b]));
	for (uint32_t i = 0; i < 100000; i++)
	{
		const uint32_t op = Rnd(), a = Rnd() % 4 ? Rnd() % 8 : Rnd(), b = Rnd() % 4 ? Rnd() % 8 : Rnd();
		CHECK(pm4_wait_passes(op, a, b) == oracle_wait_passes(op, a, b));
	}
}

static void Inputs()
{
	std::vector<uint32_t> regs(PM4_MAX_REGISTER), toC(PM4_MAX_REGISTER), toO(PM4_MAX_REGISTER);
	for (uint32_t i = 0; i < PM4_MAX_REGISTER; i++)
		regs[i] = Rnd();
	for (int kind = 0; kind < 3; kind++)
	{
		const uint64_t before = pm4_pixel_inputs(regs.data());
		CHECK(before == oracle_inputs(0, regs.data()));
		for (uint32_t i = 0; i < 2000; i++)
		{
			regs[Rnd() % PM4_MAX_REGISTER] = Rnd();
			const uint32_t r = Rnd() % 3 ? 0xA000 + Rnd() % 0x300 : 0xE000 + Rnd() % 0xA00;
			regs[r] ^= 1u << (Rnd() % 32);
			CHECK(pm4_pixel_inputs(regs.data()) == oracle_inputs(0, regs.data()));
			CHECK(pm4_vertex_inputs(regs.data()) == oracle_inputs(1, regs.data()));
			CHECK(pm4_geometry_inputs(regs.data()) == oracle_inputs(2, regs.data()));
		}
		for (uint32_t i = 0; i < PM4_MAX_REGISTER; i++)
			toC[i] = toO[i] = Rnd();
		pm4_copy_inputs(kind, toC.data(), regs.data());
		oracle_copy(kind, toO.data(), regs.data());
		CHECK(toC == toO);
		// the copy digests as the whole file does
		CHECK(oracle_inputs(kind, toC.data()) == oracle_inputs(kind, regs.data()));
	}
}

template<typename F>
static double Time(F f)
{
	double best = 1e30;
	for (int r = 0; r < 7; r++)
	{
		const auto t0 = std::chrono::steady_clock::now();
		f();
		const double t = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
		if (t < best)
			best = t;
	}
	return best;
}

static bool NoDraw(void*, uint32_t*)
{
	return true;
}

static const uint32_t* MapFast(void*, uint32_t phys, uint32_t count)
{
	if ((phys & 3) || (uint64_t)phys + (uint64_t)count * 4 + 8 > (uint64_t)kGuestWords * 4)
		return NULL;
	return (const uint32_t*)((const uint8_t*)s_guest.data() + phys);
}

static void Speed()
{
	// a frame's worth of register writes and draws
	std::vector<uint32_t> w;
	for (uint32_t i = 0; i < 1500; i++)
	{
		w.push_back(Header3(IT_SET_CONTEXT_REG, 9));
		w.push_back(Rnd() % 0x300);
		for (int k = 0; k < 8; k++)
			w.push_back(Rnd());
		w.push_back(Header3(IT_SET_ALU_CONST, 17));
		w.push_back(Rnd() % 0x400);
		for (int k = 0; k < 16; k++)
			w.push_back(Rnd());
		w.push_back(Header3(IT_DRAW_INDEX_AUTO, 2));
		w.push_back(3);
		w.push_back(0);
	}
	s_used = 0x100;
	const uint32_t at = Place(w);
	const uint32_t* words = s_guest.data() + at / 4;
	const uint32_t count = (uint32_t)w.size();
	volatile uint64_t sink = 0;
	const double tc = Time([&] {
		for (int r = 0; r < 20; r++)
		{
			pm4_scan_t s;
			memset(&s, 0, sizeof(s));
			s.regs = s_regsC.data();
			s.map = MapFast;
			s.on_draw = NoDraw;
			s.max_depth = 4;
			s.max_packets = 1u << 20;
			pm4_scan(&s, words, count);
			sink += s.draws;
		}
	});
	const double to = Time([&] {
		for (int r = 0; r < 20; r++)
		{
			uint32_t waits = 0, d, c;
			oracle_scan(s_regsO.data(), MapFast, NoDraw, NULL, 4, &waits, 1u << 20, words, count, &d, &c);
			sink += d;
		}
	});
	const double dc = Time([&] {
		for (int r = 0; r < 2000; r++)
			sink += pm4_vertex_inputs(s_regsC.data()) + pm4_pixel_inputs(s_regsC.data());
	});
	const double dor = Time([&] {
		for (int r = 0; r < 2000; r++)
			sink += oracle_inputs(1, s_regsC.data()) + oracle_inputs(0, s_regsC.data());
	});
	printf("speed: scan C %.3f ms old %.3f ms; digests C %.3f ms old %.3f ms\n", tc * 1e3, to * 1e3, dc * 1e3, dor * 1e3);
}

int main(int argc, char** argv)
{
	s_used = 0x100;
	for (uint32_t i = 0; i < kGuestWords; i++)
		s_guest[i] = Rnd();
	if (argc > 1 && !strcmp(argv[1], "--speed"))
	{
		Speed();
		return 0;
	}
	Scans(10000);
	Waits();
	Inputs();
	if (s_failed)
	{
		printf("scan_test: %d failed\n", s_failed);
		return 1;
	}
	printf("scan_test: all passed\n");
	return 0;
}
