// The G.721 codec (src/Cafe/OS/libs/nsyshid/g721/g721.c, C89) and the Xbox
// 360 Skylander portal's framing over it (sky_x360.c):
//  - the codec against itself as it was (oracle_g721.cpp): every code and
//    every decoded sample the same over silence, full-scale tones, square
//    waves, noise and steps, encoded and decoded, the state carried on and
//    started over;
//  - a frame of PCM: the audio header, two codes a byte with the first
//    sample's low, as the old loop made them; a part pair left out; a
//    buffer too small refused;
//  - a report behind the data header, and refused where it does not fit.
#include <cmath>
#include <cstdio>
#include <cstring>
#include <random>

extern "C" {
#include "Cafe/OS/libs/nsyshid/sky_x360.h"
}
#include "oracle_api.h"

static int s_failures;
#define CHECK(x) do { if (!(x)) { std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #x); s_failures++; } } while (0)

static int Signal(int kind, int n, std::mt19937& rng)
{
	switch (kind)
	{
	case 0: return 0;
	case 1: return (int)(32767.0 * std::sin(n * 0.05));
	case 2: return (int)(20000.0 * std::sin(n * 0.7) + 9000.0 * std::sin(n * 0.013));
	case 3: return (n / 37) % 2 ? 32767 : -32768;
	case 4: return (int)(rng() % 65536) - 32768;
	default: return (n % 500 < 250) ? (n * 13 % 4000) : -12000;
	}
}

int main()
{
	std::mt19937 rng(721);
	unsigned long samples = 0, differing = 0;
	for (int kind = 0; kind < 6; kind++)
	{
		g72x_state now, nowDec;
		g72x_init_state(&now);
		g72x_init_state(&nowDec);
		oracle_reset(0);
		oracle_reset(1);
		for (int n = 0; n < 200000; n++)
		{
			const int s = Signal(kind, n, rng);
			const int a = g721_encoder(s, &now), b = oracle_encode(0, s);
			const int c = g721_decoder(a, &nowDec), d = oracle_decode(1, b);
			samples++;
			if (a != b || c != d)
			{
				if (differing++ < 8)
					std::printf("FAIL: signal %d sample %d: code %d, was %d; decoded %d, was %d\n", kind, n, a, b, c, d);
			}
			// started over now and then, as the portal's speaker is
			if (n % 50000 == 49999)
			{
				g72x_init_state(&now);
				oracle_reset(0);
			}
		}
	}
	CHECK(differing == 0);
	std::printf("g721: %lu samples encoded and decoded, %lu differing from the codec as it was\n", samples, differing);

	// a frame of audio: as the old loop made it
	{
		uint8_t pcm[64 + 3], out[2 + 16];
		g72x_state st, other;
		for (unsigned i = 0; i < sizeof(pcm); i++)
			pcm[i] = (uint8_t)(rng() & 0xFF);
		g72x_init_state(&st);
		oracle_reset(2);
		CHECK(sky_x360_frame_audio(&st, pcm, sizeof(pcm), out, sizeof(out)) == 18);
		CHECK(out[0] == 0x0B && out[1] == 0x17);
		for (unsigned i = 0; i < 16; i++)
		{
			const int16_t s1 = (int16_t)((pcm[i * 4 + 1] << 8) | pcm[i * 4]);
			const int16_t s2 = (int16_t)((pcm[i * 4 + 3] << 8) | pcm[i * 4 + 2]);
			const uint8_t e1 = oracle_encode(2, s1) & 0x0F, e2 = oracle_encode(2, s2) & 0x0F;
			CHECK(out[2 + i] == ((e2 << 4) | e1));
		}
		g72x_init_state(&other);
		CHECK(sky_x360_frame_audio(&other, pcm, sizeof(pcm), out, sizeof(out) - 1) == 0);
		CHECK(sky_x360_frame_audio(&other, pcm, 3, out, sizeof(out)) == 2);
	}
	// a report
	{
		const uint8_t report[5] = { 'M', 1, 2, 3, 4 };
		uint8_t out[8];
		CHECK(sky_x360_frame_data(report, sizeof(report), out, sizeof(out)) == 7);
		CHECK(out[0] == 0x0B && out[1] == 0x14 && std::memcmp(out + 2, report, 5) == 0);
		CHECK(sky_x360_frame_data(report, sizeof(report), out, 6) == 0);
		CHECK(sky_x360_frame_data(nullptr, 0, out, 2) == 2);
	}
	if (s_failures)
	{
		std::printf("g721_test: %d failure(s)\n", s_failures);
		return 1;
	}
	std::printf("g721_test: all passed\n");
	return 0;
}
