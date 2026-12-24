/* The deko3d renderer's buffers (dk_buffer.h). C89. */

#include <stdlib.h>
#include <string.h>

#include "dk_buffer.h"

/* the largest piece of an upload or copy the data ring takes at a time */
static uint32_t piece_size(const dk_buffers *b)
{
   return dk_data_capacity(b->d) / 8;
}

static bool alloc_piece(dk_buffers *b, uint32_t size, dk_alloc *out)
{
   if (dk_data_alloc(b->d, size, 256, out))
      return true;
   /* the ring full of what was recorded: submitted, and asked again */
   dk_device_submit(b->d);
   return dk_data_alloc(b->d, size, 256, out);
}

bool dk_buffers_init(dk_buffers *b, dk_device *d, uint32_t cache_size, uint32_t streamout_size, uint32_t index_size)
{
   uint32_t granules, i;
   memset(b, 0, sizeof(*b));
   b->d = d;
   b->cache_size = cache_size;
   b->cache = dk_device_block(d, cache_size, DkMemBlockFlags_GpuCached | DkMemBlockFlags_ZeroFillInit);
   b->streamout_size = streamout_size ? streamout_size : 4;
   b->streamout = dk_device_block(d, b->streamout_size, DkMemBlockFlags_GpuCached);
   granules = (index_size + DK_INDEX_GRANULE - 1) / DK_INDEX_GRANULE;
   b->index = dk_device_block(d, granules * DK_INDEX_GRANULE, DkMemBlockFlags_CpuUncached | DkMemBlockFlags_GpuCached);
   b->queries = dk_device_block(d, DK_QUERIES * 32, DkMemBlockFlags_CpuUncached | DkMemBlockFlags_GpuCached | DkMemBlockFlags_ZeroFillInit);
   b->index_released = calloc(granules ? granules : 1, sizeof(*b->index_released));
   b->index_released_cap = granules;
   if (!b->cache || !b->streamout || !b->index || !b->queries || !b->index_released
         || !granule_heap_init(&b->index_heap, granules))
   {
      dk_buffers_free(b);
      return false;
   }
   b->cache_gpu = dkMemBlockGetGpuAddr(b->cache);
   b->streamout_gpu = dkMemBlockGetGpuAddr(b->streamout);
   b->index_cpu = (unsigned char *)dkMemBlockGetCpuAddr(b->index);
   b->index_gpu = dkMemBlockGetGpuAddr(b->index);
   b->query_mem = (const uint64_t *)dkMemBlockGetCpuAddr(b->queries);
   b->query_gpu = dkMemBlockGetGpuAddr(b->queries);
   for (i = DK_QUERIES; i > 0; i--)
      b->query_free[b->query_free_count++] = i - 1;
   return true;
}

void dk_buffers_free(dk_buffers *b)
{
   if (b->cache)
      dkMemBlockDestroy(b->cache);
   if (b->streamout)
      dkMemBlockDestroy(b->streamout);
   if (b->index)
      dkMemBlockDestroy(b->index);
   if (b->queries)
      dkMemBlockDestroy(b->queries);
   granule_heap_free(&b->index_heap);
   free(b->index_released);
   memset(b, 0, sizeof(*b));
}

void dk_buffers_upload(dk_buffers *b, const void *data, uint32_t size, uint32_t offset)
{
   const unsigned char *p = (const unsigned char *)data;
   const uint32_t piece = piece_size(b);
   if (!b->cache || offset >= b->cache_size)
      return;
   if (size > b->cache_size - offset)
      size = b->cache_size - offset;
   while (size)
   {
      const uint32_t n = size < piece ? size : piece;
      dk_alloc a;
      if (!alloc_piece(b, n, &a))
         return;
      memcpy(a.cpu, p, n);
      dkCmdBufCopyBuffer(dk_device_cmd(b->d), a.gpu, b->cache_gpu + offset, n);
      b->copies++;
      p += n;
      offset += n;
      size -= n;
   }
   dk_device_transfer(b->d);
}

/* @size octets from @src to @dst of the GPU's memory, by way of the data
 * ring where they overlap: in pieces from the end where @dst is past @src */
static void copy_range(dk_buffers *b, DkGpuAddr src, DkGpuAddr dst, uint32_t size)
{
   const uint32_t piece = piece_size(b);
   const bool overlap = src < dst + size && dst < src + size;
   DkCmdBuf cmd;
   if (!size || src == dst)
      return;
   if (!overlap)
   {
      dkCmdBufCopyBuffer(dk_device_cmd(b->d), src, dst, size);
      b->copies++;
      dk_device_transfer(b->d);
      return;
   }
   while (size)
   {
      const uint32_t n = size < piece ? size : piece;
      const uint32_t at = dst > src ? size - n : 0;
      dk_alloc a;
      if (!alloc_piece(b, n, &a))
         return;
      cmd = dk_device_cmd(b->d);
      dkCmdBufCopyBuffer(cmd, src + at, a.gpu, n);
      dkCmdBufBarrier(cmd, DkBarrier_Full, 0);
      dkCmdBufCopyBuffer(cmd, a.gpu, dst + at, n);
      dkCmdBufBarrier(cmd, DkBarrier_Full, 0);
      b->copies += 2;
      if (dst < src)
      {
         src += n;
         dst += n;
      }
      size -= n;
   }
   dk_device_transfer(b->d);
}

