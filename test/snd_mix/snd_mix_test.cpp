// snd_mix.c (snd_user's MIX library) against the C++ it replaces
// (oracle_wrap.cpp), through the calls as snd_user.cpp makes them, to the
// same channels and the same AX calls
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <stdlib.h>
#include <string>

#include "Cafe/OS/libs/snd_user/snd_mix.h"
#include "oracle.h"

static int s_fail;
static int s_checks;

#define CHECK(c, ...) do { s_checks++; if (!(c)) { s_fail++; if (s_fail < 40) { printf("FAIL %s:%d ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } } while (0)

static uint32_t s_rng = 0x5EED1357;
static uint32_t rnd(void)
{
	s_rng ^= s_rng << 13;
	s_rng ^= s_rng >> 17;
	s_rng ^= s_rng << 5;
	return s_rng;
}

static uint8_t s_mem[0x10000];
static const int N = 5;
static const uint32_t VPB_AT = 0x1000;
static uint32_t s_samples = 96;
static std::string s_log;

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

static uint32_t get32(const uint8_t* p)
{
	return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
}

static void record(const char* what, uint32_t voice, const uint8_t* data, size_t n)
{
	char b[16];
	s_log += what;
	snprintf(b, sizeof(b), " %08x", voice);
	s_log += b;
	for (size_t i = 0; i < n; i++)
	{
		snprintf(b, sizeof(b), " %02x", data[i]);
		s_log += b;
	}
	s_log += "\n";
}

// the calls as snd_user.cpp makes them of the C
static mix_channel_t* check_voice(uint32_t voice)
{
	uint32_t index = get32(s_mem + voice);
	return index < MIX_VOICES ? &mix_state()->channel[index] : NULL;
}

static void update_tv(mix_channel_t* ch)
{
	uint8_t mix[96];
	if (mix_update_tv(ch, (int32_t)s_samples, mix))
		record("mix", ch->voice, mix, 96);
}

static void c_call(int op, uint32_t voice, const int32_t* a, const uint8_t* control)
{
	mix_state_t* st = mix_state();
	mix_channel_t* ch = op == 0 || op == 1 || op == 2 || op == 8 ? NULL : check_voice(voice);
	if (op != 0 && op != 1 && op != 2 && op != 8 && !ch)
		return;
	switch (op)
	{
	case 0: mix_init(); break;
	case 1: mix_set_sound_mode((uint32_t)a[0]); break;
	case 2:
	{
		int changed = mix_set_device_sound_mode((uint32_t)a[0], (uint32_t)a[1]);
		if (!(changed & (MIX_SET_TV | MIX_SET_DRC)))
			break;
		for (int i = 0; i < st->max_voices; i++)
			if (st->channel[i].voice)
				mix_apply_sound_mode(&st->channel[i], changed);
		break;
	}
	case 3:
		mix_init_channel(ch, voice, (uint32_t)a[0], (int16_t)a[1], (int16_t)a[2], (int16_t)a[3], (int16_t)a[4], (int16_t)a[5], (int16_t)a[6], (int16_t)a[7]);
		update_tv(ch);
		break;
	case 4: ch->voice = 0; break;
	case 5: mix_assign(ch, voice); break;
	case 6: mix_drc_init(ch, (uint32_t)a[0], (int16_t)a[1], (int16_t)a[2], (int16_t)a[3]); break;
	case 7: mix_set_input(ch, (int16_t)a[0]); break;
	case 8:
		if (!st->initialized)
			break;
		for (int i = 0; i < st->max_voices; i++)
		{
			mix_channel_t* c = &st->channel[i];
			if (!c->voice)
				continue;
			uint8_t ve[4];
			if (mix_update_ve(c, (int32_t)s_samples, ve))
				record("ve", c->voice, ve, 4);
			update_tv(c);
		}
		break;
	case 9:
		if (mix_init_device(ch, voice, (uint32_t)a[0], (uint32_t)a[1], control, (uint32_t)a[2]) == 1)
			update_tv(ch);
		break;
	case 10: mix_init_input(ch, (uint16_t)a[0], (uint32_t)a[1]); break;
	case 11: mix_set(ch, (uint32_t)a[0], (uint32_t)a[1], MIX_FADER, 0, (int16_t)a[2]); break;
	case 12: mix_set(ch, (uint32_t)a[0], (uint32_t)a[1], MIX_PAN, 0, (int16_t)a[2]); break;
	case 13: mix_set(ch, (uint32_t)a[0], (uint32_t)a[1], MIX_SPAN, 0, (int16_t)a[2]); break;
	case 14: mix_set(ch, (uint32_t)a[0], (uint32_t)a[1], MIX_LFE, 0, (int16_t)a[2]); break;
	case 15: mix_set(ch, (uint32_t)a[0], (uint32_t)a[1], MIX_AUX, (uint32_t)a[3], (int16_t)a[2]); break;
	}
}

