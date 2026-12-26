// Flat calls into the old heap table and lists (oracle_wrap.cpp) for
// list_test.cpp, by guest address over the arena memory_base points at
#pragma once
#include <stdint.h>

void oracle_list_init(uint32_t list, uint32_t offset);
void oracle_list_append(uint32_t list, uint32_t obj);
void oracle_list_prepend(uint32_t list, uint32_t obj);
void oracle_list_remove(uint32_t list, uint32_t obj);
uint32_t oracle_list_next(uint32_t list, uint32_t obj);
uint32_t oracle_list_prev(uint32_t list, uint32_t obj);
uint32_t oracle_list_nth(uint32_t list, uint32_t index);
bool oracle_list_contains(uint32_t list, uint32_t obj);
uint32_t oracle_heap_containing(uint32_t list, uint32_t addr);
bool oracle_table_add(uint32_t heap);
bool oracle_table_remove(uint32_t heap);
// the count, and every slot of the table
unsigned oracle_table(uint32_t* heaps);
