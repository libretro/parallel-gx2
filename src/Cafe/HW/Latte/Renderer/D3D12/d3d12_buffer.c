/* The Direct3D 12 renderer's buffers (d3d12_buffer.h). C89. */

#include <stdlib.h>
#include <string.h>

#include "d3d12_buffer.h"

/* (the most one upload takes of the ring at a time: the rest left for what
 * else the list writes) */
#define UPLOAD_PIECE (64u * 1024u)

static ID3D12Resource *buffer_make(ID3D12Device *dev, D3D12_HEAP_TYPE type, uint32_t size,
      D3D12_RESOURCE_FLAGS flags, D3D12_RESOURCE_STATES state)
{
   D3D12_HEAP_PROPERTIES hp;
   D3D12_RESOURCE_DESC rd;
   ID3D12Resource *r = NULL;
   memset(&hp, 0, sizeof(hp));
   hp.Type = type;
   memset(&rd, 0, sizeof(rd));
   rd.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
   rd.Width = size;
   rd.Height = 1;
   rd.DepthOrArraySize = 1;
   rd.MipLevels = 1;
   rd.SampleDesc.Count = 1;
   rd.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
   rd.Flags = flags;
   if (FAILED(ID3D12Device_CreateCommittedResource(dev, &hp, D3D12_HEAP_FLAG_NONE, &rd, state, NULL,
         &IID_ID3D12Resource, (void **)&r)))
      return NULL;
   return r;
}

static void buffer_copy(d3d12_buffers *b, ID3D12Resource *dst, uint32_t dst_offset, ID3D12Resource *src,
      uint64_t src_offset, uint32_t size)
{
   ID3D12GraphicsCommandList_CopyBufferRegion(d3d12_device_list(b->d), dst, dst_offset, src, src_offset, size);
   b->copies++;
}

