// ax_dsp.c (AX's voice decoding, envelope, filters and bus mixing) against
// the C++ it replaces (oracle_wrap.cpp)
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <stdlib.h>
#include <math.h>
#include <chrono>

#include "Cafe/OS/libs/snd_core/ax.h"
#include "Cafe/OS/libs/snd_core/ax_dsp.h"
#include "oracle.h"

using snd_core::AX_SAMPLES_MAX;

static int s_fail;
static int s_checks;

#define CHECK(c, ...) do { s_checks++; if (!(c)) { s_fail++; if (s_fail < 40) { printf("FAIL %s:%d ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } } while (0)

static uint32_t s_rng = 0x5EED4321;
static uint32_t rnd(void)
{
	s_rng ^= s_rng << 13;
	s_rng ^= s_rng >> 17;
	s_rng ^= s_rng << 5;
	return s_rng;
}

#if defined(__x86_64__) || defined(__i386__) || defined(_M_X64) || defined(_M_IX86)
// the C truncates floats past 32 bits as x86 does; the C++ did as the host does
static const bool s_x86 = true;
#else
static const bool s_x86 = false;
#endif

static const int VOICE = 0x2C0;
static const int NVPB = 4;
static const size_t VPB = sizeof(snd_core::AXVPB);
static const uint32_t MEM = 0x80000;
static uint8_t s_mem[MEM];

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

static uint32_t small_signed(uint32_t range)
{
	return (uint32_t)((int32_t)(rnd() % (2 * range + 1)) - (int32_t)range);
}

