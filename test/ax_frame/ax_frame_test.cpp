// ax_frame.c (AX's voice sync, final mix copies, upsampling and device
// remix) against the C++ it replaces (oracle_wrap.cpp)
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <stdlib.h>
#include <math.h>

#include "Cafe/OS/libs/snd_core/ax_frame.h"
#include "oracle.h"

static int s_fail;
static int s_checks;

#define CHECK(c, ...) do { s_checks++; if (!(c)) { s_fail++; if (s_fail < 40) { printf("FAIL %s:%d ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } } while (0)

static uint32_t s_rng = 0x5EEDF00D;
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

static const int N = 4;
static const uint32_t VPB = 0x58, VOICE = 0x2C0;
// guest memory: the C's voices and table, then the C++'s
static uint8_t s_mem[0x80000];
static const uint32_t VPB_C = 0x1000, VPB_O = 0x2000;
static const uint32_t IN_C = 0x10000, SH_C = 0x20000, IN_O = 0x30000, SH_O = 0x40000;
static const uint32_t TAB_C = 0x50000, TAB_O = 0x51000, OUT_AT = 0x52000;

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

static float get_f(const uint32_t* p)
{
	uint32_t b = get32((const uint8_t*)p);
	float f;
	memcpy(&f, &b, 4);
	return f;
}

static void put_f(uint32_t* p, float f)
{
	uint32_t b;
	memcpy(&b, &f, 4);
	put32((uint8_t*)p, b);
}

// the voices: the C's and the C++'s the same but for where their next voice
// pointers point (each its own array)
static void make_voices(void)
{
	for (int v = 0; v < N; v++)
	{
		uint8_t* vpb = s_mem + VPB_C + v * VPB;
		for (uint32_t i = 0; i < VPB; i++)
			vpb[i] = (uint8_t)rnd();
		put32(vpb, v);
		uint32_t sync;
		switch (rnd() % 4)
		{
		case 0: sync = 0; break;
		case 1: sync = rnd(); break;
		case 2: sync = 1u << (rnd() % 24); break;
		default: sync = rnd() & rnd(); break;
		}
		put32(vpb + 0x28, sync);
		for (uint32_t i = 0; i < VOICE; i++)
		{
			s_mem[IN_C + v * VOICE + i] = (uint8_t)rnd();
			s_mem[SH_C + v * VOICE + i] = (uint8_t)rnd();
		}
		put16(s_mem + IN_C + v * VOICE + 0x2A0, v);
		put16(s_mem + SH_C + v * VOICE + 0x2A0, v);
	}
	memcpy(s_mem + VPB_O, s_mem + VPB_C, N * VPB);
	memcpy(s_mem + IN_O, s_mem + IN_C, N * VOICE);
	memcpy(s_mem + SH_O, s_mem + SH_C, N * VOICE);
	for (int v = 0; v < N; v++)
	{
		int next = (int)(rnd() % (N + 1)) - 1;
		put32(s_mem + IN_C + v * VOICE + 0x2AC, next < 0 ? 0 : IN_C + next * VOICE);
		put32(s_mem + IN_O + v * VOICE + 0x2AC, next < 0 ? 0 : IN_O + next * VOICE);
		put32(s_mem + SH_C + v * VOICE + 0x2AC, 0);
		put32(s_mem + SH_O + v * VOICE + 0x2AC, 0);
	}
}

// the C as ax_ist.cpp calls it, the shadow's next voice the shadow of the
// voice's
static void sync_c(int v, int prot)
{
	uint8_t* vpb = s_mem + VPB_C + v * VPB;
	uint8_t* in = s_mem + IN_C + v * VOICE;
	uint8_t* sh = s_mem + SH_C + v * VOICE;
	uint32_t next = get32(in + 0x2AC);
	if (next)
		put32(sh + 0x2AC, SH_C + get16(s_mem + next + 0x2A0) * VOICE);
	else
		put32(sh + 0x2AC, 0);
	axf_sync_voice(vpb, in, sh, prot);
}

// an array with its next voice pointers taken relative to its own base
static void relative(uint8_t* out, uint32_t at, uint32_t base)
{
	memcpy(out, s_mem + at, N * VOICE);
	for (int v = 0; v < N; v++)
	{
		uint32_t p = get32(out + v * VOICE + 0x2AC);
		put32(out + v * VOICE + 0x2AC, p ? p - base + 1 : 0);
	}
}

