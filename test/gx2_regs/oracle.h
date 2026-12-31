// Calls into the old GX2 state registers (oracle_wrap.cpp) for
// gx2_regs_test.cpp: each Init writes the guest's register struct as the C++
// did, each Set the words it wrote to the command buffer (returned, their
// count the result)
#pragma once
#include <stdint.h>

void oracle_alpha_test(uint8_t* reg, uint32_t enable, uint32_t func, float ref);
void oracle_color_control(uint8_t* reg, uint32_t logicOp, uint32_t mask, uint32_t multi, uint32_t enable);
void oracle_polygon_control(uint8_t* reg, const uint32_t a[9]);
void oracle_polygon_offset(uint8_t* reg, const float a[5]);
uint32_t oracle_clip_control(uint32_t* words, bool rasterizer, bool zClip, bool halfZ);
void oracle_viewport(uint8_t* reg, const float a[6]);
void oracle_scissor(uint8_t* reg, const uint32_t a[4]);
void oracle_scissor_get(uint8_t* reg, uint32_t out[4]);
void oracle_depth_control(uint8_t* reg, const uint32_t f[13]);
uint32_t oracle_depth_control_set(uint32_t* words, const uint32_t f[13]);
void oracle_depth_control_get(uint8_t* reg, uint32_t f[13]);
uint32_t oracle_depth_only(uint32_t* words, bool test, bool write, uint32_t func);
void oracle_stencil_mask(uint8_t* reg, const uint32_t a[6]);
uint32_t oracle_stencil_mask_set(uint32_t* words, const uint32_t a[6]);
void oracle_channel_masks(uint8_t* reg, const uint32_t t[8]);
void oracle_channel_masks_get(uint8_t* reg, uint32_t t[8]);
void oracle_blend_control(uint8_t* reg, const uint32_t a[8]);
void oracle_blend_constant(uint8_t* reg, const float a[4]);
void oracle_point_size(uint8_t* reg, float w, float h);
void oracle_point_limits(uint8_t* reg, float mn, float mx);
uint32_t oracle_special_state(uint32_t* words, uint32_t enable);
