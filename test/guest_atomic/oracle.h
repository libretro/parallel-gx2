// Flat calls into the old guest atomics (oracle_wrap.cpp) for
// atomic_test.cpp, on a big-endian word
#pragma once
#include <stdint.h>

uint32_t oracle_swap32(void* m, uint32_t v);
bool oracle_cas32(void* m, uint32_t e, uint32_t v);
bool oracle_cas32ex(void* m, uint32_t e, uint32_t v, uint32_t* prev);
uint32_t oracle_add32(void* m, uint32_t v);
uint64_t oracle_get64(void* m);
uint64_t oracle_set64(void* m, uint64_t v);
uint64_t oracle_swap64(void* m, uint64_t v);
uint64_t oracle_add64(void* m, uint64_t v);
uint64_t oracle_and64(void* m, uint64_t v);
uint64_t oracle_or64(void* m, uint64_t v);
bool oracle_cas64(void* m, uint64_t e, uint64_t v);
bool oracle_cas64ex(void* m, uint64_t e, uint64_t v, uint64_t* prev);
