// A flat call into the old command buffer read ahead (oracle_wrap.cpp) for
// scan_test.cpp: guest words big-endian as they are in memory
#pragma once
#include <stdint.h>

typedef const uint32_t* (*oracle_map_t)(void* ctx, uint32_t phys, uint32_t count);
typedef bool (*oracle_draw_t)(void* ctx, uint32_t* regs);

int oracle_scan(uint32_t* regs, oracle_map_t map, oracle_draw_t onDraw, void* ctx, uint32_t maxDepth,
	uint32_t* semaphoreWaits, uint32_t maxPackets, const uint32_t* words, uint32_t count, uint32_t* draws, uint32_t* called);
bool oracle_wait_passes(uint32_t op, uint32_t value, uint32_t reference);
uint32_t oracle_whole_packets(const uint32_t* words, uint32_t count, uint32_t* calls);
uint64_t oracle_inputs(int kind, const uint32_t* regs);
void oracle_copy(int kind, uint32_t* to, const uint32_t* from);
