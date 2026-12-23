/* The Direct3D 11 renderer's buffers (d3d11_buffer.h). C89. */

#include <stdlib.h>
#include <string.h>

#include "d3d11_buffer.h"

static ID3D11Buffer *buffer_make(ID3D11Device *dev, uint32_t size, UINT bind, UINT misc)
{
   D3D11_BUFFER_DESC desc;
   ID3D11Buffer *buf = NULL;
   memset(&desc, 0, sizeof(desc));
   desc.ByteWidth = size;
   desc.Usage = D3D11_USAGE_DEFAULT;
   desc.BindFlags = bind;
   desc.MiscFlags = misc;
   if (FAILED(ID3D11Device_CreateBuffer(dev, &desc, NULL, &buf)))
      return NULL;
   return buf;
}

static void buffer_copy(d3d11_buffers *b, ID3D11Buffer *dst, uint32_t dst_offset, ID3D11Buffer *src,
      uint32_t src_offset, uint32_t size)
{
   D3D11_BOX box;
   box.left = src_offset;
   box.right = src_offset + size;
   box.top = 0;
   box.bottom = 1;
   box.front = 0;
   box.back = 1;
   ID3D11DeviceContext1_CopySubresourceRegion(d3d11_device_context(b->d), (ID3D11Resource *)dst, 0,
         dst_offset, 0, 0, (ID3D11Resource *)src, 0, &box);
   b->copies++;
}

bool d3d11_buffers_init(d3d11_buffers *b, d3d11_device *d, uint32_t cache_size, uint32_t scratch_size,
      uint32_t streamout_size, uint32_t index_size)
{
   ID3D11Device *dev = d3d11_device_get(d);
   D3D11_SHADER_RESOURCE_VIEW_DESC srv;
   D3D11_QUERY_DESC qd;
   uint32_t i;
   memset(b, 0, sizeof(*b));
   b->d = d;
   /* a raw view counts 4-octet elements */
   b->cache_size = (cache_size + 3u) & ~3u;
   b->scratch_size = scratch_size;
   b->index_granules = (index_size + D3D11_INDEX_GRANULE - 1) / D3D11_INDEX_GRANULE;
   b->cache = buffer_make(dev, b->cache_size, D3D11_BIND_VERTEX_BUFFER | D3D11_BIND_SHADER_RESOURCE,
         D3D11_RESOURCE_MISC_BUFFER_ALLOW_RAW_VIEWS);
   b->scratch = buffer_make(dev, scratch_size, 0, 0);
   b->streamout_size = (streamout_size + 3u) & ~3u;
   b->streamout = buffer_make(dev, b->streamout_size, D3D11_BIND_UNORDERED_ACCESS, D3D11_RESOURCE_MISC_BUFFER_ALLOW_RAW_VIEWS);
   b->index = buffer_make(dev, b->index_granules * D3D11_INDEX_GRANULE, D3D11_BIND_INDEX_BUFFER, 0);
   b->index_mem = (unsigned char *)malloc((size_t)b->index_granules * D3D11_INDEX_GRANULE);
   b->index_used = (uint32_t *)calloc((b->index_granules + 31) / 32, sizeof(uint32_t));
   b->index_len = (uint32_t *)calloc(b->index_granules, sizeof(uint32_t));
   b->index_free = b->index_granules;
   if (!b->cache || !b->scratch || !b->streamout || !b->index || !b->index_mem || !b->index_used
         || !b->index_len || !b->index_granules)
   {
      d3d11_buffers_free(b);
      return false;
   }
   memset(&srv, 0, sizeof(srv));
   srv.Format = DXGI_FORMAT_R32_TYPELESS;
   srv.ViewDimension = D3D11_SRV_DIMENSION_BUFFEREX;
   srv.BufferEx.FirstElement = 0;
   srv.BufferEx.NumElements = b->cache_size / 4;
   srv.BufferEx.Flags = D3D11_BUFFEREX_SRV_FLAG_RAW;
   if (FAILED(ID3D11Device_CreateShaderResourceView(dev, (ID3D11Resource *)b->cache, &srv, &b->cache_srv)))
   {
      b->cache_srv = NULL;
      d3d11_buffers_free(b);
      return false;
   }
   {
      D3D11_UNORDERED_ACCESS_VIEW_DESC uav;
      memset(&uav, 0, sizeof(uav));
      uav.Format = DXGI_FORMAT_R32_TYPELESS;
      uav.ViewDimension = D3D11_UAV_DIMENSION_BUFFER;
      uav.Buffer.NumElements = b->streamout_size / 4;
      uav.Buffer.Flags = D3D11_BUFFER_UAV_FLAG_RAW;
      if (FAILED(ID3D11Device_CreateUnorderedAccessView(dev, (ID3D11Resource *)b->streamout, &uav, &b->streamout_uav)))
      {
         b->streamout_uav = NULL;
         d3d11_buffers_free(b);
         return false;
      }
   }
   memset(&qd, 0, sizeof(qd));
   qd.Query = D3D11_QUERY_OCCLUSION;
   for (i = 0; i < D3D11_QUERIES; i++)
   {
      if (FAILED(ID3D11Device_CreateQuery(dev, &qd, &b->query[i])))
      {
         b->query[i] = NULL;
         d3d11_buffers_free(b);
         return false;
      }
      /* taken from the top: the first query first */
      b->query_free[i] = D3D11_QUERIES - 1 - i;
   }
   b->query_free_count = D3D11_QUERIES;
   return true;
}

