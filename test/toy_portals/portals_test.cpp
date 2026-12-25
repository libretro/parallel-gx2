// The emulated toy portals in C (portal_infinity.c, portal_dimensions.c,
// portal_skylander.c) against their engines as they were in C++
// (oracle_portals.cpp): random command streams over random figures, every
// answer and the state after each command compared; then the C units
// through the real hid_portal queue, and the descriptor they share.
#include "oracle_portals.cpp"

#include <cstdio>

#include "Cafe/OS/libs/nsyshid/portal_dimensions.h"
#include "Cafe/OS/libs/nsyshid/portal_infinity.h"
#include "Cafe/OS/libs/nsyshid/portal_skylander.h"

static int failures;
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s:%d: CHECK(%s)\n", __FILE__, __LINE__, #x); failures++; } } while (0)

static uint32_t rng_state = 0x2545F491u;
static uint32_t rnd()
{
	rng_state ^= rng_state << 13;
	rng_state ^= rng_state >> 17;
	rng_state ^= rng_state << 5;
	return rng_state;
}

static void rnd_fill(uint8* p, unsigned n)
{
	for (unsigned i = 0; i < n; i++)
		p[i] = (uint8)rnd();
}

// a length a title may send: mostly whole reports, at times cut short
static unsigned rnd_len()
{
	switch (rnd() % 4)
	{
	case 0: return rnd() % 65;
	case 1: return 32;
	default: return 64;
	}
}

static int logged;
static void count_log(const char*, const char*, unsigned)
{
	logged++;
}

static unsigned long compared;

static void test_infinity(unsigned trials, unsigned commands)
{
	static const uint8 cmds[] = {0x80, 0x81, 0x83, 0x90, 0x92, 0x93, 0x95, 0x96,
								 0xA1, 0xA2, 0xA3, 0xB4, 0xB5};
	static oracle::InfinityUSB o;
	static portal_inf_state_t c;
	for (unsigned t = 0; t < trials; t++)
	{
		o.Start();
		portal_inf_reset(&c);
		for (unsigned i = 0; i < PORTAL_INF_FIGURES; i++)
		{
			if (rnd() % 2)
				continue;
			auto& f = o.m_figures[i];
			f.present = rnd() % 4 != 0;
			f.orderAdded = rnd() % 3 ? (uint8)(rnd() % 12) : (uint8)rnd();
			rnd_fill(f.data.data(), f.data.size());
			c.figures[i].present = f.present;
			c.figures[i].order = f.orderAdded;
			memcpy(c.figures[i].data, f.data.data(), f.data.size());
		}
		for (unsigned k = 0; k < commands; k++)
		{
			uint8 buf[64];
			uint8 reply[PORTAL_INF_REPLY];
			uint8 want[64];
			rnd_fill(buf, sizeof(buf));
			if (rnd() % 8)
				buf[2] = cmds[rnd() % sizeof(cmds)];
			if (rnd() % 2)
				buf[4] = (uint8)(rnd() % 12);
			if (rnd() % 2)
				buf[5] = (uint8)(rnd() % 6);
			const unsigned len = rnd_len();
			o.Submit(buf, len);
			portal_inf_command(&c, buf, len, reply);
			CHECK(oracle::hid_portal_try_read(&o.m_portal, want));
			CHECK(memcmp(reply, want, sizeof(reply)) == 0);
			for (unsigned i = sizeof(reply); i < sizeof(want); i++)
				CHECK(want[i] == 0);
			CHECK(c.rng[0] == o.m_randomA && c.rng[1] == o.m_randomB
				  && c.rng[2] == o.m_randomC && c.rng[3] == o.m_randomD);
			for (unsigned i = 0; i < PORTAL_INF_FIGURES; i++)
				CHECK(memcmp(c.figures[i].data, o.m_figures[i].data.data(), PORTAL_INF_FIGURE_SIZE) == 0);
			compared++;
		}
		o.Stop();
	}
}

