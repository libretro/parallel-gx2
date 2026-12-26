// Flat calls into the old register interfaces' addresses (oracle_wrap.cpp)
// for hw_regs_test.cpp
#pragma once
#include <stdint.h>

uint32_t oracle_user(uint32_t iface, uint32_t offset);
uint32_t oracle_sys(uint32_t iface, uint32_t reg);
