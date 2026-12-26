// Flat calls into the old thread queues (oracle_wrap.cpp) for
// queue_test.cpp
#pragma once
#include <stdint.h>

void oracle_set_base(uint8_t* base);
void oracle_add(uint32_t q, uint32_t thread, uint32_t link);
void oracle_add_by_priority(uint32_t q, uint32_t thread, uint32_t link);
void oracle_remove(uint32_t q, uint32_t thread, uint32_t link);
uint32_t oracle_take(uint32_t q, uint32_t link);
