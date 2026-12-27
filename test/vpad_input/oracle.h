// Flat calls into standalone's GamePad buttons and the old touch position
// (oracle_wrap.cpp) for vpad_test.cpp
#pragma once
#include <stdint.h>

void oracle_reset();
void oracle_read(uint32_t held, float lx, float ly, float rx, float ry, int32_t delay, int32_t pulse, uint64_t now_us, uint32_t* hold, uint32_t* trig, uint32_t* release);
void oracle_tp(int32_t x, int32_t y, int32_t w, int32_t h, int32_t* ox, int32_t* oy);
