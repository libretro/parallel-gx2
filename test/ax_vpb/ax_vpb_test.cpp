// ax_vpb.c (what the AXSetVoice* and AXGetVoice* calls write into a voice)
// against the C++ it replaces (oracle_wrap.cpp), through the calls as
// ax_voice.cpp makes them
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <stdlib.h>
#include <math.h>

#include "Cafe/OS/libs/snd_core/ax_vpb.h"
#include "oracle.h"

static int s_fail;
static int s_checks;

#define CHECK(c, ...) do { s_checks++; if (!(c)) { s_fail++; if (s_fail < 40) { printf("FAIL %s:%d ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } } while (0)

static uint32_t s_rng = 0x5EED9876;
static uint32_t rnd(void)
{
	s_rng ^= s_rng << 13;
	s_rng ^= s_rng >> 17;
	s_rng ^= s_rng << 5;
	return s_rng;
}

static const int N = 4;
static const int VPB = 0x58;
static const int VOICE = 0x2C0;

// guest memory: the C's voices, then the C++'s
extern uint8* memory_base;
static uint8_t s_mem[0x10000];
static uint8_t* const s_vpb_c = s_mem + 0x1000;
static uint8_t* const s_vpb_o = s_mem + 0x2000;
static uint8_t s_in_c[N][VOICE], s_in_o[N][VOICE];
static uint32_t s_acq_c[N], s_acq_o[N];
static uint32_t s_per_frame = 144;

static void put16(uint8_t* p, uint32_t v)
{
	p[0] = (uint8_t)(v >> 8);
	p[1] = (uint8_t)v;
}

static void put32(uint8_t* p, uint32_t v)
{
	p[0] = (uint8_t)(v >> 24);
	p[1] = (uint8_t)(v >> 16);
	p[2] = (uint8_t)(v >> 8);
	p[3] = (uint8_t)v;
}

static uint32_t get16(const uint8_t* p)
{
	return ((uint32_t)p[0] << 8) | p[1];
}

static uint32_t get32(const uint8_t* p)
{
	return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
}

// the calls as ax_voice.cpp makes them of the C
static uint8_t* internal_c(uint8_t* vpb)
{
	uint32_t index = get32(vpb);
	return index < AXV_VOICES ? s_in_c[index] : NULL;
}

static void acquire_c(uint8_t* vpb)
{
	s_acq_c[(vpb - s_vpb_c) / VPB]++;
}

static void set_offset_c(uint8_t* vpb, int which, uint32_t off)
{
	axv_set_offset(vpb, internal_c(vpb), which, off, get32(vpb + 0x44));
	acquire_c(vpb);
}

static int32_t c_call(int op, uint8_t* vpb, const uint32_t* a, uint8_t* data, float ratio)
{
	uint8_t* in = internal_c(vpb);
	uint8_t pb[0x14];
	switch (op)
	{
	case 0: { int r = axv_device_mix(vpb, in, (int32_t)a[0], (int32_t)a[1], data); if (r == 0) acquire_c(vpb); return r; }
	case 1: if (axv_state(vpb, in, (int32_t)a[0])) acquire_c(vpb); return 0;
	case 2: return axv_running(in);
	case 3: axv_type(vpb, in, a[0] & 0xFFFF); acquire_c(vpb); return 0;
	case 4: axv_adpcm(vpb, in, data); acquire_c(vpb); return 0;
	case 5: axv_adpcm_loop(vpb, in, data); acquire_c(vpb); return 0;
	case 6: axv_src(vpb, in, data); acquire_c(vpb); return 0;
	case 7: axv_src_type(vpb, in, a[0]); acquire_c(vpb); return 0;
	case 8: if (axv_src_ratio(vpb, in, ratio)) acquire_c(vpb); return 0;
	case 9: axv_ve(vpb, in, data); acquire_c(vpb); return 0;
	case 10: axv_lpf(vpb, in, data); acquire_c(vpb); return 0;
	case 11: axv_lpf_coefs(vpb, in, a[0] & 0xFFFF, a[1] & 0xFFFF); acquire_c(vpb); return 0;
	case 12: axv_biquad(vpb, in, data); acquire_c(vpb); return 0;
	case 13: axv_biquad_coefs(vpb, in, a[0] & 0xFFFF, a[1] & 0xFFFF, a[2] & 0xFFFF, a[3] & 0xFFFF, a[4] & 0xFFFF); acquire_c(vpb); return 0;
	case 14:
		if (get32(data + 0x10) == 0)
			return 0;
		if (axv_set_offsets(vpb, in, data, get32(data + 0x10)))
			acquire_c(vpb);
		return 0;
	case 15: axv_get_offsets(vpb, in, data, get32(vpb + 0x44)); return 0;
	case 16: set_offset_c(vpb, AXV_CURRENT, a[0]); return 0;
	case 17: set_offset_c(vpb, AXV_LOOP, a[0]); return 0;
	case 18: set_offset_c(vpb, AXV_END, a[0]); return 0;
	case 19: axv_loop(vpb, in, a[0] & 0xFFFF); acquire_c(vpb); return 0;
	case 20: axv_loop_reset(get32(vpb)); return 0;
	case 21: return axv_loop_count(in, get32(vpb), s_per_frame);
	case 22: case 23: case 24:
		put32(vpb + 0x44, a[1]);
		axv_get_offsets(vpb, in, pb, a[1]);
		set_offset_c(vpb, op == 22 ? AXV_CURRENT : op == 23 ? AXV_LOOP : AXV_END, a[0]);
		return 0;
	case 25: case 26:
	{
		uint8_t* out = op == 25 ? pb : data;
		put32(vpb + 0x44, a[0]);
		axv_get_offsets(vpb, in, out, a[0]);
		memcpy(vpb + 0x34, out, 0x14);
		return op == 25 ? (int32_t)get32(pb + 0x0C) : 0;
	}
	case 27:
		put32(vpb + 0x44, a[0]);
		axv_get_offsets(vpb, in, vpb + 0x34, a[0]);
		return 0;
	case 28:
		memcpy(pb, data, 0x14);
		put32(pb + 0x10, a[0]);
		return c_call(14, vpb, a, pb, ratio);
	}
	return 0;
}

