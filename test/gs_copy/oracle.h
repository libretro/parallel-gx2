// A flat call into the old copy shader parse (oracle_wrap.cpp) for
// gs_copy_test.cpp, into the same layout as the C's
#pragma once
#include <stdint.h>

bool oracle_parse(void* out, uint8_t* program, uint32_t size);
bool oracle_export(void* parsed, uint32_t offset, uint32_t* type, uint32_t* param);
