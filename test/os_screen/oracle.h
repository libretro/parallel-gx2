// Flat calls into the old OSScreen drawing (oracle_wrap.cpp) for
// screen_test.cpp
#pragma once
#include <stdint.h>

const uint8_t* oracle_font();
unsigned oracle_font_size();
int oracle_char_index(char c);
void oracle_set_base(unsigned screen, void* base);
void oracle_clear(unsigned screen, uint32_t color);
void oracle_put_pixel(unsigned screen, int32_t x, int32_t y, uint32_t color);
void oracle_put_font(unsigned screen, int32_t x, int32_t y, const char* str);