// dB tenths about where the tables are
static int32_t any_db(void)
{
	switch (rnd() % 4)
	{
	case 0: return -960;
	case 1: return (int32_t)(rnd() % 200) - 100;
	case 2: return (int32_t)(rnd() % 1100) - 1000;
	default: return 0;
	}
}

static int32_t any_pan(void)
{
	switch (rnd() % 4)
	{
	case 0: return 64;
	case 1: return 0;
	case 2: return 127;
	default: return (int32_t)(rnd() % 128);
	}
}

static void test_calls(int rounds)
{
	for (int v = 0; v < N; v++)
	{
		for (int i = 0; i < 0x58; i++)
			s_mem[VPB_AT + v * 0x58 + i] = (uint8_t)rnd();
		put32(s_mem + VPB_AT + v * 0x58, v * 19);
	}
	for (int r = 0; r < rounds; r++)
	{
		int op = (int)(rnd() % 16);
		if (r < 20 && rnd() % 4 == 0)
			op = 0;
		if (rnd() % 500 == 0)
		{
			s_samples = (rnd() & 1) ? 144 : 96;
			oracle_setup(s_mem, s_samples);
		}
		uint32_t voice = VPB_AT + (rnd() % N) * 0x58;
		int32_t a[8];
		uint8_t control[14];
		for (int i = 0; i < 14; i += 2)
			put16(control + i, (uint32_t)(i == 6 || i == 8 ? any_pan() : any_db()));
		switch (op)
		{
		case 1: a[0] = (int32_t)(rnd() % 7); break;
		case 2: a[0] = (int32_t)(rnd() % 4); a[1] = (int32_t)(rnd() % 7); break;
		case 3:
			a[0] = (int32_t)(rnd() & (0x4000000Fu | (rnd() & 0xFFFF0)));
			a[1] = any_db(); a[2] = any_db(); a[3] = any_db(); a[4] = any_db();
			a[5] = any_pan(); a[6] = any_pan(); a[7] = any_db();
			break;
		case 6: a[0] = (int32_t)rnd(); a[1] = any_db(); a[2] = any_pan(); a[3] = any_db(); break;
		case 7: a[0] = any_db(); break;
		case 9:
			a[0] = (int32_t)(rnd() % 4);
			a[1] = a[0] == 0 ? 0 : (int32_t)(rnd() % (a[0] == 1 ? 2 : 4));
			a[2] = (int32_t)rnd();
			break;
		case 10: a[0] = any_db(); a[1] = (int32_t)rnd(); break;
		case 11: case 12: case 13: case 14: case 15:
			a[0] = (int32_t)(rnd() % 3);
			a[1] = a[0] == 0 ? 0 : (int32_t)(rnd() % (a[0] == 1 ? 2 : 4));
			a[2] = (op == 12 || op == 13) ? any_pan() : any_db();
			a[3] = (int32_t)(rnd() % 3);
			break;
		}
		c_call(op, voice, a, control);
		oracle_call(op, voice, a, control);
		std::string lc = s_log, lo = oracle_take();
		s_log.clear();
		CHECK(lc == lo, "round %d op %d calls\nC:\n%sC++:\n%s", r, op, lc.c_str(), lo.c_str());
		int d = oracle_compare(mix_state());
		CHECK(d == -1, "round %d op %d: channel %d differs", r, op, d);
		if (d != -1 || lc != lo)
			break;
	}
}

