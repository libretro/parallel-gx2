// Calls into the old fetch shader build (oracle_wrap.cpp) for
// gx2_fetch_test.cpp, on the guest's structs in the test's memory
#pragma once
#include <stdint.h>

// guest addresses are offsets into this
void oracle_set_base(uint8_t* base);
uint32_t oracle_size(uint32_t attribs);
void oracle_init(uint8_t* fetchShader, uint8_t* program, uint32_t attribs, uint8_t* descriptions);
uint32_t oracle_ps_stack(uint8_t* pixelShader);
