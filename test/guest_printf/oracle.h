// Flat calls into the old guest printf (oracle_wrap.cpp) for
// printf_test.cpp
#pragma once
#include <stdint.h>
#include <string>

void oracle_set_base(uint8_t* base);
uint32_t oracle_va_arg(uint32_t va, int type);
int32_t oracle_format(uint32_t fmt, char* out, int32_t max, uint32_t va);
void oracle_console(const char* msg, int32_t len);
std::string oracle_take_flushed();