// what the C does that the C++ did not
static void test_hardening(void)
{
	mix_channel_t ch;
	memset(&ch, 0, sizeof(ch));
	mix_reset(&ch);
	// a pan or span past 0 to 127 is its end
	int16_t a[6], b[6];
	for (uint32_t m = 0; m < 5; m++)
	{
		mix_state()->tv_sound = m;
		ch.tv_control.pan = 500;
		ch.tv_control.span = -3;
		mix_pan(&ch.tv_control, MIX_DEV_TV, a);
		ch.tv_control.pan = 127;
		ch.tv_control.span = 0;
		mix_pan(&ch.tv_control, MIX_DEV_TV, b);
		CHECK(!memcmp(a, b, sizeof(a)), "pan clamp mode %u", m);
	}
	// devices and indices there are none of
	CHECK(mix_set(&ch, 0, 1, MIX_FADER, 0, 5) == -1 && mix_set(&ch, 1, 2, MIX_PAN, 0, 5) == -1 && mix_set(&ch, 2, 4, MIX_SPAN, 0, 5) == -1 && mix_set(&ch, 3, 0, MIX_FADER, 0, 5) == -1, "set device");
	CHECK(mix_set(&ch, 0, 0, MIX_AUX, 3, 5) == -1 && mix_set(&ch, 0, 0, 9, 0, 5) == -1, "set aux");
	CHECK(mix_set(&ch, 1, 0, MIX_LFE, 0, 5) == -2 && mix_set(&ch, 0, 0, MIX_LFE, 0, 5) == 1 && mix_set(&ch, 0, 0, MIX_LFE, 0, 5) == 0, "lfe");
	uint8_t control[14] = { 0 };
	CHECK(mix_init_device(&ch, 0x1234, 1, 2, control, 0) == -1 && mix_init_device(&ch, 0x1234, 2, 4, control, 0) == -1 && mix_init_device(&ch, 0x1234, 3, 0, control, 0) == -1 && ch.voice == 0x1234, "init device");
	// a ramp from nothing to the most rises
	memset(&ch, 0, sizeof(ch));
	mix_reset(&ch);
	ch.tv_volume[0][0].volume = 0;
	ch.tv_mode = 0x80000000u;
	ch.tv_volume[0][0].target = 0xFF64;
	uint8_t mix[96];
	ch.tv_mode = 0;
	ch.tv_volume[0][0].volume = 0;
	ch.tv_mode = 0x40000000u;
	mix_state()->tv_sound = MIX_STEREO;
	ch.tv_control.fader = 60;
	ch.tv_channels[0] = ch.tv_channels[4] = 0;
	CHECK(mix_update_tv(&ch, 96, mix) == 1 && (int16_t)((mix[2] << 8) | mix[3]) == 0xFF64 / 96, "ramp up %d", (int16_t)((mix[2] << 8) | mix[3]));
	// the envelope over a 48 kHz frame's 144 samples
	ch.update_mode = 0x10000000u;
	ch.input_level = 0;
	ch.volume.volume = 0;
	uint8_t ve[4];
	CHECK(mix_update_ve(&ch, 144, ve) == 1 && (int16_t)((ve[2] << 8) | ve[3]) == 0x8000 / 144, "ve 144");
	CHECK(mix_translate(-904) == 0 && mix_translate(-903) == 1 && mix_translate(0) == 0x8000 - 1 && mix_translate(59) == 0xFC78 && mix_translate(60) == 0xFF64, "translate %x", mix_translate(0));
}

int main()
{
	for (size_t i = 0; i < sizeof(s_mem); i++)
		s_mem[i] = (uint8_t)rnd();
	oracle_setup(s_mem, s_samples);
	test_calls(150000);
	test_hardening();
	printf("snd_mix: %d checks, %d failures\n", s_checks, s_fail);
	return s_fail ? 1 : 0;
}
