// A flat call into the old title arguments (oracle_wrap.cpp) for
// args_test.cpp
#pragma once
#include <stdint.h>

void oracle_build(uint8_t* base, uint32_t addr, const char* path, const char* argstr);
