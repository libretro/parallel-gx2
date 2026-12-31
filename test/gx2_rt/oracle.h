// Flat calls into the old color and depth buffer registers
// (oracle_wrap.cpp) for gx2_rt_test.cpp, on the guest's buffers
#pragma once
#include <stdint.h>

void oracle_color_regs(uint8_t* color);
void oracle_depth_regs(uint8_t* depth);
uint32_t oracle_color_base(uint8_t* color);
uint32_t oracle_depth_info(uint8_t* depth);
uint32_t oracle_depth_view(uint8_t* depth);