static void test_dimensions(unsigned trials, unsigned commands)
{
	static const uint8 cmds[] = {0xB0, 0xB1, 0xB3, 0xC0, 0xC1, 0xC2, 0xC3, 0xC4,
								 0xC6, 0xC7, 0xC8, 0xD2, 0xD3, 0xD4, 0xD0, 0xE1,
								 0xE5, 0xFF};
	static oracle::DimensionsUSB o;
	static portal_dim_state_t c;
	for (unsigned t = 0; t < trials; t++)
	{
		o.Start();
		portal_dim_reset(&c);
		for (unsigned i = 0; i < PORTAL_DIM_FIGURES; i++)
		{
			if (rnd() % 2)
				continue;
			auto& f = o.m_figures[i];
			f.index = rnd() % 4 ? (uint8)i : 255;
			f.id = rnd();
			rnd_fill(f.data.data(), f.data.size());
			c.figures[i].index = f.index;
			c.figures[i].id = f.id;
			memcpy(c.figures[i].data, f.data.data(), f.data.size());
		}
		for (unsigned k = 0; k < commands; k++)
		{
			uint8 buf[64];
			uint8 reply[PORTAL_DIM_REPLY];
			uint8 want[64];
			rnd_fill(buf, sizeof(buf));
			if (rnd() % 8)
				buf[2] = cmds[rnd() % sizeof(cmds)];
			if (rnd() % 2)
				buf[4] = (uint8)(rnd() % 9);
			if (rnd() % 2)
				buf[5] = rnd() % 2 ? (uint8)36 : (uint8)(rnd() % 0x30);
			// a model asked for of a figure that may be there, enciphered
			if (buf[2] == 0xD4 && rnd() % 2)
			{
				std::array<uint8, 8> plain = {(uint8)(rnd() % 9), 0, 0, 0,
											  (uint8)rnd(), (uint8)rnd(), (uint8)rnd(), (uint8)rnd()};
				const std::array<uint8, 8> e = o.Encrypt(plain, std::nullopt);
				memcpy(buf + 4, e.data(), 8);
			}
			const unsigned len = rnd_len();
			o.Submit(buf, len);
			portal_dim_command(&c, buf, len, reply);
			CHECK(oracle::hid_portal_try_read(&o.m_portal, want));
			CHECK(memcmp(reply, want, sizeof(reply)) == 0);
			CHECK(c.rng[0] == o.m_randomA && c.rng[1] == o.m_randomB
				  && c.rng[2] == o.m_randomC && c.rng[3] == o.m_randomD);
			for (unsigned i = 0; i < PORTAL_DIM_FIGURES; i++)
				CHECK(memcmp(c.figures[i].data, o.m_figures[i].data.data(), sizeof(c.figures[i].data)) == 0
					  && c.figures[i].id == o.m_figures[i].id);
			compared++;
		}
		o.Stop();
	}
}

static void test_skylander(unsigned trials, unsigned commands)
{
	static const char cmds[] = "ACJLMQRSVW";
	static oracle::SkylanderUSB o;
	static portal_sky_state_t c;
	for (unsigned t = 0; t < trials; t++)
	{
		o.Start();
		portal_sky_reset(&c);
		for (unsigned i = 0; i < PORTAL_SKY_FIGURES; i++)
		{
			if (rnd() % 2)
				continue;
			auto& f = o.m_skylanders[i];
			f.status = (uint8)(rnd() % 4);
			rnd_fill(f.data.data(), f.data.size());
			c.figures[i].status = f.status;
			memcpy(c.figures[i].data, f.data.data(), f.data.size());
		}
		for (unsigned k = 0; k < commands; k++)
		{
			uint8 buf[64];
			uint8 reply[PORTAL_SKY_REPLY];
			uint8 want[64];
			rnd_fill(buf, sizeof(buf));
			if (rnd() % 8)
				buf[0] = (uint8)cmds[rnd() % (sizeof(cmds) - 1)];
			if (rnd() % 2)
				buf[1] = (uint8)(rnd() % 5);
			if (rnd() % 2)
				buf[2] = (uint8)(rnd() % 0x48);
			const unsigned len = rnd_len();
			o.Submit(buf, len);
			const bool has = portal_sky_command(&c, buf, len, reply);
			const bool had = oracle::hid_portal_try_read(&o.m_portal, want);
			CHECK(has == had);
			if (has && had)
				CHECK(memcmp(reply, want, sizeof(reply)) == 0);
			CHECK(portal_sky_status(&c) == (uint32)retro_atomic_load_acquire_int(&o.m_statusWord));
			CHECK(c.activated == o.m_activated);
			CHECK(c.leds[0][0] == o.m_colorRight.red && c.leds[0][1] == o.m_colorRight.green
				  && c.leds[0][2] == o.m_colorRight.blue);
			CHECK(c.leds[1][0] == o.m_colorLeft.red && c.leds[1][1] == o.m_colorLeft.green
				  && c.leds[1][2] == o.m_colorLeft.blue);
			CHECK(c.leds[2][0] == o.m_colorTrap.red && c.leds[2][1] == o.m_colorTrap.green
				  && c.leds[2][2] == o.m_colorTrap.blue);
			for (unsigned i = 0; i < PORTAL_SKY_FIGURES; i++)
				CHECK(memcmp(c.figures[i].data, o.m_skylanders[i].data.data(), sizeof(c.figures[i].data)) == 0);
			compared++;
		}
		o.Stop();
	}
}

