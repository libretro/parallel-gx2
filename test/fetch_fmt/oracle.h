// A flat call into the old attribute sizes and program hash
// (oracle_wrap.cpp) for fetch_fmt_test.cpp
#pragma once
#include <stdint.h>

uint32_t oracle_size(uint32_t format);
uint32_t oracle_alignment(uint32_t format);
uint64_t oracle_hash(void* program, uint32_t size);
