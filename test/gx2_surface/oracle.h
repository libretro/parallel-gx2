// Flat calls into the old GX2 surface computations (oracle_wrap.cpp) for
// gx2_surface_test.cpp, on the guest's 0x74 bytes of surface
#pragma once
#include <stdint.h>

void oracle_calc_size(uint8_t* surface);
uint32_t oracle_mip_pitch(uint8_t* surface, uint32_t level);
uint32_t oracle_mip_slice_size(uint8_t* surface, uint32_t level);
uint32_t oracle_swizzle_offset(uint8_t* surface, uint32_t level);
uint32_t oracle_swizzle(uint8_t* surface);
void oracle_set_swizzle(uint8_t* surface, uint32_t swizzle);
uint32_t oracle_format_bits(uint32_t format);
uint32_t oracle_is_compressed(uint32_t format);
uint32_t oracle_export_format(uint32_t format);
