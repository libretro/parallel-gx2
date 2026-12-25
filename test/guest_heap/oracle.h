// Flat calls into the old heaps (oracle_wrap.cpp) for heap_test.cpp, by
// guest address over the arena memory_base points at
#pragma once
#include <stdint.h>

void oracle_base_init(uint8_t* base, uint32_t heap, uint32_t magic, uint32_t start, uint32_t end, uint32_t flags);
void oracle_set_fill(uint32_t on_alloc, uint32_t on_free);

uint32_t oracle_exp_create(uint32_t start, uint32_t size, uint32_t flags);
uint32_t oracle_exp_alloc(uint32_t heap, uint32_t size, int32_t alignment);
void oracle_exp_free(uint32_t heap, uint32_t mem);
uint32_t oracle_exp_resize(uint32_t heap, uint32_t mem, uint32_t size);
uint32_t oracle_exp_adjust(uint32_t heap);
uint32_t oracle_exp_total_free(uint32_t heap);
uint32_t oracle_exp_allocatable(uint32_t heap, int32_t alignment);
uint16_t oracle_exp_set_mode(uint32_t heap, uint16_t mode);
uint16_t oracle_exp_get_mode(uint32_t heap);
uint16_t oracle_exp_set_group(uint32_t heap, uint16_t group);
uint16_t oracle_exp_get_group(uint32_t heap);
// the used blocks the visitor was called with
unsigned oracle_exp_visit(uint32_t heap, uint32_t* mems, unsigned max);
uint32_t oracle_exp_block_size(uint32_t mem);
uint16_t oracle_exp_block_group(uint32_t mem);
uint16_t oracle_exp_block_dir(uint32_t mem);

uint32_t oracle_frm_create(uint32_t start, uint32_t size, uint32_t flags);
uint32_t oracle_frm_allocatable(uint32_t heap, int32_t alignment);
uint32_t oracle_frm_alloc(uint32_t heap, uint32_t size, int32_t alignment);
void oracle_frm_free(uint32_t heap, uint32_t mode);
bool oracle_frm_record(uint32_t heap, uint32_t id);
bool oracle_frm_free_by_state(uint32_t heap, uint32_t id);
uint32_t oracle_frm_free_start(uint32_t heap);
uint32_t oracle_frm_free_end(uint32_t heap);

uint32_t oracle_unit_create(uint32_t start, uint32_t heap_size, uint32_t block_size, uint32_t alignment, uint32_t flags);
uint32_t oracle_unit_calc_size(uint32_t block_size, uint32_t count, uint32_t alignment);
uint32_t oracle_unit_count_free(uint32_t heap);
uint32_t oracle_unit_alloc(uint32_t heap);
void oracle_unit_free(uint32_t heap, uint32_t mem);

uint32_t oracle_block_init(uint32_t header, uint32_t start, uint32_t end, uint32_t track_mem, uint32_t track_size, uint32_t flags);
int32_t oracle_block_add_tracking(uint32_t heap, uint32_t mem, uint32_t size);
uint32_t oracle_block_tracking_left(uint32_t heap);
uint32_t oracle_block_alloc(uint32_t heap, uint32_t size, int32_t alignment);
void oracle_block_free(uint32_t heap, uint32_t mem);
uint32_t oracle_block_total_free(uint32_t heap);
uint32_t oracle_block_allocatable(uint32_t heap, int32_t alignment);