static bool voices_same(void)
{
	static uint8_t a[N * 0x2C0], b[N * 0x2C0];
	if (memcmp(s_mem + VPB_C, s_mem + VPB_O, N * VPB))
		return false;
	relative(a, IN_C, IN_C);
	relative(b, IN_O, IN_O);
	if (memcmp(a, b, sizeof(a)))
		return false;
	relative(a, SH_C, SH_C);
	relative(b, SH_O, SH_O);
	return memcmp(a, b, sizeof(a)) == 0;
}

static void test_sync(int rounds)
{
	for (int r = 0; r < rounds; r++)
	{
		if (r % 16 == 0)
			make_voices();
		int v = (int)(rnd() % N);
		int prot = (rnd() % 4) == 0;
		sync_c(v, prot);
		oracle_sync_voice(s_mem + VPB_O + v * VPB, prot);
		if (!voices_same())
		{
			CHECK(false, "round %d voice %d sync %08x protected %d", r, v, get32(s_mem + VPB_O + v * VPB + 0x28), prot);
			make_voices();
		}
		else
			s_checks++;
		// the game's calls between frames: new flags
		put32(s_mem + VPB_C + v * VPB + 0x28, rnd() & rnd());
		memcpy(s_mem + VPB_O + v * VPB + 0x28, s_mem + VPB_C + v * VPB + 0x28, 4);
	}
}

// what the C++ asked of a remix matrix's channels, where it did not trap
static bool get_checked(uint32_t device, uint32_t in, uint32_t out)
{
	if (device == 0)
		return in <= 6 && (out == 2 || out == 6);
	if (device == 1)
		return in <= 4 && (out == 1 || out == 2);
	return device > 2;
}

static void test_remix_table(int rounds)
{
	memset(s_mem + TAB_C, 0, 12 * 36);
	memset(s_mem + TAB_O, 0, 12 * 36);
	for (int r = 0; r < rounds; r++)
	{
		if (rnd() % 200 == 0)
		{
			memset(s_mem + TAB_C, 0, 12 * 36);
			memset(s_mem + TAB_O, 0, 12 * 36);
		}
		int32_t device = (int32_t)(rnd() % 5) - 1;
		uint32_t in = rnd() % 8, out = rnd() % 8;
		uint32_t matrix = (rnd() & 7) ? 0x60000 + (rnd() % 64) * 0x100 : 0;
		if (rnd() & 1)
		{
			oracle_setup(s_mem, s_mem + IN_O, s_mem + SH_O, s_mem + TAB_C);
			int32_t rc = axf_remix_set(s_mem + TAB_C, device, in, out, matrix);
			oracle_setup(s_mem, s_mem + IN_O, s_mem + SH_O, s_mem + TAB_O);
			int32_t ro = oracle_remix_set(device, in, out, matrix);
			CHECK(rc == ro, "round %d set %d %u %u: %d %d", r, device, in, out, rc, ro);
		}
		else
		{
			uint32_t found = 0xDEADBEEF;
			int32_t rc = axf_remix_get(s_mem + TAB_C, device, in, out, &found);
			if (!get_checked((uint32_t)device, in, out))
			{
				// the C refuses channels the set refuses and finds the rest
				CHECK(rc == (device < 0 || device > 1 ? -1 : (in > (device ? 4u : 6u) ? -7 : (out != 1 && out != 2 && out != (device ? 4u : 6u) ? -8 : rc))), "round %d get %d %u %u: %d", r, device, in, out, rc);
				continue;
			}
			put32(s_mem + OUT_AT, 0xDEADBEEF);
			oracle_setup(s_mem, s_mem + IN_O, s_mem + SH_O, s_mem + TAB_O);
			int32_t ro = oracle_remix_get((uint32_t)device, in, out, OUT_AT);
			CHECK(rc == ro && (rc != 0 || found == get32(s_mem + OUT_AT)), "round %d get %d %u %u: %d %d %08x %08x", r, device, in, out, rc, ro, found, get32(s_mem + OUT_AT));
		}
		CHECK(memcmp(s_mem + TAB_C, s_mem + TAB_O, 12 * 36) == 0, "round %d table", r);
		// the find, as the old HandleDeviceRemix looked for the TV's and
		// (with the DRC's own matrix, where it looked at the TV's) the DRC's
		for (int d = 0; d < 2; d++)
		{
			uint32_t fi = rnd() % 8, fo = rnd() % 8, want = 0;
			for (int i = 0; i < 12; i++)
			{
				const uint8_t* e = s_mem + TAB_C + i * 36 + d * 12;
				if (get32(e) == fi && get32(e + 4) == fo && get32(e + 8) != 0)
				{
					want = get32(e + 8);
					break;
				}
			}
			CHECK(axf_remix_find(s_mem + TAB_C, d, fi, fo) == want, "find");
		}
	}
	CHECK(axf_remix_find(s_mem + TAB_C, 3, 2, 2) == 0 && axf_remix_find(s_mem + TAB_C, -1, 2, 2) == 0, "find device");
}

