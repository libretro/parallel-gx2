/* The deko3d renderer's buffers. C89.
 *
 * The buffer cache: one block of GPU memory, as large as the core's
 * (bufferCache_init), read as vertex buffers at addresses and, whole, as a
 * storage buffer the shaders read uniform buffers from (the decompiler's
 * uniformBuffersFromCache). Uploads go through the device's data ring and
 * are copied in on the GPU, in order with the draws around them; copies
 * within it go through the data ring a piece at a time, in the order that
 * keeps overlapping ranges right; streamout is written by the shaders into
 * a storage buffer of its own (the decompiler's TF-via-SSBO) and copied in.
 * After a copy the next draw orders itself after it (dk_device_transfer).
 *
 * Index data: a heap in one CPU-visible block, the core writing indices
 * where the GPU reads them: nothing is copied. An allocation lives until it
 * is released; its granules are handed out again only once the GPU is done
 * with the work recorded before the release (granule_heap, nothing
 * allocated after init).
 *
 * Occlusion queries: a fixed pool, each one's passed-sample counter
 * reported at its begin and its end into a CPU-visible block, its result
 * the difference once the GPU has reached the submit that ended it: never
 * waited for.
 *
 * All of it on the thread that records, as dk_device. */

#ifndef CEMU_DK_BUFFER_H
#define CEMU_DK_BUFFER_H

#include "dk_device.h"

#ifdef __cplusplus
extern "C" {
#endif

#define DK_INDEX_GRANULE 256u
#define DK_QUERIES 512u

typedef struct dk_buffers
{
   dk_device *d;
   DkMemBlock cache;
   DkGpuAddr cache_gpu;
   uint32_t cache_size;
   DkMemBlock streamout;
   DkGpuAddr streamout_gpu;
   uint32_t streamout_size;
   /* the index heap */
   DkMemBlock index;
   unsigned char *index_cpu;
   DkGpuAddr index_gpu;
   granule_heap index_heap;
   struct { uint32_t granule; uint64_t value; } *index_released;
   uint32_t index_released_first, index_released_count, index_released_cap;
   /* occlusion queries: two reports a query, sixteen octets each */
   DkMemBlock queries;
   const uint64_t *query_mem;
   DkGpuAddr query_gpu;
   uint64_t query_ready[DK_QUERIES];  /* the value its result is there at, 0 never ended */
   uint32_t query_free[DK_QUERIES];
   uint32_t query_free_count;
   uint32_t copies;                    /* buffer copies recorded, for the tests */
} dk_buffers;

/* The cache @cache_size octets long, a streamout buffer of @streamout_size
 * and an index heap of @index_size (rounded up to granules). False on
 * failure, @b then empty. */
bool dk_buffers_init(dk_buffers *b, dk_device *d, uint32_t cache_size, uint32_t streamout_size, uint32_t index_size);
void dk_buffers_free(dk_buffers *b);

/* @size octets of @data into the cache at @offset, through the data ring */
void dk_buffers_upload(dk_buffers *b, const void *data, uint32_t size, uint32_t offset);
/* @size octets of the cache from @src to @dst (ranges which may overlap) */
void dk_buffers_copy(dk_buffers *b, uint32_t src, uint32_t dst, uint32_t size);
/* @size octets of the streamout buffer from @src to the cache at @dst */
void dk_buffers_copy_streamout(dk_buffers *b, uint32_t src, uint32_t dst, uint32_t size);
/* @size octets of the index heap: their offset in the index block, where
 * the core writes the indices in dk_index_memory; ~0 when the heap has no
 * run that long */
uint32_t dk_index_reserve(dk_buffers *b, uint32_t size);
unsigned char *dk_index_memory(dk_buffers *b, uint32_t offset);
DkGpuAddr dk_index_address(const dk_buffers *b, uint32_t offset);
/* The allocation at @offset handed out again once the GPU is done with
 * what was recorded so far */
void dk_index_release(dk_buffers *b, uint32_t offset);

/* A query from the pool, its index; ~0 when all are taken */
uint32_t dk_query_acquire(dk_buffers *b);
void dk_query_release(dk_buffers *b, uint32_t q);
void dk_query_begin(dk_buffers *b, uint32_t q);
/* Ended: its result there once the list is submitted and done */
void dk_query_end(dk_buffers *b, uint32_t q);
/* The samples that passed, once the GPU has them: false until then (never
 * submitting, never waiting) */
bool dk_query_result(dk_buffers *b, uint32_t q, uint64_t *samples);

#ifdef __cplusplus
}
#endif

#endif
