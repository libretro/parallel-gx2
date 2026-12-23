/* The Direct3D 12 renderer's buffers. C89.
 *
 * The buffer cache: one buffer in the default heap, as large as the core's
 * (bufferCache_init), read as vertex buffers at addresses and, whole, as a
 * raw shader view the shaders read uniform buffers from (the decompiler's
 * uniformBuffersFromCache). Uploads go through the device's upload ring and
 * are copied in on the GPU; copies within it go through a scratch buffer a
 * piece at a time, in the order that keeps overlapping ranges right;
 * streamout is written by the shaders into a raw storage buffer of its own
 * (the decompiler's TF-via-SSBO) and copied in. The buffers' states are
 * followed: a copy moves them where it needs them, d3d12_buffers_for_draw
 * back to what a draw reads them in.
 *
 * Index data: a heap in one buffer of the upload heap, mapped for good, the
 * core writing indices where the GPU reads them: nothing is copied. An
 * allocation lives until it is released (the core keeps converted indices
 * for later draws); its granules are handed out again only once the GPU
 * is done with the work recorded before the release. Granules of
 * D3D12_INDEX_GRANULE octets (granule_heap): nothing is allocated after
 * init.
 *
 * Occlusion queries: a fixed heap of them, each resolved into a mapped
 * readback buffer as it ends, its result read once the GPU has reached the
 * submit that resolved it: never waited for.
 *
 * All of it on the thread that records, as d3d12_device. */

#ifndef CEMU_D3D12_BUFFER_H
#define CEMU_D3D12_BUFFER_H

#include "d3d12_device.h"
#include "../granule_heap.h"

#ifdef __cplusplus
extern "C" {
#endif

#define D3D12_INDEX_GRANULE 256u
#define D3D12_QUERIES 512u
/* (what a draw reads the cache in: vertices, uniform buffers in any stage) */
#define D3D12_CACHE_READ (D3D12_RESOURCE_STATE_VERTEX_AND_CONSTANT_BUFFER \
      | D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE | D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE)

typedef struct d3d12_buffers
{
   d3d12_device *d;
   ID3D12Resource *cache;
   D3D12_RESOURCE_STATES cache_state;
   uint32_t cache_srv;                    /* a views slot: the whole cache, raw */
   uint32_t cache_size;
   D3D12_GPU_VIRTUAL_ADDRESS cache_gpu;
   ID3D12Resource *scratch;
   D3D12_RESOURCE_STATES scratch_state;
   uint32_t scratch_size;
   ID3D12Resource *streamout;
   D3D12_RESOURCE_STATES streamout_state;
   uint32_t streamout_uav;                /* a views slot: raw, as the shaders write it */
   uint32_t streamout_size;
   /* the index heap */
   ID3D12Resource *index;
   unsigned char *index_mem;
   D3D12_GPU_VIRTUAL_ADDRESS index_gpu;
   granule_heap index_heap;
   struct { uint32_t granule; uint64_t fence; } *index_released;
   uint32_t index_released_first, index_released_count;
   /* occlusion queries */
   ID3D12QueryHeap *queries;
   ID3D12Resource *query_results;
   const uint64_t *query_mem;
   uint64_t query_ready[D3D12_QUERIES];  /* the fence value its result is there at, 0 never ended */
   uint32_t query_free[D3D12_QUERIES];
   uint32_t query_free_count;
   uint32_t copies;                       /* buffer copies recorded, for the tests */
} d3d12_buffers;

/* The cache @cache_size octets long, a scratch of @scratch_size for copies
 * within it, a streamout buffer of @streamout_size and an index heap of
 * @index_size (rounded up to granules). False on failure, @b then empty. */
bool d3d12_buffers_init(d3d12_buffers *b, d3d12_device *d, uint32_t cache_size, uint32_t scratch_size,
      uint32_t streamout_size, uint32_t index_size);
void d3d12_buffers_free(d3d12_buffers *b);

/* @size octets of @data into the cache at @offset, through the upload ring
 * (submitting what was recorded where the ring has no room) */
void d3d12_buffers_upload(d3d12_buffers *b, const void *data, uint32_t size, uint32_t offset);
/* @size octets of the cache from @src to @dst (ranges which may overlap) */
void d3d12_buffers_copy(d3d12_buffers *b, uint32_t src, uint32_t dst, uint32_t size);
/* @size octets of the streamout buffer from @src to the cache at @dst */
void d3d12_buffers_copy_streamout(d3d12_buffers *b, uint32_t src, uint32_t dst, uint32_t size);
/* The cache moved to what a draw reads it in, the streamout buffer to what
 * the shaders write it in */
void d3d12_buffers_for_draw(d3d12_buffers *b);

/* @size octets of the index heap: their offset in the index buffer, where
 * the core writes the indices in d3d12_index_memory; ~0 when the heap has
 * no run that long */
uint32_t d3d12_index_reserve(d3d12_buffers *b, uint32_t size);
unsigned char *d3d12_index_memory(d3d12_buffers *b, uint32_t offset);
/* The allocation at @offset handed out again once the GPU is done with
 * what was recorded so far */
void d3d12_index_release(d3d12_buffers *b, uint32_t offset);

/* A query from the heap, its index; ~0 when all are taken */
uint32_t d3d12_query_acquire(d3d12_buffers *b);
void d3d12_query_release(d3d12_buffers *b, uint32_t q);
void d3d12_query_begin(d3d12_buffers *b, uint32_t q);
/* Ended and resolved, its result there once the list is submitted and done */
void d3d12_query_end(d3d12_buffers *b, uint32_t q);
/* The samples that passed, once the GPU has them: false until then (never
 * submitting, never waiting) */
bool d3d12_query_result(d3d12_buffers *b, uint32_t q, uint64_t *samples);

#ifdef __cplusplus
}
#endif

#endif
