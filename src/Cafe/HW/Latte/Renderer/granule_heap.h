/* A heap of fixed-size granules, for the Direct3D renderers' index data:
 * runs found next-fit in a bitmap, an allocation's length kept at its first
 * granule. Everything made at init, nothing allocated after. C89. */

#ifndef CEMU_GRANULE_HEAP_H
#define CEMU_GRANULE_HEAP_H

#include <stdint.h>
#include <boolean.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct granule_heap
{
   uint32_t *used;      /* a bit a granule */
   uint32_t *len;       /* granules, at an allocation's first */
   uint32_t granules;
   uint32_t next;       /* where the next search starts */
   uint32_t free;       /* granules free */
} granule_heap;

bool granule_heap_init(granule_heap *h, uint32_t granules);
void granule_heap_free(granule_heap *h);
/* A run of @n granules: its first, ~0 where there is none that long */
uint32_t granule_heap_reserve(granule_heap *h, uint32_t n);
/* The allocation at @g's granules, 0 where none starts there */
uint32_t granule_heap_length(const granule_heap *h, uint32_t g);
void granule_heap_release(granule_heap *h, uint32_t g);

#ifdef __cplusplus
}
#endif

#endif