bool d3d12_buffers_init(d3d12_buffers *b, d3d12_device *d, uint32_t cache_size, uint32_t scratch_size,
      uint32_t streamout_size, uint32_t index_size)
{
   ID3D12Device *dev = d3d12_device_get(d);
   D3D12_QUERY_HEAP_DESC qd;
   D3D12_RANGE none;
   uint32_t i, granules;
   memset(b, 0, sizeof(*b));
   b->d = d;
   b->cache_srv = b->streamout_uav = ~0u;
   /* a raw view counts 4-octet elements */
   b->cache_size = (cache_size + 3u) & ~3u;
   b->scratch_size = scratch_size;
   b->streamout_size = (streamout_size + 3u) & ~3u;
   granules = (index_size + D3D12_INDEX_GRANULE - 1) / D3D12_INDEX_GRANULE;
   b->cache_state = D3D12_RESOURCE_STATE_COPY_DEST;
   b->cache = buffer_make(dev, D3D12_HEAP_TYPE_DEFAULT, b->cache_size, D3D12_RESOURCE_FLAG_NONE, b->cache_state);
   b->scratch_state = D3D12_RESOURCE_STATE_COPY_DEST;
   b->scratch = buffer_make(dev, D3D12_HEAP_TYPE_DEFAULT, scratch_size, D3D12_RESOURCE_FLAG_NONE, b->scratch_state);
   b->streamout_state = D3D12_RESOURCE_STATE_UNORDERED_ACCESS;
   b->streamout = buffer_make(dev, D3D12_HEAP_TYPE_DEFAULT, b->streamout_size,
         D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS, b->streamout_state);
   b->index = granules ? buffer_make(dev, D3D12_HEAP_TYPE_UPLOAD, granules * D3D12_INDEX_GRANULE,
         D3D12_RESOURCE_FLAG_NONE, D3D12_RESOURCE_STATE_GENERIC_READ) : NULL;
   b->index_released = calloc(granules ? granules : 1, sizeof(*b->index_released));
   b->query_results = buffer_make(dev, D3D12_HEAP_TYPE_READBACK, D3D12_QUERIES * 8, D3D12_RESOURCE_FLAG_NONE,
         D3D12_RESOURCE_STATE_COPY_DEST);
   memset(&qd, 0, sizeof(qd));
   qd.Type = D3D12_QUERY_HEAP_TYPE_OCCLUSION;
   qd.Count = D3D12_QUERIES;
   if (FAILED(ID3D12Device_CreateQueryHeap(dev, &qd, &IID_ID3D12QueryHeap, (void **)&b->queries)))
      b->queries = NULL;
   none.Begin = none.End = 0;
   if (!b->cache || !b->scratch || !b->streamout || !b->index || !b->index_released || !b->query_results
         || !b->queries || !granule_heap_init(&b->index_heap, granules)
         || FAILED(ID3D12Resource_Map(b->index, 0, &none, (void **)&b->index_mem))
         || FAILED(ID3D12Resource_Map(b->query_results, 0, NULL, (void **)&b->query_mem)))
   {
      d3d12_buffers_free(b);
      return false;
   }
   b->cache_gpu = ID3D12Resource_GetGPUVirtualAddress(b->cache);
   b->index_gpu = ID3D12Resource_GetGPUVirtualAddress(b->index);
   b->cache_srv = d3d12_slot_alloc(d, D3D12_HEAP_VIEWS);
   b->streamout_uav = d3d12_slot_alloc(d, D3D12_HEAP_VIEWS);
   if (b->cache_srv == ~0u || b->streamout_uav == ~0u)
   {
      d3d12_buffers_free(b);
      return false;
   }
   {
      D3D12_SHADER_RESOURCE_VIEW_DESC srv;
      D3D12_UNORDERED_ACCESS_VIEW_DESC uav;
      memset(&srv, 0, sizeof(srv));
      srv.Format = DXGI_FORMAT_R32_TYPELESS;
      srv.ViewDimension = D3D12_SRV_DIMENSION_BUFFER;
      srv.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
      srv.Buffer.NumElements = b->cache_size / 4;
      srv.Buffer.Flags = D3D12_BUFFER_SRV_FLAG_RAW;
      ID3D12Device_CreateShaderResourceView(dev, b->cache, &srv, d3d12_slot_cpu(d, D3D12_HEAP_VIEWS, b->cache_srv));
      memset(&uav, 0, sizeof(uav));
      uav.Format = DXGI_FORMAT_R32_TYPELESS;
      uav.ViewDimension = D3D12_UAV_DIMENSION_BUFFER;
      uav.Buffer.NumElements = b->streamout_size / 4;
      uav.Buffer.Flags = D3D12_BUFFER_UAV_FLAG_RAW;
      ID3D12Device_CreateUnorderedAccessView(dev, b->streamout, NULL, &uav,
            d3d12_slot_cpu(d, D3D12_HEAP_VIEWS, b->streamout_uav));
   }
   for (i = 0; i < D3D12_QUERIES; i++)
      /* taken from the top: the first query first */
      b->query_free[i] = D3D12_QUERIES - 1 - i;
   b->query_free_count = D3D12_QUERIES;
   return true;
}

void d3d12_buffers_free(d3d12_buffers *b)
{
   d3d12_device *d = b->d;
   if (!d)
      return;
   if (b->cache_srv != ~0u)
      d3d12_slot_free(d, D3D12_HEAP_VIEWS, b->cache_srv);
   if (b->streamout_uav != ~0u)
      d3d12_slot_free(d, D3D12_HEAP_VIEWS, b->streamout_uav);
   /* (the GPU may still be on them: let go of once it is done) */
   d3d12_device_release(d, (IUnknown *)b->cache);
   d3d12_device_release(d, (IUnknown *)b->scratch);
   d3d12_device_release(d, (IUnknown *)b->streamout);
   d3d12_device_release(d, (IUnknown *)b->index);
   d3d12_device_release(d, (IUnknown *)b->query_results);
   d3d12_device_release(d, (IUnknown *)b->queries);
   free(b->index_released);
   granule_heap_free(&b->index_heap);
   memset(b, 0, sizeof(*b));
}