// a random voice and the AXVPBs it is one of; bounded keeps every float the
// filters store in 32 bits
static void make_voice(uint8_t* v, uint8_t* vpbs, int32_t count, bool bounded)
{
	for (int i = 0; i < VOICE; i++)
		v[i] = (uint8_t)rnd();
	for (size_t i = 0; i < NVPB * VPB; i++)
		vpbs[i] = (uint8_t)rnd();
	static const uint32_t modes[] = { 0, 1, 2, 0, 1, 2, 0, 1, 2, 3 };
	static const uint32_t fmts[] = { 0x00, 0x0A, 0x19, 0x00, 0x0A, 0x19, 0x00, 0x0A, 0x19, 0x07 };
	uint32_t mode = modes[rnd() % 10];
	uint32_t fmt = fmts[rnd() % 10];
	if (rnd() % 50 == 0)
		mode = rnd() & 0xFFFF;
	put16(v + 0x008, mode);
	put16(v + 0x180, fmt);
	put16(v + 0x16A, (rnd() % 8) ? 1 + rnd() % 3 : 0);
	put16(v + 0x17E, (rnd() & 1) ? ((rnd() & 1) ? 1 : 0x100) : 0);
	// the high extension's 512 MB, all of them the same 4 GB wrapped round
	static const uint32_t exts[] = { 0, 0, 0, 8, 0x10, 0xFFF8 };
	put16(v + 0x182, exts[rnd() % 6]);
	put16(v + 0x2A0, rnd() % NVPB);
	uint8_t* vpb = vpbs + get16(v + 0x2A0) * VPB;
	// the sample rate
	uint32_t ratio;
	switch (rnd() % 5)
	{
	case 0: ratio = 0x10000; break;
	case 1: ratio = 0x8000 + rnd() % 0x10000; break;
	case 2: ratio = rnd() % 0x40000; break;
	case 3: ratio = rnd() % 0x400000; break;
	default: ratio = 0x10000 + small_signed(64); break;
	}
	uint32_t frac = (rnd() % 3) ? rnd() & 0xFFFF : 0;
	if (ratio == 0x10000 && (rnd() & 1))
		frac = 0;
	put32(v + 0x1B8, ratio);
	put16(v + 0x1BC, frac);
	// ahead this frame, in samples
	uint32_t ahead = (uint32_t)(((uint64_t)frac + (uint64_t)ratio * (uint32_t)count) >> 16);
	if (fmt == 0x00)
	{
		// nibbles; the internal loop and current offsets count from the AXVPB's loop
		uint32_t samples = rnd() % 0x10000;
		uint32_t loop = 2 + rnd() % 0x60000;
		if (rnd() & 1)
			loop = (loop & ~0xFu) + 2;
		uint32_t iloop = rnd();
		uint32_t d = rnd() % 0x4000;
		uint32_t pos = loop + d;
		uint32_t end;
		switch (rnd() % 4)
		{
		case 0: end = pos + rnd() % (ahead * 16 / 14 + 4); break;
		case 1: end = pos + rnd() % 64; break;
		case 2: end = pos + 0x10000; break;
		default: end = rnd() % 0x68000; break;
		}
		if (rnd() % 8 == 0)
			end = (end & ~0xFu) + (rnd() & 1);
		// nibble offsets past 2^31 halve to a signed byte offset: samples
		// a quarter of the way up meet them in the test's memory
		if (rnd() % 8 == 0)
		{
			loop += 0x80000000u;
			pos += 0x80000000u;
			if (end < 0x80000000u)
				end += 0x80000000u;
			samples += 0x40000000u;
		}
		put32(vpb + 0x44, samples);
		put32(vpb + 0x38, loop);
		put32(vpb + 0x3C, end);
		put32(v + 0x184, iloop);
		put32(v + 0x18C, iloop + d);
	}
	else
	{
		// samples (PCM16) or bytes (PCM8)
		uint32_t cur = rnd() % 0x20000;
		uint32_t loop = rnd() % 0x20000;
		uint32_t end;
		switch (rnd() % 3)
		{
		case 0: end = cur + rnd() % (ahead + 4); break;
		case 1: end = cur + 0x10000; break;
		default: end = rnd() % 0x20000; break;
		}
		put32(v + 0x184, loop);
		put32(v + 0x188, end);
		put32(v + 0x18C, cur);
	}
	// envelope
	switch (rnd() % 4)
	{
	case 0: put16(v + 0x17A, 0x8000); put16(v + 0x17C, 0); break;
	case 1: put16(v + 0x17A, rnd() % 0x8001); put16(v + 0x17C, 0); break;
	case 2: put16(v + 0x17A, rnd() % 0xC000); put16(v + 0x17C, small_signed(64)); break;
	default: put16(v + 0x17A, 0x7000 + rnd() % 0x1800); put16(v + 0x17C, small_signed(16)); break;
	}
	// low pass
	put16(v + 0x1CC, (rnd() & 1) ? 0 : rnd() & 0xFFFF);
	if (bounded)
	{
		put16(v + 0x1D0, rnd() % 0x4000);
		put16(v + 0x1D2, small_signed(0x4000));
		put16(v + 0x1CE, small_signed(0x4000));
	}
	// biquad
	static const uint32_t ons[] = { 0, 0x0200, 0x0002, 0x0200 };
	put16(v + 0x1D4, ons[rnd() % 4]);
	if (rnd() & 1)
		put16(v + 0x1E0, 0);
	if (bounded)
		for (int i = 0; i < 5; i++)
			put16(v + 0x1DE + i * 2, small_signed(0x2000));
	// device mixes
	for (int i = 0; i < 24 + 32; i++)
	{
		uint8_t* m = v + 0x028 + i * 4;
		if (rnd() & 1)
			put16(m + 2, 0);
		else
			put16(m + 2, small_signed(32));
		if (bounded)
			put16(m, 0x4900 + rnd() % 0x6E00); // four frames of ramp from the ends
	}
	if (rnd() % 4 == 0)
		for (int i = 0; i < 12; i++)
			put16(v + 0x010 + i * 2, 0);
}

// the voice's own AXVPB, as ax_mix.cpp hands it to the C
static uint8_t* own(uint8_t* vpbs, const uint8_t* v)
{
	return vpbs + get16(v + 0x2A0) * VPB;
}

