#ifndef LATTE_PM4_SCAN_C_H
#define LATTE_PM4_SCAN_C_H

/* The read ahead of a command buffer (LattePM4Scan.h says what it does),
 * the packets' sizes and the register digests, in C (C89): words of guest
 * memory are big-endian 32-bit as they are there. */

#include <stdint.h>
#include <boolean.h>
#include <retro_common_api.h>

RETRO_BEGIN_DECLS

#define PM4_MAX_REGISTER         0x10000
#define PM4_VTX_SEMANTIC_0       0xA0E0
#define PM4_VTX_SEMANTIC_CLEAR   0xA238
#define PM4_VTX_BASE_VTX_LOC     0xF3FC

#define PM4_END_DONE       0
#define PM4_END_STOPPED    1
#define PM4_END_WAITED     2
#define PM4_END_UNREADABLE 3
#define PM4_END_LIMIT      4

typedef struct
{
   uint32_t *regs;
   const uint32_t *(*map)(void *ctx, uint32_t phys, uint32_t count);
   bool (*on_draw)(void *ctx, uint32_t *regs);
   void *ctx;
   uint32_t max_depth;
   uint32_t semaphore_waits;
   uint32_t max_packets;
   /* out */
   uint32_t draws;
   uint32_t called;
   int end;
} pm4_scan_t;

void pm4_scan(pm4_scan_t *scan, const uint32_t *words, uint32_t count);

bool pm4_wait_passes(uint32_t compare_op, uint32_t value, uint32_t reference);

uint32_t pm4_whole_packets(const uint32_t *words, uint32_t count,
      uint32_t *calls);

/* every register a pixel shader's decompile and its hashes read, as one
 * value; the same for a vertex shader's (its fetch shader's parse
 * included) and a geometry shader's (its copy shader's included) */
uint64_t pm4_pixel_inputs(const uint32_t *regs);
uint64_t pm4_vertex_inputs(const uint32_t *regs);
uint64_t pm4_geometry_inputs(const uint32_t *regs);

#define PM4_INPUTS_PIXEL    0
#define PM4_INPUTS_VERTEX   1
#define PM4_INPUTS_GEOMETRY 2

/* those registers copied from one register file into another */
void pm4_copy_inputs(int kind, uint32_t *to, const uint32_t *from);

RETRO_END_DECLS

#endif
