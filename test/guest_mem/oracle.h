// Flat calls into the old memory calls (oracle_wrap.cpp) for mem_test.cpp
#pragma once
#include <stdint.h>

void oracle_set_base(uint8_t* base);
// the flushes since the last call, and the last one's range
unsigned oracle_flushed(uint32_t* addr, uint32_t* size);
void oracle_flush(uint32_t addr, uint32_t size);
void oracle_zero(uint32_t addr, uint32_t size);
bool oracle_dc_valid(uint32_t start, uint32_t range);
void oracle_memcpy(uint32_t dst, uint32_t src, uint32_t size);
void oracle_memmove(uint32_t dst, uint32_t src, uint32_t size);
void oracle_block_move(uint32_t dst, uint32_t src, uint32_t size, bool flush);
void oracle_block_set(uint32_t dst, uint32_t value, uint32_t size);
void oracle_memset(uint32_t dst, uint32_t value, uint32_t size);
