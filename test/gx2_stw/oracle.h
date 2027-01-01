/* Calls into the old C++ (oracle_wrap.cpp) for gx2_stw_test.cpp */
#ifndef GX2_STW_ORACLE_H
#define GX2_STW_ORACLE_H
#include <stdint.h>

uint8_t* oracle_memory(void);
uint32_t oracle_phys(uint32_t virt);
/* the words the old calls wrote; kind as gx2_stw.h's GX2W_*, the register
 * struct at guest address addr */
uint32_t oracle_reg(uint32_t kind, uint32_t addr, uint32_t* words);
uint32_t oracle_blend(uint32_t addr, uint32_t* words);
uint32_t oracle_clip(int rasterizer, int z_clip, int half_z, uint32_t which, uint32_t* words);
uint32_t oracle_depth_only(int test, int write, uint32_t func, uint32_t* words);
uint32_t oracle_depth_stencil(const uint32_t* fields, uint32_t* words);
uint32_t oracle_stencil_mask(const uint8_t* m, uint32_t* words);
uint32_t oracle_restart(uint32_t index, uint32_t* words);
uint32_t oracle_special(uint32_t state, uint32_t enabled, uint32_t* words);
/* stage 0 pixel, 1 vertex, 2 geometry, 3 compute */
uint32_t oracle_texture(uint32_t stage, uint32_t addr, uint32_t unit, uint32_t* words);
uint32_t oracle_sampler(uint32_t stage, uint32_t addr, uint32_t index, uint32_t* words);
uint32_t oracle_border(uint32_t stage, uint32_t index, const float* rgba, uint32_t* words);
#endif
