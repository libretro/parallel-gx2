#ifndef COREINIT_CODEGEN_AREA_H
#define COREINIT_CODEGEN_AREA_H

/* The guest's code generation area (OSGetCodegenVirtAddrRange): its range
 * of guest addresses, given out once, and a copy of what it held when its
 * instruction cache lines were last invalidated, to tell which lines
 * changed. Its storage is the caller's, made at start; lines are 32 bytes.
 * The range is published once, read from any core. C89. */

#include <stdint.h>
#include <boolean.h>
#include <retro_atomic.h>
#include <retro_common_api.h>

RETRO_BEGIN_DECLS

#define CG_LINE 32

typedef struct
{
   retro_atomic_int_t ready;
   uint32_t start;
   uint32_t size;
   uint8_t *shadow;
   uint32_t capacity;
} codegen_area_t;

/* nothing given out yet; shadow holds capacity bytes */
void cg_init(codegen_area_t *cg, uint8_t *shadow, uint32_t capacity);
/* the range given out: start (line-aligned) and size, at most capacity
 * (false if not) */
bool cg_open(codegen_area_t *cg, uint32_t start, uint32_t size);
/* false, and 0s, before it is given out */
bool cg_range(const codegen_area_t *cg, uint32_t *start, uint32_t *size);
/* whether [addr, addr + size) lies within it */
bool cg_holds(const codegen_area_t *cg, uint32_t addr, uint32_t size);
/* the lines from start's to the one past start + size, the console's
 * ICInvalidateRange, that lie within the area: each whose bytes changed
 * since last is passed to invalidate and copied; the count passed */
uint32_t cg_invalidate(codegen_area_t *cg, const uint8_t *base, uint32_t start, uint32_t size,
      void (*invalidate)(void *user, uint32_t ea), void *user);

/* one line, the one holding ea (the console's icbi), as cg_invalidate;
 * whether it changed */
bool cg_icbi(codegen_area_t *cg, const uint8_t *base, uint32_t ea,
      void (*invalidate)(void *user, uint32_t ea), void *user);

RETRO_END_DECLS

#endif