void d3d12_buffers_upload(d3d12_buffers *b, const void *data, uint32_t size, uint32_t offset)
{
   const unsigned char *p = (const unsigned char *)data;
   d3d12_upload u;
   uint32_t n;
   if (!size || offset >= b->cache_size || size > b->cache_size - offset)
      return;
   while (size)
   {
      n = size < UPLOAD_PIECE ? size : UPLOAD_PIECE;
      if (!d3d12_upload_alloc(b->d, n, 16, &u))
      {
         /* the ring the list's: submitted, and room again once the GPU
          * gets past what it had */
         d3d12_device_submit(b->d);
         if (!d3d12_upload_alloc(b->d, n, 16, &u))
            return;
      }
      memcpy(u.cpu, p, n);
      d3d12_transition(b->d, b->cache, &b->cache_state, D3D12_RESOURCE_STATE_COPY_DEST);
      buffer_copy(b, b->cache, offset, u.buffer, u.offset, n);
      p += n;
      offset += n;
      size -= n;
   }
}

/* Two buffers moved at once (one barrier call) */
static void transition2(d3d12_buffers *b, ID3D12Resource *r0, D3D12_RESOURCE_STATES *s0, D3D12_RESOURCE_STATES t0,
      ID3D12Resource *r1, D3D12_RESOURCE_STATES *s1, D3D12_RESOURCE_STATES t1)
{
   D3D12_RESOURCE_BARRIER bar[2];
   UINT n = 0;
   memset(bar, 0, sizeof(bar));
   if (*s0 != t0)
   {
      bar[n].Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
      bar[n].Transition.pResource = r0;
      bar[n].Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
      bar[n].Transition.StateBefore = *s0;
      bar[n].Transition.StateAfter = t0;
      n++;
      *s0 = t0;
   }
   if (*s1 != t1)
   {
      bar[n].Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
      bar[n].Transition.pResource = r1;
      bar[n].Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
      bar[n].Transition.StateBefore = *s1;
      bar[n].Transition.StateAfter = t1;
      n++;
      *s1 = t1;
   }
   if (n)
      ID3D12GraphicsCommandList_ResourceBarrier(d3d12_device_list(b->d), n, bar);
}

void d3d12_buffers_copy(d3d12_buffers *b, uint32_t src, uint32_t dst, uint32_t size)
{
   uint32_t done, n, at;
   if (!size || src == dst || src >= b->cache_size || dst >= b->cache_size
         || size > b->cache_size - src || size > b->cache_size - dst)
      return;
   /* a piece at a time: from the back where the destination is ahead of
    * the source in it, so that no piece overwrites what is still to go */
   for (done = 0; done < size; done += n)
   {
      n = size - done < b->scratch_size ? size - done : b->scratch_size;
      at = dst > src ? size - done - n : done;
      transition2(b, b->cache, &b->cache_state, D3D12_RESOURCE_STATE_COPY_SOURCE,
            b->scratch, &b->scratch_state, D3D12_RESOURCE_STATE_COPY_DEST);
      buffer_copy(b, b->scratch, 0, b->cache, src + at, n);
      transition2(b, b->cache, &b->cache_state, D3D12_RESOURCE_STATE_COPY_DEST,
            b->scratch, &b->scratch_state, D3D12_RESOURCE_STATE_COPY_SOURCE);
      buffer_copy(b, b->cache, dst + at, b->scratch, 0, n);
   }
}

void d3d12_buffers_copy_streamout(d3d12_buffers *b, uint32_t src, uint32_t dst, uint32_t size)
{
   if (!size || src >= b->streamout_size || dst >= b->cache_size || size > b->streamout_size - src
         || size > b->cache_size - dst)
      return;
   transition2(b, b->cache, &b->cache_state, D3D12_RESOURCE_STATE_COPY_DEST,
         b->streamout, &b->streamout_state, D3D12_RESOURCE_STATE_COPY_SOURCE);
   buffer_copy(b, b->cache, dst, b->streamout, src, size);
}