static bool same(const void* a, const void* b, size_t n)
{
	return memcmp(a, b, n) == 0;
}

static float s_tv_c[ORACLE_TV], *s_tv_o;
static float s_drc_c[ORACLE_DRC], *s_drc_o;

static void fill_buses(void)
{
	for (int i = 0; i < ORACLE_TV; i++)
		s_tv_c[i] = (float)(int32_t)(rnd() % 2000001 - 1000000);
	for (int i = 0; i < ORACLE_DRC; i++)
		s_drc_c[i] = (float)(int32_t)(rnd() % 2000001 - 1000000);
	memcpy(s_tv_o, s_tv_c, sizeof(s_tv_c));
	memcpy(s_drc_o, s_drc_c, sizeof(s_drc_c));
}

static int32_t any_count(void)
{
	switch (rnd() % 4)
	{
	case 0: return 96;
	case 1: return 144;
	case 2: return 4 * (1 + rnd() % 36);
	default: return 1 + rnd() % 144;
	}
}

// a voice through the C and the C++ for frames in a row
static void test_voices(int rounds)
{
	uint8_t vc[VOICE], vo[VOICE];
	uint8_t vpbs[NVPB * VPB];
	float dc[AX_SAMPLES_MAX + 8], dor[AX_SAMPLES_MAX + 8];
	int frames_checked = 0;
	for (int r = 0; r < rounds; r++)
	{
		int32_t count = any_count();
		bool bounded = !s_x86 || (rnd() & 1);
		make_voice(vc, vpbs, count, bounded);
		uint32_t mode = get16(vc + 0x008), fmt = get16(vc + 0x180);
		if (mode == 2 && fmt == 0x19)
			continue; // PCM8 with no converter: the C++ decoded nothing (test_pcm8_none)
		memcpy(vo, vc, VOICE);
		int sc2 = rnd() & 1;
		int frames = 1 + rnd() % 4;
		fill_buses();
		for (int f = 0; f < frames; f++)
		{
			uint32_t ratio = get32(vc + 0x1B8), frac = get16(vc + 0x1BC);
			// the C++ wrapped the ADPCM samples a frame takes past 32 bits
			if (fmt == 0x00 && mode < 2 && (uint64_t)frac + (uint64_t)ratio * (uint32_t)count >= 0x100000000ull)
				break;
			memset(dc, 0, sizeof(dc));
			memset(dor, 0, sizeof(dor));
			int ret = axd_voice(vc, own(vpbs, vc), s_mem, dc, count, sc2, s_tv_c, s_drc_c);
			oracle_voice(vo, vpbs, dor, count, sc2);
			bool big = fmt == 0x00 && mode < 2 && (((uint64_t)frac + (uint64_t)ratio * (uint32_t)count) >> 16) >= 4096;
			CHECK(ret == (big ? 1 : 0), "round %d ret %d", r, ret);
			CHECK(same(dc, dor, count * sizeof(float)), "round %d frame %d mode %u fmt %02x count %d samples", r, f, mode, fmt, count);
			CHECK(same(vc, vo, VOICE), "round %d frame %d mode %u fmt %02x count %d voice", r, f, mode, fmt, count);
			CHECK(same(s_tv_c, s_tv_o, sizeof(s_tv_c)), "round %d frame %d tv", r, f);
			CHECK(same(s_drc_c, s_drc_o, sizeof(s_drc_c)), "round %d frame %d drc", r, f);
			if (!same(s_tv_c, s_tv_o, sizeof(s_tv_c)) || !same(s_drc_c, s_drc_o, sizeof(s_drc_c)))
				break;
			if (!same(vc, vo, VOICE))
			{
				for (int i = 0; i < VOICE; i++)
					if (vc[i] != vo[i])
					{
						printf("  voice differs at 0x%03x: %02x %02x\n", i, vc[i], vo[i]);
						break;
					}
				break;
			}
			frames_checked++;
		}
	}
	CHECK(frames_checked > rounds / 2, "%d frames", frames_checked);
}

