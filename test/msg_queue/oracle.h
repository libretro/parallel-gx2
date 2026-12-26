// Flat calls into the old message queue (oracle_wrap.cpp) for msgq_test.cpp,
// by guest address over the arena memory_base points at
#pragma once
#include <stdint.h>

void oracle_msgq_init(uint32_t q, uint32_t array, uint32_t count, uint32_t user);
bool oracle_msgq_receive(uint32_t q, uint8_t* msg, uint32_t flags);
bool oracle_msgq_peek(uint32_t q, uint8_t* msg);
int32_t oracle_msgq_send(uint32_t q, const uint8_t* msg, uint32_t flags);
