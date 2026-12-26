// Flat calls into the old IPC buffer pool (oracle_wrap.cpp) for
// ipcbuf_test.cpp, by guest address over the arena memory_base points at;
// oracle_stopped is set where the old code stopped the process
#pragma once
#include <stdint.h>

extern bool oracle_stopped;
uint32_t oracle_create(uint32_t area, uint32_t size, uint32_t entry_size, uint32_t ukn, uint32_t* count);
uint32_t oracle_alloc(uint32_t pool, uint32_t size);
int32_t oracle_free(uint32_t pool, uint32_t entry);