void d3d11_buffers_free(d3d11_buffers *b)
{
   uint32_t i;
   for (i = 0; i < D3D11_QUERIES; i++)
      if (b->query[i])
         ID3D11Query_Release(b->query[i]);
   if (b->cache_srv)
      ID3D11ShaderResourceView_Release(b->cache_srv);
   if (b->cache)
      ID3D11Buffer_Release(b->cache);
   if (b->scratch)
      ID3D11Buffer_Release(b->scratch);
   if (b->streamout_uav)
      ID3D11UnorderedAccessView_Release(b->streamout_uav);
   if (b->streamout)
      ID3D11Buffer_Release(b->streamout);
   if (b->index)
      ID3D11Buffer_Release(b->index);
   free(b->index_mem);
   free(b->index_used);
   free(b->index_len);
   memset(b, 0, sizeof(*b));
}

void d3d11_buffers_upload(d3d11_buffers *b, const void *data, uint32_t size, uint32_t offset)
{
   D3D11_BOX box;
   if (!size || offset >= b->cache_size || size > b->cache_size - offset)
      return;
   box.left = offset;
   box.right = offset + size;
   box.top = 0;
   box.bottom = 1;
   box.front = 0;
   box.back = 1;
   ID3D11DeviceContext1_UpdateSubresource(d3d11_device_context(b->d), (ID3D11Resource *)b->cache, 0, &box,
         data, size, size);
}

void d3d11_buffers_copy(d3d11_buffers *b, uint32_t src, uint32_t dst, uint32_t size)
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
      buffer_copy(b, b->scratch, 0, b->cache, src + at, n);
      buffer_copy(b, b->cache, dst + at, b->scratch, 0, n);
   }
}

void d3d11_buffers_copy_streamout(d3d11_buffers *b, uint32_t src, uint32_t dst, uint32_t size)
{
   if (!size || src >= b->streamout_size || dst >= b->cache_size || size > b->streamout_size - src
         || size > b->cache_size - dst)
      return;
   buffer_copy(b, b->cache, dst, b->streamout, src, size);
}

/* ---- the index heap ---- */

static bool granule_used(const d3d11_buffers *b, uint32_t g)
{
   return (b->index_used[g >> 5] >> (g & 31)) & 1u;
}

static void granules_mark(d3d11_buffers *b, uint32_t first, uint32_t count, bool used)
{
   uint32_t g;
   for (g = first; g < first + count; g++)
   {
      if (used)
         b->index_used[g >> 5] |= 1u << (g & 31);
      else
         b->index_used[g >> 5] &= ~(1u << (g & 31));
   }
}

