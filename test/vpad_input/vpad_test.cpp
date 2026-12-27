// The GamePad's buttons in C (src/Cafe/OS/libs/vpad/vpad_input.c) against
// standalone Cemu's VPADController::VPADRead (oracle_wrap.cpp) over runs of
// random buttons, sticks (near the thresholds among them), repeat settings
// and times; the Wii Remote's and Pro Controller's (src/input/pad_buttons.c,
// as KPADRead has them) against the same with the sticks at rest, where
// the old WPADController's repeat came only within the delay and its flag
// read as a button let go; the repeat's seconds in milliseconds; and the
// touch panel's position on each resolution against the old one.
#include <stdio.h>
#include <string.h>
#include <string>

#include "oracle.h"
extern "C" {
#include "Cafe/OS/libs/vpad/vpad_input.h"
#include "input/pad_buttons.h"
}

static unsigned g_checks, g_fail;
static uint64_t g_rng = 0x1F83D9ABFB41BD6Bull;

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

static float axis()
{
	static const float near_[] = { -1.0f, -0.5f, -0.5000001f, -0.4999999f, -0.1f, -0.1000001f, -0.0999999f, 0.0f, 0.1f, 0.0999999f, 0.1000001f, 0.5f, 0.4999999f, 0.5000001f, 1.0f };
	if (rnd() % 2)
		return near_[rnd() % 15];
	return ((float)(int32_t)(rnd() % 2001) - 1000.0f) / 1000.0f;
}

static void buttons()
{
	for (unsigned run = 0; run < 400; run++)
	{
		vpad_buttons_t s;
		memset(&s, 0, sizeof(s));
		oracle_reset();
		int32_t delay = (int32_t)(rnd() % 600) - 50, pulse = rnd() % 3 ? (int32_t)(rnd() % 200) : 0;
		uint64_t now = 1000000 + rnd() % 1000;
		uint32_t held = 0;
		float lx = 0, ly = 0, rx = 0, ry = 0;
		for (unsigned t = 0; t < 2000; t++)
		{
			// a sample every few milliseconds, the buttons held a while
			now += (rnd() % 4 == 0) ? rnd() % 100 : 1000 + rnd() % 20000;
			if (rnd() % 8 == 0)
				held = rnd() % 3 ? (1u << (rnd() % 19)) | (rnd() % 2 ? 1u << (rnd() % 19) : 0) : 0;
			if (rnd() % 6 == 0)
			{
				lx = axis(); ly = axis(); rx = axis(); ry = axis();
			}
			if (rnd() % 500 == 0)
			{
				delay = (int32_t)(rnd() % 600);
				pulse = (int32_t)(rnd() % 200);
			}
			uint32_t ha, ta, ra;
			oracle_read(held, lx, ly, rx, ry, delay, pulse, now, &ha, &ta, &ra);
			vpad_sample_t b;
			vpad_buttons_step(&s, held, lx, ly, rx, ry, delay, pulse, now, &b);
			check(ha == b.hold && ta == b.trig && ra == b.release, "buttons", std::to_string(run) + ":" + std::to_string(t));
		}
	}
	// a press, a hold through the repeat, a release
	{
		vpad_buttons_t s;
		vpad_sample_t b;
		memset(&s, 0, sizeof(s));
		vpad_buttons_step(&s, 0x8000, 0, 0, 0, 0, 100, 50, 1000000, &b);
		check(b.hold == 0x8000 && b.trig == 0x8000 && b.release == 0, "press");
		vpad_buttons_step(&s, 0x8000, 0, 0, 0, 0, 100, 50, 1050000, &b);
		check(b.hold == 0x8000 && b.trig == 0, "held, no repeat yet");
		vpad_buttons_step(&s, 0x8000, 0, 0, 0, 0, 100, 50, 1100001, &b);
		check(b.hold == (0x8000 | VPAD_BTN_REPEAT) && b.trig == 0, "repeat");
		vpad_buttons_step(&s, 0x8000, 0, 0, 0, 0, 100, 50, 1150001, &b);
		check(b.hold == 0x8000, "no repeat a pulse to the microsecond after");
		vpad_buttons_step(&s, 0x8000, 0, 0, 0, 0, 100, 50, 1150002, &b);
		check(b.hold == (0x8000 | VPAD_BTN_REPEAT), "repeat past the pulse");
		vpad_buttons_step(&s, 0, 0, 0, 0, 0, 100, 50, 1200000, &b);
		check(b.hold == 0 && b.release == 0x8000, "release");
		vpad_buttons_step(&s, 0, -0.6f, 0.6f, 0.6f, -0.6f, 0, 0, 1300000, &b);
		check(b.hold == (VPAD_BTN_STICK_L_LEFT | VPAD_BTN_STICK_L_UP | VPAD_BTN_STICK_R_RIGHT | VPAD_BTN_STICK_R_DOWN) && b.trig == b.hold, "stick directions");
		vpad_buttons_step(&s, 0, -0.2f, 0.2f, 0.2f, -0.2f, 0, 0, 1310000, &b);
		check(b.hold == (VPAD_BTN_STICK_L_LEFT | VPAD_BTN_STICK_L_UP | VPAD_BTN_STICK_R_RIGHT | VPAD_BTN_STICK_R_DOWN) && b.trig == 0, "stick directions held");
		vpad_buttons_step(&s, 0, -0.05f, 0.2f, 0, 0, 0, 0, 1320000, &b);
		check(b.hold == VPAD_BTN_STICK_L_UP && b.release == (VPAD_BTN_STICK_L_LEFT | VPAD_BTN_STICK_R_RIGHT | VPAD_BTN_STICK_R_DOWN), "stick directions let go");
	}
}

