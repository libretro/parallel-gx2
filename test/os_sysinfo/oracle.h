// A flat call into the old system info record (oracle_wrap.cpp) for
// sysinfo_test.cpp
#pragma once
#include <stdint.h>

void oracle_sysinfo(uint8_t* rec, uint64_t cycles);