static const int OPS = 29;

// a random buffer of a call's data: mixes of volumes and deltas, offsets of
// every format, filters and coefficients
static void fill(uint8_t* d, int op)
{
	for (int i = 0; i < 0x80; i++)
		d[i] = (uint8_t)rnd();
	if (op == 0)
		for (int i = 0; i < 24; i++)
		{
			uint8_t* m = d + i * 4;
			switch (rnd() % 4)
			{
			case 0: memset(m, 0, 4); break;
			case 1: m[2] = m[3] = 0; break;
			case 2: m[0] = m[1] = 0; break;
			}
		}
	if (op == 14 || op == 26 || op == 28)
	{
		static const uint32_t fmts[] = { 0x00, 0x0A, 0x19, 0x00, 0x0A, 0x19, 0x07 };
		put16(d, fmts[rnd() % 7]);
		if (rnd() % 20 == 0)
			put32(d + 0x10, 0);
		else if (rnd() & 1)
			put32(d + 0x10, rnd() % 0x20000000);
	}
}

static float any_ratio(void)
{
	switch (rnd() % 8)
	{
	case 0: return (rnd() & 1) ? 1.0f : 1.0f / 65536.0f;
	case 1: return (float)(rnd() % 100000) / 10000.0f;
	case 2: return -(float)(rnd() % 1000) / 100.0f;
	case 3: return (float)(rnd() % 1000) / 1000.0f;
	case 4: return NAN;
	case 5: return 8.0f + (float)(rnd() % 100) / 10.0f;
	case 6: return (float)rnd() / 65536.0f / 65536.0f * 32767.0f;
	default: return (float)(rnd() % 0x80000) / 65536.0f;
	}
}

static bool voices_same(void)
{
	return memcmp(s_vpb_c, s_vpb_o, N * VPB) == 0 && memcmp(s_in_c, s_in_o, sizeof(s_in_c)) == 0 &&
		memcmp(s_acq_c, s_acq_o, sizeof(s_acq_c)) == 0;
}

static void first_difference(void)
{
	for (int i = 0; i < N * VPB; i++)
		if (s_vpb_c[i] != s_vpb_o[i])
		{
			printf("  vpb %d +0x%02x: %02x %02x\n", i / VPB, i % VPB, s_vpb_c[i], s_vpb_o[i]);
			return;
		}
	for (int v = 0; v < N; v++)
		for (int i = 0; i < VOICE; i++)
			if (s_in_c[v][i] != s_in_o[v][i])
			{
				printf("  internal %d +0x%03x: %02x %02x\n", v, i, s_in_c[v][i], s_in_o[v][i]);
				return;
			}
	printf("  acquires\n");
}

