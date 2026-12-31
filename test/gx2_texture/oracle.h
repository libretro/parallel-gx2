// Flat calls into the old GX2 texture registers and sampler words
// (oracle_wrap.cpp) for gx2_texture_test.cpp, on the guest's structs
#pragma once
#include <stdint.h>

void oracle_init_regs(uint8_t* texture);
void oracle_addresses(uint8_t* texture, uint32_t* image, uint32_t* mip);
void oracle_smp_init(uint8_t* s, uint32_t clamp, uint32_t filter);
void oracle_smp_xy(uint8_t* s, uint32_t mag, uint32_t min, uint32_t aniso);
void oracle_smp_zm(uint8_t* s, uint32_t z, uint32_t mip);
void oracle_smp_lod(uint8_t* s, float minLod, float maxLod, float bias);
void oracle_smp_clamping(uint8_t* s, uint32_t x, uint32_t y, uint32_t z);
void oracle_smp_border(uint8_t* s, uint32_t type);
void oracle_smp_depth(uint8_t* s, uint32_t func);