/* The first run of @n free granules in [@from, @to), ~0 where none */
static uint32_t granules_find(const d3d11_buffers *b, uint32_t from, uint32_t to, uint32_t n)
{
   uint32_t g = from, start = from, run = 0;
   while (g < to)
   {
      if (!(g & 31) && b->index_used[g >> 5] == 0xffffffffu)
      {
         g += 32;
         start = g;
         run = 0;
         continue;
      }
      if (granule_used(b, g))
      {
         g++;
         start = g;
         run = 0;
         continue;
      }
      g++;
      if (++run == n)
         return start;
   }
   return ~0u;
}

uint32_t d3d11_index_reserve(d3d11_buffers *b, uint32_t size)
{
   const uint32_t n = (size + D3D11_INDEX_GRANULE - 1) / D3D11_INDEX_GRANULE;
   uint32_t g;
   if (!n || n > b->index_free)
      return ~0u;
   g = granules_find(b, b->index_next, b->index_granules, n);
   if (g == ~0u)
      g = granules_find(b, 0, b->index_next + n - 1 < b->index_granules ? b->index_next + n - 1 : b->index_granules, n);
   if (g == ~0u)
      return ~0u;
   granules_mark(b, g, n, true);
   b->index_len[g] = n;
   b->index_free -= n;
   b->index_next = g + n < b->index_granules ? g + n : 0;
   return g * D3D11_INDEX_GRANULE;
}

unsigned char *d3d11_index_memory(d3d11_buffers *b, uint32_t offset)
{
   return b->index_mem + offset;
}

void d3d11_index_upload(d3d11_buffers *b, uint32_t offset, uint32_t size)
{
   D3D11_BOX box;
   const uint32_t g = offset / D3D11_INDEX_GRANULE;
   if (!size || g >= b->index_granules || !b->index_len[g] || size > b->index_len[g] * D3D11_INDEX_GRANULE)
      return;
   box.left = offset;
   box.right = offset + size;
   box.top = 0;
   box.bottom = 1;
   box.front = 0;
   box.back = 1;
   ID3D11DeviceContext1_UpdateSubresource(d3d11_device_context(b->d), (ID3D11Resource *)b->index, 0, &box,
         b->index_mem + offset, size, size);
}

void d3d11_index_release(d3d11_buffers *b, uint32_t offset)
{
   const uint32_t g = offset / D3D11_INDEX_GRANULE;
   uint32_t n;
   if (g >= b->index_granules || !b->index_len[g])
      return;
   n = b->index_len[g];
   granules_mark(b, g, n, false);
   b->index_len[g] = 0;
   b->index_free += n;
}

/* ---- occlusion queries ---- */

uint32_t d3d11_query_acquire(d3d11_buffers *b)
{
   if (!b->query_free_count)
      return ~0u;
   return b->query_free[--b->query_free_count];
}

void d3d11_query_release(d3d11_buffers *b, uint32_t q)
{
   if (q < D3D11_QUERIES && b->query_free_count < D3D11_QUERIES)
      b->query_free[b->query_free_count++] = q;
}

void d3d11_query_begin(d3d11_buffers *b, uint32_t q)
{
   ID3D11DeviceContext1_Begin(d3d11_device_context(b->d), (ID3D11Asynchronous *)b->query[q]);
}

void d3d11_query_end(d3d11_buffers *b, uint32_t q)
{
   ID3D11DeviceContext1_End(d3d11_device_context(b->d), (ID3D11Asynchronous *)b->query[q]);
}

bool d3d11_query_result(d3d11_buffers *b, uint32_t q, uint64_t *samples)
{
   UINT64 n = 0;
   if (ID3D11DeviceContext1_GetData(d3d11_device_context(b->d), (ID3D11Asynchronous *)b->query[q], &n,
         sizeof(n), D3D11_ASYNC_GETDATA_DONOTFLUSH) != S_OK)
      return false;
   *samples = n;
   return true;
}
