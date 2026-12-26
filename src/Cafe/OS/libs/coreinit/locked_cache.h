#ifndef COREINIT_LOCKED_CACHE_H
#define COREINIT_LOCKED_CACHE_H

/* A core's locked cache (LCAlloc and the rest): 16 KiB handed out in
 * 512-byte granules, first fit, by offset into the core's window; and the
 * count of its DMA enables. Each core's is its own, used only from the
 * host thread that runs that core. C89. */

#include <stdint.h>
#include <boolean.h>
#include <retro_common_api.h>

RETRO_BEGIN_DECLS

#define LC_SIZE 0x4000
#define LC_GRANULE 0x200
#define LC_GRANULES (LC_SIZE / LC_GRANULE)
#define LC_NONE 0xFFFFFFFFu

typedef struct
{
   uint8_t mask[LC_GRANULES];
   uint32_t allocated; /* granules */
   uint32_t dma_enabled;
} locked_cache_t;

void lc_init(locked_cache_t *lc);
/* the offset of size bytes (rounded up to granules), LC_NONE if none */
uint32_t lc_alloc(locked_cache_t *lc, uint32_t size);
/* an allocation's offset; anything else is ignored */
void lc_dealloc(locked_cache_t *lc, uint32_t offset);
uint32_t lc_unallocated(const locked_cache_t *lc);
/* the largest run free */
uint32_t lc_allocatable(const locked_cache_t *lc);
void lc_dma_enable(locked_cache_t *lc);
void lc_dma_disable(locked_cache_t *lc);
/* the bytes a DMA of that many 32-byte blocks moves: its 7-bit length, 0
 * as 128 */
uint32_t lc_dma_bytes(uint32_t blocks);

RETRO_END_DECLS

#endif