// PCM8 with no sample rate converter, which the C++ left undecoded: a byte a
// sample << 16, to the end and round the loop or to 0
static void test_pcm8_none(int rounds)
{
	uint8_t v[VOICE];
	uint8_t vpbs[NVPB * VPB];
	float out[AX_SAMPLES_MAX];
	for (int r = 0; r < rounds; r++)
	{
		int32_t count = any_count();
		make_voice(v, vpbs, count, true);
		put16(v + 0x008, 2);
		put16(v + 0x180, 0x19);
		put32(v + 0x18C, rnd() % 0x20000);
		put32(v + 0x184, rnd() % 0x20000);
		put32(v + 0x188, (rnd() & 1) ? get32(v + 0x18C) + rnd() % 200 : rnd() % 0x20000);
		uint32_t cur = get32(v + 0x18C), end = get32(v + 0x188), loop = get32(v + 0x184);
		bool playing = get16(v + 0x16A) != 0, looping = get16(v + 0x17E) != 0;
		float want[AX_SAMPLES_MAX];
		for (int32_t i = 0; i < count; i++)
		{
			if (!playing)
			{
				want[i] = 0.0f;
				continue;
			}
			want[i] = (float)((int32_t)(int8_t)s_mem[cur] * 65536);
			if (cur == end)
			{
				if (looping)
					cur = loop;
				else
				{
					// the end sample is 0 too, as PCM16's is
					want[i] = 0.0f;
					playing = false;
				}
			}
			else
				cur++;
		}
		bool was = get16(v + 0x16A) != 0;
		CHECK(axd_decode(v, own(vpbs, v), s_mem, out, count) == 0, "round %d", r);
		CHECK(same(out, want, count * sizeof(float)), "round %d pcm8 samples", r);
		if (was)
		{
			CHECK(get32(v + 0x18C) == (cur & 0x1FFFFFFF), "round %d offset %08x %08x", r, get32(v + 0x18C), cur);
			CHECK((get16(v + 0x16A) != 0) == playing, "round %d state", r);
		}
	}
}

static void test_merge(int rounds)
{
	static float in[AX_SAMPLES_MAX * 6];
	static uint32_t oc[AX_SAMPLES_MAX * 6], oo[AX_SAMPLES_MAX * 6];
	for (int r = 0; r < rounds; r++)
	{
		int32_t count = 1 + rnd() % (AX_SAMPLES_MAX * 6);
		int huge = s_x86 && (rnd() % 8 == 0);
		// outputs that the sums do not take past 32 bits (the C++'s were undefined)
		for (int32_t i = 0; i < count; i++)
		{
			in[i] = (float)(int32_t)(rnd() % 0x2000000 - 0x1000000);
			put32((uint8_t*)&oc[i], small_signed(0x10000000));
			if (huge && (rnd() & 1))
			{
				in[i] = (float)(int32_t)rnd() * 64.0f;
				put32((uint8_t*)&oc[i], 0);
			}
			oo[i] = oc[i];
		}
		uint16_t vc = (uint16_t)((rnd() & 1) ? 0x8000 : rnd() % 0x10000), vo = vc;
		int16_t delta = (int16_t)((rnd() & 1) ? 0 : small_signed(100));
		// off x86 the C++ stored a volume ramped past 16 bits as the host does
		if (!s_x86 && delta)
		{
			vc = vo = (uint16_t)(0x4000 + rnd() % 0x4000);
			delta = (int16_t)small_signed(16);
		}
		axd_merge_bus(in, oc, count, &vc, delta);
		oracle_merge_bus(in, oo, count, &vo, delta);
		CHECK(same(oc, oo, count * 4) && vc == vo, "round %d merge count %d delta %d vol %04x %04x", r, count, delta, vc, vo);

		axd_aux_store(in, oc, count);
		oracle_aux_store(in, oo, count);
		CHECK(same(oc, oo, count * 4), "round %d aux store", r);

		float fc[AX_SAMPLES_MAX * 6], fo[AX_SAMPLES_MAX * 6];
		for (int32_t i = 0; i < count; i++)
		{
			fc[i] = fo[i] = (float)(int32_t)(rnd() % 2000001 - 1000000);
			oc[i] = rnd();
		}
		memcpy(oo, oc, count * 4);
		uint16_t vol = (uint16_t)rnd();
		axd_aux_mix(oc, fc, count, vol);
		oracle_aux_mix(oo, fo, count, vol);
		CHECK(same(fc, fo, count * 4), "round %d aux mix", r);
	}
}

