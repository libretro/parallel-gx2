// The flat call into the old __tls_get_addr (oracle_wrap.cpp) for
// ghs_test.cpp: the thread is 8 bytes (a halfword count, a halfword, the
// table's address), the loader and the system area the test's
#pragma once
#include <stdint.h>

extern bool oracle_stopped;
extern uint32_t oracle_max_module;
bool oracle_section(uint32_t module, const uint8_t** data, uint32_t* size);
uint32_t oracle_alloc(uint32_t size, uint32_t align);
uint32_t oracle_tls_get_addr(uint8_t* thread, uint32_t module, uint32_t offset);