void d3d12_buffers_for_draw(d3d12_buffers *b)
{
   transition2(b, b->cache, &b->cache_state, D3D12_CACHE_READ,
         b->streamout, &b->streamout_state, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
}

/* ---- the index heap ---- */

/* The releases the GPU is done with, their granules free again */
static void index_reclaim(d3d12_buffers *b)
{
   const uint32_t cap = b->index_heap.granules;
   uint64_t done;
   if (!b->index_released_count)
      return;
   done = d3d12_device_completed(b->d);
   while (b->index_released_count && b->index_released[b->index_released_first].fence <= done)
   {
      granule_heap_release(&b->index_heap, b->index_released[b->index_released_first].granule);
      b->index_released_first = (b->index_released_first + 1) % cap;
      b->index_released_count--;
   }
}

uint32_t d3d12_index_reserve(d3d12_buffers *b, uint32_t size)
{
   const uint32_t n = (size + D3D12_INDEX_GRANULE - 1) / D3D12_INDEX_GRANULE;
   uint32_t g;
   index_reclaim(b);
   g = granule_heap_reserve(&b->index_heap, n);
   return g == ~0u ? ~0u : g * D3D12_INDEX_GRANULE;
}

unsigned char *d3d12_index_memory(d3d12_buffers *b, uint32_t offset)
{
   return b->index_mem + offset;
}

void d3d12_index_release(d3d12_buffers *b, uint32_t offset)
{
   const uint32_t cap = b->index_heap.granules;
   const uint32_t g = offset / D3D12_INDEX_GRANULE;
   if (offset % D3D12_INDEX_GRANULE || !granule_heap_length(&b->index_heap, g))
      return;
   /* (no more releases pending than allocations there can be) */
   b->index_released[(b->index_released_first + b->index_released_count) % cap].granule = g;
   b->index_released[(b->index_released_first + b->index_released_count) % cap].fence = d3d12_device_retire(b->d);
   b->index_released_count++;
}

/* ---- occlusion queries ---- */

uint32_t d3d12_query_acquire(d3d12_buffers *b)
{
   uint32_t q;
   if (!b->query_free_count)
      return ~0u;
   q = b->query_free[--b->query_free_count];
   b->query_ready[q] = 0;
   return q;
}

void d3d12_query_release(d3d12_buffers *b, uint32_t q)
{
   if (q < D3D12_QUERIES && b->query_free_count < D3D12_QUERIES)
      b->query_free[b->query_free_count++] = q;
}

void d3d12_query_begin(d3d12_buffers *b, uint32_t q)
{
   if (q < D3D12_QUERIES)
      ID3D12GraphicsCommandList_BeginQuery(d3d12_device_list(b->d), b->queries, D3D12_QUERY_TYPE_OCCLUSION, q);
}

void d3d12_query_end(d3d12_buffers *b, uint32_t q)
{
   ID3D12GraphicsCommandList *l;
   if (q >= D3D12_QUERIES)
      return;
   l = d3d12_device_list(b->d);
   ID3D12GraphicsCommandList_EndQuery(l, b->queries, D3D12_QUERY_TYPE_OCCLUSION, q);
   ID3D12GraphicsCommandList_ResolveQueryData(l, b->queries, D3D12_QUERY_TYPE_OCCLUSION, q, 1,
         b->query_results, (UINT64)q * 8);
   b->query_ready[q] = d3d12_device_pending(b->d);
}

bool d3d12_query_result(d3d12_buffers *b, uint32_t q, uint64_t *samples)
{
   if (q >= D3D12_QUERIES || !b->query_ready[q] || d3d12_device_completed(b->d) < b->query_ready[q])
      return false;
   *samples = b->query_mem[q];
   return true;
}