// what the C does that the C++ did not
static void test_hardening(void)
{
	uint8_t v[VOICE], keep[VOICE];
	uint8_t vpbs[NVPB * VPB];
	float out[AX_SAMPLES_MAX + 8];
	// an ADPCM sample rate whose samples wrapped past 32 bits decodes nothing
	for (int r = 0; r < 200; r++)
	{
		make_voice(v, vpbs, 144, true);
		put16(v + 0x008, r & 1);
		put16(v + 0x180, 0);
		put32(v + 0x1B8, 0x01C71C72u + rnd() % 0xFE000000u);
		memcpy(keep, v, VOICE);
		for (int i = 0; i < 144; i++)
			out[i] = 1.0f;
		CHECK(axd_decode(v, own(vpbs, v), s_mem, out, 144) == 1, "wrapped ratio decoded");
		bool zero = true;
		for (int i = 0; i < 144; i++)
			zero = zero && out[i] == 0.0f;
		CHECK(zero && same(v, keep, VOICE), "wrapped ratio wrote");
	}
	// 4096 ADPCM samples ahead is past the decoder's, 4095 is not
	for (int r = 0; r < 2; r++)
	{
		uint8_t vo[VOICE];
		float oo[AX_SAMPLES_MAX + 8];
		make_voice(v, vpbs, 128, true);
		put16(v + 0x008, 1);
		put16(v + 0x180, 0);
		put16(v + 0x16A, 1);
		put16(v + 0x1BC, 0);
		put32(v + 0x1B8, r ? 0x1FFFFF : 0x200000);
		put32(v + 0x184, 0);
		put32(v + 0x18C, 0x12);
		put32(own(vpbs, v) + 0x44, 0x100);
		put32(own(vpbs, v) + 0x38, 0x12);
		put32(own(vpbs, v) + 0x3C, 0x20000);
		memcpy(vo, v, VOICE);
		memset(out, 0, sizeof(out));
		memset(oo, 0, sizeof(oo));
		CHECK(axd_decode(v, own(vpbs, v), s_mem, out, 128) == (r ? 0 : 1), "4096 ahead %d", r);
		oracle_decode(vo, vpbs, oo, 128);
		CHECK(same(v, vo, VOICE) && same(out, oo, 128 * sizeof(float)), "4096 ahead %d against the C++", r);
	}
	// more samples than a frame has are a frame's
	make_voice(v, vpbs, 144, true);
	put16(v + 0x008, 2);
	put16(v + 0x180, 0x0A);
	put16(v + 0x16A, 1);
	put32(v + 0x18C, 0x100);
	put32(v + 0x188, 0x80);
	for (int i = 0; i < AX_SAMPLES_MAX + 8; i++)
		out[i] = 7.0f;
	axd_decode(v, own(vpbs, v), s_mem, out, 100000);
	CHECK(out[AX_SAMPLES_MAX] == 7.0f, "past a frame");
	CHECK(axd_decode(v, own(vpbs, v), s_mem, out, 0) == 0 && axd_decode(v, own(vpbs, v), s_mem, out, -5) == 0, "no count");
	// an unknown mode or format decodes zeros
	put16(v + 0x008, 7);
	out[0] = 3.0f;
	axd_decode(v, own(vpbs, v), s_mem, out, 8);
	CHECK(out[0] == 0.0f, "unknown mode");
	put16(v + 0x008, 1);
	put16(v + 0x180, 0x05);
	out[0] = 3.0f;
	axd_decode(v, own(vpbs, v), s_mem, out, 8);
	CHECK(out[0] == 0.0f, "unknown format");
	// floats past 32 bits are stored as x86 truncates them (INT32_MIN's low bits)
	make_voice(v, vpbs, 8, true);
	put16(v + 0x1D4, 0x0200);
	for (int i = 0; i < 5; i++)
		put16(v + 0x1DE + i * 2, 0);
	for (int i = 0; i < 8; i++)
		out[i] = (i == 7) ? 1e30f : NAN;
	axd_biquad(v, out, 8);
	CHECK(get16(v + 0x1D6) == 0 && get16(v + 0x1D8) == 0, "biquad x %04x %04x", get16(v + 0x1D6), get16(v + 0x1D8));
	put16(v + 0x1CC, 1);
	put16(v + 0x1D0, 0x7FFF);
	put16(v + 0x1D2, 0);
	for (int i = 0; i < 8; i++)
		out[i] = 1e20f;
	axd_lowpass(v, out, 8);
	CHECK(get16(v + 0x1CE) == 0, "lowpass %04x", get16(v + 0x1CE));
	uint32_t o;
	put32((uint8_t*)&o, 5);
	out[0] = NAN;
	uint16_t vol = 0x8000;
	axd_merge_bus(out, &o, 1, &vol, 0);
	CHECK(get32((const uint8_t*)&o) == 0x80000005u, "merge %08x", get32((const uint8_t*)&o));
}