// the Wii Remote's and Pro Controller's: the GamePad's with no sticks, and
// their own repeat flag
static void kpad()
{
	for (unsigned run = 0; run < 200; run++)
	{
		pad_buttons_t s;
		memset(&s, 0, sizeof(s));
		oracle_reset();
		int32_t delay = (int32_t)(rnd() % 600), pulse = rnd() % 3 ? (int32_t)(rnd() % 200) : 0;
		uint64_t now = 1000000;
		uint32_t held = 0;
		for (unsigned t = 0; t < 2000; t++)
		{
			now += (rnd() % 4 == 0) ? rnd() % 100 : 1000 + rnd() % 20000;
			if (rnd() % 8 == 0)
				held = rnd() % 3 ? (1u << (rnd() % 20)) : 0;
			uint32_t ha, ta, ra;
			oracle_read(held, 0, 0, 0, 0, delay, pulse, now, &ha, &ta, &ra);
			pad_sample_t b;
			pad_buttons_step(&s, held, 0x80000000u, delay, pulse, now, &b);
			check(ha == b.hold && ta == b.trig && ra == b.release, "kpad buttons", std::to_string(run) + ":" + std::to_string(t));
		}
	}
	// held past the delay: the repeat comes and goes, the button stays held
	// with nothing pressed or let go (the old one repeated only within the
	// delay, and took the flag for a button let go at the next read)
	{
		pad_buttons_t s;
		pad_sample_t b;
		memset(&s, 0, sizeof(s));
		pad_buttons_step(&s, 0x0800, 0x80000000u, 300, 100, 1000000, &b);
		check(b.hold == 0x0800 && b.trig == 0x0800, "kpad press");
		pad_buttons_step(&s, 0x0800, 0x80000000u, 300, 100, 1200000, &b);
		check(b.hold == 0x0800, "kpad none within the delay");
		pad_buttons_step(&s, 0x0800, 0x80000000u, 300, 100, 1300001, &b);
		check(b.hold == 0x80000800u && b.trig == 0 && b.release == 0, "kpad repeat past the delay");
		pad_buttons_step(&s, 0x0800, 0x80000000u, 300, 100, 1350000, &b);
		check(b.hold == 0x0800 && b.trig == 0 && b.release == 0, "kpad no release of the flag");
		pad_buttons_step(&s, 0x0800, 0x80000000u, 300, 100, 1400002, &b);
		check(b.hold == 0x80000800u && b.trig == 0, "kpad repeat every pulse");
		pad_buttons_step(&s, 0, 0x80000000u, 300, 100, 1500000, &b);
		check(b.hold == 0 && b.release == 0x0800, "kpad release");
	}
	// the guest's seconds in milliseconds
	check(pad_repeat_ms(0.5f) == 500 && pad_repeat_ms(0.0f) == 0 && pad_repeat_ms(-1.0f) == 0, "repeat ms");
	check(pad_repeat_ms(0.0333f) == 33 && pad_repeat_ms(1.0f) == 1000 && pad_repeat_ms(1e30f) == 2000000000, "repeat ms 2");
	check(pad_repeat_ms(0.0f / 0.0f) == 0, "repeat ms nan");
}

static void touch()
{
	static const int32_t res[3][2] = { { 1920, 1080 }, { 1280, 720 }, { 854, 480 } };
	for (int r = 0; r < 3; r++)
		for (int32_t x = -8; x < 4104; x += 3)
		{
			int32_t y = (x * 7) % 4096, ax, ay, bx, by;
			oracle_tp(x, y, res[r][0], res[r][1], &ax, &ay);
			vpad_tp_to_screen(x, y, res[r][0], res[r][1], &bx, &by);
			check(ax == bx && ay == by, "touch", std::to_string(x));
		}
}

int main()
{
	buttons();
	kpad();
	touch();
	printf("%u checks, %s\n", g_checks, g_fail ? "FAIL" : "PASS");
	return g_fail ? 1 : 0;
}
