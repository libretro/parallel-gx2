// Flat calls into the old locked cache (oracle_wrap.cpp) for lc_test.cpp;
// oracle_stopped is set where the old code stopped the process
#pragma once
#include <stdint.h>

extern bool oracle_stopped;
uint32_t oracle_lc_alloc(unsigned core, uint32_t size);
void oracle_lc_dealloc(unsigned core, uint32_t addr);
uint32_t oracle_lc_unallocated(unsigned core);
uint32_t oracle_lc_allocatable(unsigned core);
void oracle_lc_enable(unsigned core);
void oracle_lc_disable(unsigned core);
uint32_t oracle_lc_enabled(unsigned core);
const uint8_t* oracle_lc_mask(unsigned core);
uint32_t oracle_lc_blocks(unsigned core);
uint32_t oracle_lc_addr(unsigned core);
// the bytes the old LCLoadDMABlocks moved for blocks up to 128
uint32_t oracle_lc_load_bytes(uint32_t blocks);