static void reset_voices(void)
{
	for (int v = 0; v < N; v++)
	{
		for (int i = 0; i < VPB; i++)
			s_vpb_c[v * VPB + i] = (uint8_t)rnd();
		put32(s_vpb_c + v * VPB, v);
		for (int i = 0; i < VOICE; i++)
			s_in_c[v][i] = (uint8_t)rnd();
		// the formats the calls know, mostly
		static const uint32_t fmts[] = { 0x00, 0x0A, 0x19, 0x07 };
		put16(s_in_c[v] + 0x180, fmts[rnd() % 4]);
		put16(s_vpb_c + v * VPB + 0x34, fmts[rnd() % 4]);
		static const uint32_t modes[] = { 0, 1, 2, 3 };
		put16(s_in_c[v] + 0x008, modes[rnd() % 4]);
		if (rnd() & 1)
			put16(s_in_c[v] + 0x00E, 0);
		s_acq_c[v] = 0;
		axv_loop_reset(v);
	}
	memcpy(s_vpb_o, s_vpb_c, N * VPB);
	memcpy(s_in_o, s_in_c, sizeof(s_in_c));
	memcpy(s_acq_o, s_acq_c, sizeof(s_acq_c));
	for (int v = 0; v < N; v++)
		oracle_call(20, s_vpb_o + v * VPB, NULL, NULL, 0.0f);
}

// the loop count divided by a loop of no length, which the C++ took down on
static bool loop_of_nothing(const uint8_t* in)
{
	uint32_t loop = get32(in + 0x184), end = get32(in + 0x188);
	uint32_t ratio = get16(in + 0x008) == 2 ? 0x10000 : get32(in + 0x1B8);
	if (ratio == 0 || loop >= end)
		return false;
	uint32_t len = ((end - loop) * 0x10000) / ratio;
	return len == 0;
}

static void test_calls(int rounds)
{
	uint8_t dc[0x80], dor[0x80];
	reset_voices();
	for (int r = 0; r < rounds; r++)
	{
		if (rnd() % 64 == 0)
		{
			reset_voices();
			s_per_frame = (rnd() & 1) ? 144 : 96;
			oracle_setup(s_vpb_o, &s_in_o[0][0], s_acq_o, s_per_frame);
		}
		int op = (int)(rnd() % OPS);
		int v = (int)(rnd() % N);
		uint32_t a[5];
		for (int i = 0; i < 5; i++)
			a[i] = rnd();
		switch (op)
		{
		case 0: a[0] = rnd() % 4; a[1] = (uint32_t)((int32_t)(rnd() % 5) - 1); break;
		case 1: a[0] = (rnd() & 1) ? rnd() % 3 : a[0]; break;
		case 7: a[0] = rnd() % 7; break;
		case 16: case 17: case 18:
			if (rnd() & 1)
				a[0] %= 0x100000;
			break;
		case 22: case 23: case 24: case 25: case 26: case 27: case 28:
			if (rnd() & 1)
				a[1] = a[0] % 0x20000000;
			a[0] = (rnd() & 1) ? a[0] % 0x20000000 : a[0];
			if (op >= 25)
				a[0] = a[0] ? a[0] : 1;
			else
				a[1] = a[1] ? a[1] : 1;
			break;
		}
		if (op == 27 || op == 28)
			a[0] %= sizeof(s_mem);
		// a loop around a frame's length, a cursor on its loop or end, a state
		// the AXVPB has in its low half
		if (op == 21 && (rnd() & 1))
		{
			uint8_t* ic = s_in_c[v];
			uint32_t loop = rnd() % 1000, end, cur;
			if (rnd() & 1)
			{
				put16(ic + 0x008, 1);
				put32(ic + 0x1B8, 0x10000);
			}
			switch (rnd() % 4)
			{
			case 0: end = loop + s_per_frame; break;
			case 1: end = loop + rnd() % 300; break;
			case 2: end = loop - rnd() % 50; break;
			default: end = loop + 1000 + rnd() % 1000; break;
			}
			switch (rnd() % 4)
			{
			case 0: cur = loop; break;
			case 1: cur = end; break;
			case 2: cur = get32(ic + 0x18C); break;
			default: cur = loop + rnd() % 2000; break;
			}
			put32(ic + 0x184, loop);
			put32(ic + 0x188, end);
			put32(ic + 0x18C, cur);
			memcpy(s_in_o[v], ic, VOICE);
		}
		if (op == 1 && (rnd() & 1))
			a[0] = get32(s_vpb_c + v * VPB + 4) ^ ((rnd() & 1) ? 0x10000 : 0);
		float ratio = any_ratio();
		// the C++ took ratios past 32768 as x86 truncates them: to 0 (test_hardening)
		if (op == 8 && ratio * 65536.0f >= 2147483648.0f)
			continue;
		if (op == 21 && loop_of_nothing(s_in_o[v]))
			continue;
		// the C++ set an offset of an unknown format to what its stack held (test_hardening)
		uint32_t fmt = get16(s_in_o[v] + 0x180);
		if (((op >= 16 && op <= 18) || (op >= 22 && op <= 24)) && fmt != 0x00 && fmt != 0x0A && fmt != 0x19)
			continue;
		fill(dc, op);
		memcpy(dor, dc, sizeof(dc));
		// at times the voice's own offsets
		uint8_t* pc = dc;
		uint8_t* po = dor;
		if (op == 15 && (rnd() & 3) == 0)
		{
			pc = s_vpb_c + v * VPB + 0x34;
			po = s_vpb_o + v * VPB + 0x34;
		}
		int32_t rc = c_call(op, s_vpb_c + v * VPB, a, pc, ratio);
		int32_t ro = oracle_call(op, s_vpb_o + v * VPB, a, po, ratio);
		CHECK(rc == ro, "round %d op %d return %d %d", r, op, rc, ro);
		CHECK(memcmp(dc, dor, sizeof(dc)) == 0, "round %d op %d data", r, op);
		if (!voices_same())
		{
			CHECK(false, "round %d op %d voice %d", r, op, v);
			first_difference();
			reset_voices();
		}
	}
}