static int32_t sample(bool bounded)
{
	if (bounded)
		return (int32_t)(rnd() % 0x80000000u) - 0x40000000;
	return (int32_t)rnd();
}

static void test_samples(int rounds)
{
	static uint32_t in[1152], oc[1728], oo[1728];
	for (int r = 0; r < rounds; r++)
	{
		bool bounded = !s_x86 || (rnd() & 1);
		int channels = 1 + rnd() % 6;
		static const int32_t counts[] = { 96, 144, 2, 64 };
		int32_t count = counts[rnd() % 4];
		int shift = rnd() & 1;
		for (int i = 0; i < count * channels; i++)
			put32((uint8_t*)&in[i], (uint32_t)sample(bounded));
		int32_t hc[6], ho[6];
		for (int c = 0; c < 6; c++)
			hc[c] = ho[c] = sample(bounded);
		memset(oc, 0xA5, sizeof(oc));
		memset(oo, 0xA5, sizeof(oo));
		int32_t rc = axf_upsample(in, oc, hc, count, shift, channels);
		int32_t ro = oracle_upsample(in, oo, ho, count, shift, channels);
		CHECK(rc == ro && !memcmp(oc, oo, sizeof(oc)) && !memcmp(hc, ho, sizeof(hc)), "round %d upsample %d x %d shift %d", r, count, channels, shift);

		int32_t n = 1 + rnd() % 1152;
		memset(oc, 0xA5, sizeof(oc));
		memset(oo, 0xA5, sizeof(oo));
		axf_transfer(in, oc, n, shift);
		oracle_transfer(in, oo, n, shift);
		CHECK(!memcmp(oc, oo, sizeof(oc)), "round %d transfer %d", r, n);
	}
	// a transfer in place
	for (int i = 0; i < 64; i++)
		put32((uint8_t*)&in[i], (uint32_t)(i - 32) << 12);
	axf_transfer(in, in, 64, 1);
	CHECK((int32_t)get32((uint8_t*)&in[0]) == -32 << 4 && (int32_t)get32((uint8_t*)&in[63]) == 31 << 4, "in place");
}

static void test_remix(int rounds)
{
	static uint32_t sc[6 * 144], so[6 * 144], mtx[36];
	for (int r = 0; r < rounds; r++)
	{
		bool bounded = !s_x86 || (rnd() & 1);
		int32_t in = rnd() % 7, out = rnd() % 7, count = 1 + rnd() % 144;
		for (int i = 0; i < 36; i++)
			put_f(&mtx[i], bounded ? (float)((int32_t)(rnd() % 2001) - 1000) / 1000.0f : (float)(int32_t)rnd() / 1e6f);
		if (!bounded && rnd() % 8 == 0)
			put_f(&mtx[rnd() % 36], NAN);
		for (int i = 0; i < 6 * 144; i++)
			put32((uint8_t*)&sc[i], bounded ? (uint32_t)((int32_t)(rnd() % 0x2000000) - 0x1000000) : rnd());
		memcpy(so, sc, sizeof(sc));
		axf_remix(sc, mtx, in, out, count);
		oracle_remix(so, mtx, in, out, count);
		CHECK(!memcmp(sc, so, sizeof(sc)), "round %d remix %d to %d x %d", r, in, out, count);
	}
	// more than six channels either way is left as it is
	for (int i = 0; i < 6 * 144; i++)
		put32((uint8_t*)&sc[i], i);
	memcpy(so, sc, sizeof(sc));
	axf_remix(sc, mtx, 7, 2, 144);
	axf_remix(sc, mtx, 2, 8, 144);
	axf_remix(sc, mtx, -1, 2, 144);
	CHECK(!memcmp(sc, so, sizeof(sc)), "past six channels");
	(void)get_f;
}

int main()
{
	for (size_t i = 0; i < sizeof(s_mem); i++)
		s_mem[i] = (uint8_t)rnd();
	oracle_setup(s_mem, s_mem + IN_O, s_mem + SH_O, s_mem + TAB_O);
	test_sync(200000);
	test_remix_table(100000);
	test_samples(20000);
	test_remix(20000);
	printf("ax_frame: %d checks, %d failures\n", s_checks, s_fail);
	return s_fail ? 1 : 0;
}