// the C units through the real queue: each answer read as the engine gave
// it, a read once closed refused, and the Skylander portal's status reads
// in between as the old portal gave them
static void test_queued()
{
	static portal_inf_state_t ic;
	static portal_dim_state_t dc;
	static oracle::SkylanderUSB so;
	uint8 buf[64];
	uint8 got[64];
	uint8 want[64];

	portal_inf_start();
	portal_inf_reset(&ic);
	for (unsigned k = 0; k < 200; k++)
	{
		rnd_fill(buf, sizeof(buf));
		buf[2] = (uint8)(0x80 + rnd() % 0x40);
		portal_inf_submit(buf, 64);
		portal_inf_command(&ic, buf, 64, want);
		CHECK(portal_inf_read(got) && memcmp(got, want, PORTAL_INF_REPLY) == 0);
	}
	portal_inf_close();
	CHECK(!portal_inf_read(got));
	portal_inf_stop();

	portal_dim_start();
	portal_dim_reset(&dc);
	for (unsigned k = 0; k < 200; k++)
	{
		rnd_fill(buf, sizeof(buf));
		buf[2] = (uint8)(0xB0 + rnd() % 0x50);
		portal_dim_submit(buf, 32);
		portal_dim_command(&dc, buf, 32, want);
		CHECK(portal_dim_read(got) && memcmp(got, want, PORTAL_DIM_REPLY) == 0);
	}
	portal_dim_close();
	CHECK(!portal_dim_read(got));
	portal_dim_stop();

	portal_sky_start();
	so.Start();
	for (unsigned k = 0; k < 400; k++)
	{
		if (rnd() % 2)
		{
			rnd_fill(buf, sizeof(buf));
			buf[0] = (uint8) "AJMQRWCS"[rnd() % 8];
			buf[1] &= 0x13;
			portal_sky_submit(buf, 64);
			so.Submit(buf, 64);
		}
		const std::array<uint8, 64> w = so.GetStatus();
		portal_sky_read(got);
		CHECK(memcmp(got, w.data(), 64) == 0);
	}
	so.Stop();
	portal_sky_close();
	portal_sky_stop();
}

static void test_logged()
{
	uint8 buf[64] = {};
	uint8 reply[64];
	static portal_inf_state_t ic;
	static portal_dim_state_t dc;
	static portal_sky_state_t sc;
	portal_inf_reset(&ic);
	portal_dim_reset(&dc);
	portal_sky_reset(&sc);
	hid_portal_set_log(count_log);
	logged = 0;
	buf[2] = 0x7F;
	portal_inf_command(&ic, buf, 64, reply);
	buf[2] = 0xE1;
	portal_dim_command(&dc, buf, 64, reply);
	buf[0] = 'Z';
	portal_sky_command(&sc, buf, 64, reply);
	CHECK(logged == 3);
	buf[2] = 0x80;
	portal_inf_command(&ic, buf, 64, reply);
	CHECK(logged == 3);
	hid_portal_set_log(NULL);
}

// every byte of the descriptor set, its lengths adding up to its total, and
// both endpoints there: the Infinity base and Dimensions pad wrote their
// second endpoint a byte early, leaving its last byte unset
static void test_descriptor()
{
	uint8 d[HID_PORTAL_DESCRIPTOR + 1];
	memset(d, 0xEE, sizeof(d));
	hid_portal_descriptor(d);
	CHECK(d[HID_PORTAL_DESCRIPTOR] == 0xEE);
	CHECK(d[0] == 9 && d[1] == 2 && ((d[2] << 8) | d[3]) == HID_PORTAL_DESCRIPTOR);
	unsigned at = 0, n = 0;
	while (at < HID_PORTAL_DESCRIPTOR && d[at] != 0)
	{
		at += d[at];
		n++;
	}
	CHECK(at == HID_PORTAL_DESCRIPTOR && n == 5);
	CHECK(d[27] == 7 && d[28] == 5 && d[29] == 0x81 && d[30] == 3 && d[31] == 0 && d[32] == 0x40 && d[33] == 1);
	CHECK(d[34] == 7 && d[35] == 5 && d[36] == 0x02 && d[37] == 3 && d[38] == 0 && d[39] == 0x40 && d[40] == 1);
	for (unsigned i = 0; i < HID_PORTAL_DESCRIPTOR; i++)
		CHECK(d[i] != 0xEE);
}

int main()
{
	test_infinity(300, 400);
	test_dimensions(300, 400);
	test_skylander(300, 400);
	test_queued();
	test_logged();
	test_descriptor();
	printf("toy portals: %lu commands compared with the engines as they were\n", compared);
	if (failures)
	{
		printf("portals_test: %d failure(s)\n", failures);
		return 1;
	}
	printf("portals_test: all passed\n");
	return 0;
}
