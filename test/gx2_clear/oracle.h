// Calls into the old clears, queries and stream out (oracle_wrap.cpp) for
// gx2_clear_test.cpp: each returns the words the old call wrote to the
// command buffer (their count the result), its structs the test's
#pragma once
#include <stdint.h>

// the test's guest memory: addresses are offsets into it
uint8_t* oracle_memory();
uint32_t oracle_clear_buffers(uint32_t* words, uint8_t* color, uint8_t* depth, const float rgba[4], float depth_value, uint32_t stencil, uint32_t flags);
uint32_t oracle_clear_color(uint32_t* words, uint8_t* color, const float rgba[4]);
uint32_t oracle_clear_depth_stencil(uint32_t* words, uint8_t* depth, float depth_value, uint32_t stencil, uint32_t flags);
uint32_t oracle_set_clear(uint32_t* words, uint8_t* depth, float depth_value, uint32_t stencil, int which);
uint32_t oracle_query_begin(uint32_t* words, uint32_t type, uint8_t* query);
uint32_t oracle_query_result(uint8_t* query, uint64_t* passed);
uint32_t oracle_conditional(uint32_t* words, uint32_t type, uint8_t* query, uint32_t dont_wait, uint32_t must_pass);
uint32_t oracle_so_buffer(uint32_t* words, uint32_t index, uint8_t* so);
uint32_t oracle_so_context(uint32_t* words, uint32_t index, uint8_t* so, uint32_t mode);
uint32_t oracle_so_save(uint32_t* words, uint32_t index, uint8_t* so);
