// Flat calls into OSDynLoad's old module name and record (oracle_wrap.cpp)
// for dynload_test.cpp
#pragma once
#include <stdint.h>

void oracle_set_base(uint8_t* base);
// out of 512 bytes
void oracle_name(const char* path, char* out);
void oracle_record(uint8_t* out, uint32_t name, uint32_t text_mapped, uint32_t text_linked, uint32_t text_size, uint32_t data_mapped, uint32_t data_linked, uint32_t data_size);
