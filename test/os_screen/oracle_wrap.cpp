// The old OSScreen drawing (oracle_screen.inc, from coreinit_OSScreen.cpp)
// and its font (oracle_font.h, coreinit_OSScreen_font.h as it was) in
// namespace oracle over the core's precompiled header, and flat calls into
// them for screen_test.cpp
#include "Common/precompiled.h"

#include "oracle.h"

uint8* memory_base;

#undef debug_printf
#define debug_printf(...) do {} while (0)

namespace oracle
{
#include "oracle_font.h"
	namespace coreinit
	{
#include "oracle_screen.inc"
	}
}

const uint8_t* oracle_font() { return oracle::osscreenBitmapFont; }
unsigned oracle_font_size() { return sizeof(oracle::osscreenBitmapFont); }
int oracle_char_index(char c) { return oracle::coreinit::_getOSScreenFontCharIndex(c); }

void oracle_set_base(unsigned screen, void* base) { oracle::coreinit::currentScreenBasePtr[screen] = base; }
void oracle_clear(unsigned screen, uint32_t color) { oracle::coreinit::_OSScreen_Clear(screen, color); }
void oracle_put_pixel(unsigned screen, int32_t x, int32_t y, uint32_t color) { oracle::coreinit::OSScreenPutPixelEx(screen, x, y, color); }
void oracle_put_font(unsigned screen, int32_t x, int32_t y, const char* str) { oracle::coreinit::OSScreenPutFontEx(screen, x, y, str); }