void dk_buffers_copy(dk_buffers *b, uint32_t src, uint32_t dst, uint32_t size)
{
   if (!b->cache || src >= b->cache_size || dst >= b->cache_size)
      return;
   if (size > b->cache_size - src)
      size = b->cache_size - src;
   if (size > b->cache_size - dst)
      size = b->cache_size - dst;
   copy_range(b, b->cache_gpu + src, b->cache_gpu + dst, size);
}

void dk_buffers_copy_streamout(dk_buffers *b, uint32_t src, uint32_t dst, uint32_t size)
{
   if (!b->cache || src >= b->streamout_size || dst >= b->cache_size)
      return;
   if (size > b->streamout_size - src)
      size = b->streamout_size - src;
   if (size > b->cache_size - dst)
      size = b->cache_size - dst;
   /* what the shaders wrote, done before it is read */
   dkCmdBufBarrier(dk_device_cmd(b->d), DkBarrier_Full, 0);
   copy_range(b, b->streamout_gpu + src, b->cache_gpu + dst, size);
}

static void index_reclaim(dk_buffers *b)
{
   const uint64_t done = dk_device_completed(b->d);
   while (b->index_released_count && b->index_released[b->index_released_first].value <= done)
   {
      granule_heap_release(&b->index_heap, b->index_released[b->index_released_first].granule);
      b->index_released_first = (b->index_released_first + 1) % b->index_released_cap;
      b->index_released_count--;
   }
}

uint32_t dk_index_reserve(dk_buffers *b, uint32_t size)
{
   const uint32_t n = (size + DK_INDEX_GRANULE - 1) / DK_INDEX_GRANULE;
   uint32_t g;
   if (!b->index || !n)
      return ~0u;
   g = granule_heap_reserve(&b->index_heap, n);
   if (g == ~0u)
   {
      index_reclaim(b);
      g = granule_heap_reserve(&b->index_heap, n);
   }
   return g == ~0u ? ~0u : g * DK_INDEX_GRANULE;
}

unsigned char *dk_index_memory(dk_buffers *b, uint32_t offset)
{
   return b->index_cpu + offset;
}

DkGpuAddr dk_index_address(const dk_buffers *b, uint32_t offset)
{
   return b->index_gpu + offset;
}

void dk_index_release(dk_buffers *b, uint32_t offset)
{
   uint32_t at;
   if (!b->index || offset == ~0u)
      return;
   if (b->index_released_count == b->index_released_cap)
      index_reclaim(b);
   if (b->index_released_count == b->index_released_cap)
   {
      /* every granule's release waiting: the oldest waited for */
      dk_device_wait(b->d, b->index_released[b->index_released_first].value);
      index_reclaim(b);
   }
   at = (b->index_released_first + b->index_released_count) % b->index_released_cap;
   b->index_released[at].granule = offset / DK_INDEX_GRANULE;
   b->index_released[at].value = dk_device_retire(b->d);
   b->index_released_count++;
}

uint32_t dk_query_acquire(dk_buffers *b)
{
   uint32_t q;
   if (!b->query_free_count)
      return ~0u;
   q = b->query_free[--b->query_free_count];
   b->query_ready[q] = 0;
   return q;
}

void dk_query_release(dk_buffers *b, uint32_t q)
{
   if (q < DK_QUERIES && b->query_free_count < DK_QUERIES)
      b->query_free[b->query_free_count++] = q;
}

void dk_query_begin(dk_buffers *b, uint32_t q)
{
   if (q >= DK_QUERIES)
      return;
   b->query_ready[q] = 0;
   dkCmdBufReportCounter(dk_device_cmd(b->d), DkCounter_SamplesPassed, b->query_gpu + q * 32);
}

void dk_query_end(dk_buffers *b, uint32_t q)
{
   if (q >= DK_QUERIES)
      return;
   dkCmdBufReportCounter(dk_device_cmd(b->d), DkCounter_SamplesPassed, b->query_gpu + q * 32 + 16);
   b->query_ready[q] = dk_device_retire(b->d);
}

bool dk_query_result(dk_buffers *b, uint32_t q, uint64_t *samples)
{
   const uint64_t *r;
   if (q >= DK_QUERIES || !b->query_ready[q] || dk_device_completed(b->d) < b->query_ready[q])
      return false;
   /* each report: the counter, then the time it was taken */
   r = b->query_mem + q * 4;
   *samples = r[2] >= r[0] ? r[2] - r[0] : 0;
   return true;
}
