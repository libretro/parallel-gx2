// Calls into the old draw and GX2R buffer code (oracle_wrap.cpp) for
// gx2_drawbuf_test.cpp: each returns the words the old call wrote to the
// command buffer, their count the result
#pragma once
#include <stdint.h>

uint32_t oracle_attrib(uint32_t* words, uint32_t index, uint32_t size, uint32_t stride, uint32_t addr);
uint32_t oracle_immediate(uint32_t* words, uint32_t count, uint32_t type, uint32_t addr);
uint32_t oracle_allocation_size(uint32_t elementSize, uint32_t elementCount);
uint32_t oracle_alignment(uint32_t flags);
// the test's guest memory: addresses are offsets into it
uint8_t* oracle_memory();