// what the C does that the C++ did not
static void test_hardening(void)
{
	uint8_t vpb[VPB], in[VOICE];
	memset(vpb, 0, sizeof(vpb));
	memset(in, 0, sizeof(in));
	// a ratio past 8 is 8, not a number and below 0 are 0
	CHECK(axv_src_ratio(vpb, in, 1e10f) == 1 && get32(in + 0x1B8) == 0x80000, "ratio past 2^31 %08x", get32(in + 0x1B8));
	CHECK(axv_src_ratio(vpb, in, INFINITY) == 0 && get32(in + 0x1B8) == 0x80000, "infinite ratio");
	CHECK(axv_src_ratio(vpb, in, NAN) == 1 && get32(in + 0x1B8) == 0, "ratio not a number");
	CHECK(axv_src_ratio(vpb, in, -3.0f) == 0 && get32(in + 0x1B8) == 0, "negative ratio");
	CHECK(axv_src_ratio(vpb, in, 1.5f) == 1 && get32(in + 0x1B8) == 0x18000, "ratio 1.5");
	// an unknown format leaves the mixer's offsets
	put16(in + 0x180, 0x07);
	memset(in + 0x184, 0x5A, 12);
	axv_set_offset(vpb, in, AXV_CURRENT, 0x1234, 0x1000);
	CHECK(get32(vpb + 0x40) == 0x1234 && get32(in + 0x18C) == 0x5A5A5A5A && (get32(vpb + 0x28) & 0x4000), "unknown format offset");
	axv_set_offset(vpb, in, 3, 0x1234, 0x1000);
	axv_set_offset(vpb, in, -1, 0x1234, 0x1000);
	// a loop of no length counts nothing, where it divided by 0
	put32(in + 0x184, 0x100);
	put32(in + 0x188, 0x101);
	put16(in + 0x008, 1);
	put32(in + 0x1B8, 0x80000);
	axv_loop_reset(2);
	CHECK(axv_loop_count(in, 2, 144) == 0, "loop of nothing");
	// a voice with no converter counts a loop of a sample a sample
	put16(in + 0x008, 2);
	put32(in + 0x184, 0x100);
	put32(in + 0x188, 0x110);
	axv_loop_reset(2);
	CHECK(axv_loop_count(in, 2, 144) == (int32_t)((0 - 0x100u + 144) / 16), "no converter %d", axv_loop_count(in, 2, 144));
	// voices past the 96
	axv_loop_reset(96);
	axv_loop_reset(0xFFFFFFFF);
	CHECK(axv_loop_count(in, 96, 144) == 0 && axv_loop_count(in, 1000, 144) == 0, "past the voices");
	// the remotes and unknown devices
	uint8_t mix[96] = { 1 };
	CHECK(axv_device_mix(vpb, in, 2, 0, mix) == -1 && axv_device_mix(vpb, in, 7, 0, mix) == -1, "remote");
	CHECK(axv_device_mix(vpb, in, 0, 1, mix) == -2 && axv_device_mix(vpb, in, 1, 2, mix) == -2, "index");
	// an unknown source type keeps the filter mode
	put16(in + 0x008, 1);
	CHECK(axv_src_type(vpb, in, 9) == -1 && get16(in + 0x008) == 1 && (get32(vpb + 0x28) & 1), "src type");
}

int main()
{
	memory_base = s_mem;
	for (size_t i = 0; i < sizeof(s_mem); i++)
		s_mem[i] = (uint8_t)rnd();
	oracle_setup(s_vpb_o, &s_in_o[0][0], s_acq_o, s_per_frame);
	test_calls(400000);
	test_hardening();
	printf("ax_vpb: %d checks, %d failures\n", s_checks, s_fail);
	return s_fail ? 1 : 0;
}
