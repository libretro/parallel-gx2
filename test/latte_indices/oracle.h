// A flat call into the old index decoding (oracle_wrap.cpp) for
// indices_test.cpp
#pragma once
#include <stdint.h>

uint32_t oracle_size(uint32_t prim, uint32_t type, uint32_t count, bool fan);
// false where it gave no indices; simd 0 none, 1 SSE4.1, 2 AVX2
bool oracle_decode(const void* in, uint32_t type, uint32_t count, uint32_t prim, bool fan, uint32_t restart, int simd, void* out, uint32_t* indexMax, uint32_t* outCount, uint32_t* outSize, uint32_t* bytes);
