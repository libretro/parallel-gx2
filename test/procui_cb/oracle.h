// Flat calls into proc_ui's old callback lists and memory size
// (oracle_wrap.cpp) for procui_test.cpp
#pragma once
#include <stdint.h>

void oracle_set_base(uint8_t* base);
void oracle_add(uint32_t entry, uint32_t func, uint32_t param, uint64_t delay, int32_t priority);
uint32_t oracle_head();
uint32_t oracle_memory_size(uint32_t stack, uint32_t callbacks);