// the C against the C++ on 64 voices of each kind, a thousand frames
static void bench(void)
{
	static const uint32_t kinds[][2] = { { 1, 0x00 }, { 1, 0x0A }, { 2, 0x00 }, { 2, 0x0A }, { 1, 0x19 } };
	static const char* names[] = { "ADPCM linear", "PCM16 linear", "ADPCM none", "PCM16 none", "PCM8 linear" };
	static uint8_t vc[64][VOICE], vo[64][VOICE];
	uint8_t vpbs[NVPB * VPB];
	float d[AX_SAMPLES_MAX + 8];
	for (int k = 0; k < 5; k++)
	{
		for (int i = 0; i < 64; i++)
		{
			make_voice(vc[i], vpbs, 144, true);
			put16(vc[i] + 0x008, kinds[k][0]);
			put16(vc[i] + 0x180, kinds[k][1]);
			put16(vc[i] + 0x16A, 1);
			put16(vc[i] + 0x17E, 1);
			put16(vc[i] + 0x2A0, 0);
			put32(vc[i] + 0x184, 0x1000);
			put32(vc[i] + 0x188, 0x1000 + 0x8000 + i);
			put32(vc[i] + 0x18C, 0x1000 + i * 64);
			put32(vc[i] + 0x1B8, 0x8000 + rnd() % 0x10000);
			put16(vc[i] + 0x1D4, (i & 1) ? 0x0200 : 0);
			put16(vc[i] + 0x1CC, (i & 2) ? 1 : 0);
			memcpy(vo[i], vc[i], VOICE);
		}
		// the ADPCM voices' samples, loop and end
		put32(vpbs + 0x44, 0x100);
		put32(vpbs + 0x38, 0x1000);
		put32(vpbs + 0x3C, 0x1000 + 0x8000 + 2);
		double tc = 1e30, to = 1e30, dtc = 1e30, dto = 1e30;
		// each first and second in turn, from the same voices and into the
		// same buses
		static uint8_t start[64][VOICE];
		memcpy(start, vc, sizeof(start));
		for (int rep = 0; rep < 30; rep++)
		{
			for (int side = 0; side < 2; side++)
			{
				bool c_side = (side ^ (rep & 1)) != 0;
				fill_buses();
				memcpy(c_side ? vc : vo, start, sizeof(start));
				auto t0 = std::chrono::steady_clock::now();
				for (int f = 0; f < 200; f++)
					for (int i = 0; i < 64; i++)
						if (c_side)
							axd_voice(vc[i], own(vpbs, vc[i]), s_mem, d, 144, 1, s_tv_o, s_drc_o);
						else
							oracle_voice(vo[i], vpbs, d, 144, 1);
				double t = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
				if (c_side)
					tc = t < tc ? t : tc;
				else
					to = t < to ? t : to;
			}
		}
		// the decoders alone
		for (int rep = 0; rep < 30; rep++)
		{
			for (int side = 0; side < 2; side++)
			{
				bool c_side = (side ^ (rep & 1)) != 0;
				memcpy(c_side ? vc : vo, start, sizeof(start));
				auto t0 = std::chrono::steady_clock::now();
				for (int f = 0; f < 200; f++)
					for (int i = 0; i < 64; i++)
						if (c_side)
							axd_decode(vc[i], own(vpbs, vc[i]), s_mem, d, 144);
						else
							oracle_decode(vo[i], vpbs, d, 144);
				double t = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
				if (c_side)
					dtc = t < dtc ? t : dtc;
				else
					dto = t < dto ? t : dto;
			}
		}
		printf("%-14s C %7.1f us/frame  C++ %7.1f us/frame, decoding C %6.1f C++ %6.1f\n", names[k], tc * 1e6 / 200, to * 1e6 / 200, dtc * 1e6 / 200, dto * 1e6 / 200);
	}
	static float in[AX_SAMPLES_MAX * 6];
	static uint32_t out[AX_SAMPLES_MAX * 6];
	for (int i = 0; i < AX_SAMPLES_MAX * 6; i++)
		in[i] = (float)(int32_t)(rnd() % 0x2000000 - 0x1000000);
	double tc = 1e30, to = 1e30;
	for (int rep = 0; rep < 5; rep++)
	{
		uint16_t vol = 0x8000;
		auto t0 = std::chrono::steady_clock::now();
		for (int f = 0; f < 20000; f++)
		{
			axd_merge_bus(in, out, AX_SAMPLES_MAX * 6, &vol, 0);
			axd_aux_store(in, out, AX_SAMPLES_MAX * 6);
			axd_aux_mix(out, in, AX_SAMPLES_MAX * 6, 0);
		}
		auto t1 = std::chrono::steady_clock::now();
		for (int f = 0; f < 20000; f++)
		{
			oracle_merge_bus(in, out, AX_SAMPLES_MAX * 6, &vol, 0);
			oracle_aux_store(in, out, AX_SAMPLES_MAX * 6);
			oracle_aux_mix(out, in, AX_SAMPLES_MAX * 6, 0);
		}
		auto t2 = std::chrono::steady_clock::now();
		double c = std::chrono::duration<double>(t1 - t0).count();
		double o = std::chrono::duration<double>(t2 - t1).count();
		tc = c < tc ? c : tc;
		to = o < to ? o : to;
	}
	printf("%-14s C %7.2f us/frame  C++ %7.2f us/frame\n", "bus merge+aux", tc * 1e6 / 20000, to * 1e6 / 20000);
}

int main(int argc, char** argv)
{
	for (uint32_t i = 0; i < MEM; i++)
		s_mem[i] = (uint8_t)rnd();
	oracle_set_memory(s_mem);
	s_tv_o = oracle_tv();
	s_drc_o = oracle_drc();
	if (argc > 1 && !strcmp(argv[1], "bench"))
	{
		bench();
		return 0;
	}
	test_voices(60000);
	test_pcm8_none(5000);
	test_merge(3000);
	test_hardening();
	printf("ax_dsp: %d checks, %d failures\n", s_checks, s_fail);
	return s_fail ? 1 : 0;
}
