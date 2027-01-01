/* Calls into the old C++ (oracle_wrap.cpp) for gx2_shdr_test.cpp */
#ifndef GX2_SHDR_ORACLE_H
#define GX2_SHDR_ORACLE_H
#include <stdint.h>

/* the guest memory the oracle reads */
uint8_t* oracle_memory(void);
/* the physical address the oracle's memory_virtualToPhysical gives */
uint32_t oracle_phys(uint32_t virt);
/* the words each old setter wrote, the shader at guest address addr */
uint32_t oracle_fs(uint32_t addr, uint32_t* words);
uint32_t oracle_vs(uint32_t addr, uint32_t* words);
uint32_t oracle_ps(uint32_t addr, uint32_t* words);
uint32_t oracle_gs(uint32_t addr, uint32_t* words);
uint32_t oracle_cs(uint32_t addr, uint32_t* words);
/* the old GX2SetShaderModeEx's words, the SDK version given; whether it
 * invalidated the shader cache in *invalidated */
uint32_t oracle_mode(uint32_t mode, const uint32_t* args, uint32_t sdk,
	uint32_t* words, int* invalidated);
/* the old uniform register write's words, values at guest address addr */
uint32_t oracle_ureg(uint32_t base, uint32_t offset, uint32_t size,
	uint32_t addr, uint32_t* words);
/* the old uniform block's words: stage 0 vertex, 1 pixel, 2 geometry, 3
 * the vertex GX2R call (addr the GX2R buffer, size its offset) */
uint32_t oracle_ublock(uint32_t stage, uint32_t index, uint32_t addr,
	uint32_t size, uint32_t* words);
#endif
