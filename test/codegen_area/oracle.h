// Flat calls into the old code generation area (oracle_wrap.cpp) for
// codegen_test.cpp, over the arena memory_base points at; the loader's
// code space and the recompiler's invalidations are the test's
#pragma once
#include <stdint.h>

extern bool oracle_stopped;
extern uint32_t oracle_code_space;
void oracle_invalidated(uint32_t start, uint32_t end);

void oracle_range(uint32_t* start, uint32_t* size);
void oracle_ic_invalidate(uint32_t start, uint32_t size);
void oracle_icbi(uint32_t ea);
void oracle_copy(uint32_t dest, uint32_t src, uint32_t size);
