/* The Direct3D 11 renderer's buffers. C89.
 *
 * The buffer cache: one buffer, as large as the core's (bufferCache_init),
 * read as vertex buffers at offsets and, whole, as a raw shader view the
 * shaders read uniform buffers from (the decompiler's
 * uniformBuffersFromCache). Uploads go into it at offsets, copies within it
 * go through a scratch buffer (Direct3D 11 copies only between two
 * resources), streamout is written by the shaders into a raw storage buffer
 * of its own (the decompiler's TF-via-SSBO) and copied in.
 *
 * Index data: a heap in one index buffer, with a copy of it in memory the
 * core writes indices into. An allocation lives until it is released (the
 * core keeps converted indices for later draws), its range of the buffer
 * written when the core uploads it. Granules of D3D11_INDEX_GRANULE octets,
 * found next-fit in a bitmap: nothing is allocated after init.
 *
 * Occlusion queries: a fixed pool, made at init.
 *
 * All of it on the thread that holds the context, as d3d11_device. */

#ifndef CEMU_D3D11_BUFFER_H
#define CEMU_D3D11_BUFFER_H

#include "d3d11_device.h"

#ifdef __cplusplus
extern "C" {
#endif

#define D3D11_INDEX_GRANULE 256u
#define D3D11_QUERIES 512u

typedef struct d3d11_buffers
{
   d3d11_device *d;
   ID3D11Buffer *cache;
   ID3D11ShaderResourceView *cache_srv;   /* the whole cache, raw */
   uint32_t cache_size;
   ID3D11Buffer *scratch;
   uint32_t scratch_size;
   ID3D11Buffer *streamout;
   ID3D11UnorderedAccessView *streamout_uav;  /* raw, as the shaders write it (TF-via-SSBO) */
   uint32_t streamout_size;
   /* the index heap */
   ID3D11Buffer *index;
   unsigned char *index_mem;
   uint32_t *index_used;                  /* a bit a granule */
   uint32_t *index_len;                   /* granules, at an allocation's first */
   uint32_t index_granules;
   uint32_t index_next;                   /* where the next search starts */
   uint32_t index_free;                   /* granules free */
   /* occlusion queries */
   ID3D11Query *query[D3D11_QUERIES];
   uint32_t query_free[D3D11_QUERIES];
   uint32_t query_free_count;
   uint32_t copies;                       /* context copies made, for the tests */
} d3d11_buffers;

/* The cache @cache_size octets long, a scratch of @scratch_size for copies
 * within it, a streamout buffer of @streamout_size and an index heap of
 * @index_size (rounded up to granules). False on failure, @b then empty. */
bool d3d11_buffers_init(d3d11_buffers *b, d3d11_device *d, uint32_t cache_size, uint32_t scratch_size,
      uint32_t streamout_size, uint32_t index_size);
void d3d11_buffers_free(d3d11_buffers *b);

/* @size octets of @data into the cache at @offset */
void d3d11_buffers_upload(d3d11_buffers *b, const void *data, uint32_t size, uint32_t offset);
/* @size octets of the cache from @src to @dst (ranges which may overlap) */
void d3d11_buffers_copy(d3d11_buffers *b, uint32_t src, uint32_t dst, uint32_t size);
/* @size octets of the streamout buffer from @src to the cache at @dst */
void d3d11_buffers_copy_streamout(d3d11_buffers *b, uint32_t src, uint32_t dst, uint32_t size);

/* @size octets of the index heap: their offset in the index buffer, where
 * the core writes the indices in d3d11_index_memory; ~0 when the heap has
 * no run that long */
uint32_t d3d11_index_reserve(d3d11_buffers *b, uint32_t size);
unsigned char *d3d11_index_memory(d3d11_buffers *b, uint32_t offset);
/* What was written into an allocation, @size octets of it, to the GPU */
void d3d11_index_upload(d3d11_buffers *b, uint32_t offset, uint32_t size);
void d3d11_index_release(d3d11_buffers *b, uint32_t offset);

/* A query from the pool, its index; ~0 when all are taken */
uint32_t d3d11_query_acquire(d3d11_buffers *b);
void d3d11_query_release(d3d11_buffers *b, uint32_t q);
void d3d11_query_begin(d3d11_buffers *b, uint32_t q);
void d3d11_query_end(d3d11_buffers *b, uint32_t q);
/* The samples that passed, once the GPU has them: false until then (never
 * flushing, never waiting) */
bool d3d11_query_result(d3d11_buffers *b, uint32_t q, uint64_t *samples);

#ifdef __cplusplus
}
#endif

#endif
