// The guest's OSScreen drawing in C (os_screen.c) against the old C++
// (oracle_wrap.cpp): the font byte for byte, clears, pixels and text wholly
// on screen drawn into two buffers the same way, compared; then text and
// pixels partly or wholly off screen against a drawing of its own on a
// larger canvas, cut to the screen, with the bytes around the buffer
// checked untouched (the old code wrote past the buffer there, before it
// for a negative x, and through a null pointer with no buffer set).
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <vector>
#include <string>

extern "C" {
#include "Cafe/OS/libs/coreinit/os_screen.h"
#include <retro_endianness.h>
}
#include "oracle.h"

extern uint8_t* memory_base;

static unsigned failures;
static unsigned long long checks;

static uint64_t s_rng = 0x9E3779B97F4A7C15ull;
static uint32_t rnd()
{
	s_rng ^= s_rng << 13;
	s_rng ^= s_rng >> 7;
	s_rng ^= s_rng << 17;
	return (uint32_t)(s_rng >> 16);
}

#define CHECK(c, ...) do { checks++; if (!(c)) { if (failures++ < 20) { printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } } while (0)

static const uint32_t GUARD = 64 * 1024;

static std::string text(unsigned len)
{
	std::string s;
	for (unsigned i = 0; i < len; i++)
	{
		const unsigned k = rnd() % 20;
		s += k == 0 ? '\n' : k == 1 ? ' ' : k == 2 ? (char)(0x80 + rnd() % 0x80) : (char)('!' + rnd() % 94);
	}
	return s;
}

// the text's pixels on a canvas of margin about the screen, from the old font
static void reference(std::vector<uint32_t>& canvas, int32_t cw, int32_t margin, int32_t x, int32_t y, const std::string& s)
{
	const uint8_t* font = oracle_font();
	int64_t px = (int64_t)x * 16, py = (int64_t)y * 24;
	const int64_t left = px;
	for (char c : s)
	{
		if (c == '\n')
		{
			px = left;
			py += 24;
			continue;
		}
		const int idx = oracle_char_index(c);
		if (idx >= 0)
			for (int fy = 0; fy < 25; fy++)
				for (int fx = 0; fx < 14; fx++)
					if ((font[idx * 50 + fx / 8 + fy * 2] >> (7 - (fx & 7))) & 1)
					{
						const int64_t cx = px + fx + margin, cy = py + fy + margin;
						if (cx >= 0 && cx < cw && cy >= 0 && cy < (int64_t)canvas.size() / cw)
							canvas[(size_t)(cy * cw + cx)] = 0xFFFFFFFF;
					}
		px += 16;
	}
}

int main()
{
	// the font, as it was
	CHECK(oracle_font_size() == sizeof(os_screen_font) && memcmp(oracle_font(), os_screen_font, sizeof(os_screen_font)) == 0, "the font");
	for (int c = 0; c < 256; c++)
	{
		const int o = oracle_char_index((char)c);
		const int n = c >= '!' && c <= '~' ? c - '!' : -1;
		CHECK(o == n, "character 0x%x: %d, C %d", c, o, n);
	}

	for (unsigned screen = 0; screen < 2; screen++)
	{
		os_screen_t s;
		CHECK(os_screen_size(screen, &s.width, &s.height, &s.pitch), "screen %u", screen);
		const size_t pixels = (size_t)s.pitch * s.height;
		CHECK(os_screen_buffer_size(screen) == pixels * 8, "buffer size");
		std::vector<uint8_t> a(GUARD * 2 + pixels * 4), b(a.size());
		memory_base = a.data();
		oracle_set_base(screen, a.data() + GUARD);
		s.base = b.data() + GUARD;

		// wholly on screen: both the same
		for (unsigned op = 0; op < 4000; op++)
		{
			const unsigned r = rnd() % 10;
			if (r == 0)
			{
				const uint32_t color = rnd();
				oracle_clear(screen, color);
				os_screen_clear(&s, color);
			}
			else if (r < 6)
			{
				const int32_t x = rnd() % s.width, y = rnd() % s.height;
				const uint32_t color = rnd();
				oracle_put_pixel(screen, x, y, color);
				os_screen_put_pixel(&s, x, y, color);
			}
			else
			{
				// a line of text that fits
				const int32_t cols = s.width / 16, rows = (s.height - 25) / 24;
				const int32_t x = rnd() % cols, y = rnd() % (rows + 1);
				std::string t = text(1 + rnd() % (cols - x));
				for (char& c : t)
					if (c == '\n')
						c = ' ';
				oracle_put_font(screen, x, y, t.c_str());
				os_screen_put_font(&s, x, y, t.c_str());
			}
			if (op % 64 == 0 || op == 3999)
				CHECK(memcmp(a.data(), b.data(), a.size()) == 0, "screen %u op %u: the buffers differ", screen, op);
			if (failures > 20)
				return 1;
		}

		// anywhere: as drawn on a larger canvas and cut, nothing outside written
		const int32_t margin = 600;
		const int32_t cw = s.width + 2 * margin, ch = s.height + 2 * margin;
		for (unsigned op = 0; op < 300; op++)
		{
			std::fill(b.begin(), b.end(), 0xA5);
			std::vector<uint32_t> canvas((size_t)cw * ch, 0xA5A5A5A5);
			const int32_t x = (int32_t)(rnd() % 120) - 30, y = (int32_t)(rnd() % 60) - 20;
			const std::string t = text(1 + rnd() % 200);
			os_screen_put_font(&s, x, y, t.c_str());
			if (y >= 0)
				reference(canvas, cw, margin, x, y, t);
			const int32_t px = (int32_t)(rnd() % (s.width + 200)) - 100, py = (int32_t)(rnd() % (s.height + 200)) - 100;
			os_screen_put_pixel(&s, px, py, 0x11223344);
			if (px + margin >= 0 && px + margin < cw && py + margin >= 0 && py + margin < ch)
				canvas[(size_t)(py + margin) * cw + px + margin] = retro_cpu_to_be32(0x11223344u); // as stored
			bool same = true;
			for (int32_t yy = 0; yy < s.height && same; yy++)
				for (int32_t xx = 0; xx < s.width && same; xx++)
				{
					uint32_t v;
					memcpy(&v, s.base + ((size_t)yy * s.pitch + xx) * 4, 4);
					same = v == canvas[(size_t)(yy + margin) * cw + xx + margin];
				}
			CHECK(same, "screen %u: text at (%d, %d) or a pixel at (%d, %d) drawn wrongly", screen, x, y, px, py);
			bool untouched = true;
			for (uint32_t k = 0; k < GUARD; k++)
				untouched = untouched && b[k] == 0xA5 && b[GUARD + pixels * 4 + k] == 0xA5;
			CHECK(untouched, "screen %u: text at (%d, %d) wrote outside the buffer", screen, x, y);
		}

		// no buffer set: nothing drawn, nothing written
		os_screen_t none = s;
		none.base = NULL;
		os_screen_clear(&none, 1);
		os_screen_put_pixel(&none, 1, 1, 1);
		os_screen_put_font(&none, 1, 1, "abc");
	}
	int32_t w, h, p;
	CHECK(!os_screen_size(2, &w, &h, &p) && os_screen_buffer_size(2) == 0 && os_screen_buffer_size(0xFFFFFFFFu) == 0, "a third screen");

	printf("%llu checks, %u failures\n", checks, failures);
	printf(failures ? "FAIL\n" : "PASS\n");
	return failures ? 1 : 0;
}
