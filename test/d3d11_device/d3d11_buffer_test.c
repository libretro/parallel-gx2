/* The Direct3D 11 renderer's buffers (d3d11_buffer.c), read back from the
 * GPU against a copy kept here:
 *  - the cache: random uploads and copies within it - longer than the
 *    scratch, overlapping either way - and streamout copied in;
 *  - the index heap: random reserves and releases, none overlapping another
 *    or out of the heap, every free granule found again (a full heap
 *    refused, emptied it gives all of it as one), what is uploaded in the
 *    index buffer;
 *  - occlusion queries: the pool taken whole and given back, a query's
 *    result reached without the pool waiting.
 * C89. */

#define COBJMACROS
#include <windows.h>
#include <d3d11.h>
#include <d3d11_1.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "Cafe/HW/Latte/Renderer/D3D11/d3d11_buffer.h"

static int s_fails;
#define UCHECK(x) do { if (!(x)) { printf("%s:%d: CHECK(%s)\n", __FILE__, __LINE__, #x); s_fails++; } } while (0)

static uint32_t s_seed = 4242;
static unsigned rnd(unsigned n)
{
   s_seed = s_seed * 1664525u + 1013904223u;
   return (s_seed >> 8) % n;
}

#define CACHE 65536u
#define SCRATCH 4096u
#define STREAMOUT 16384u
#define INDEX (64u * D3D11_INDEX_GRANULE)

static ID3D11Device *s_dev;
static ID3D11DeviceContext1 *s_ctx;

/* @size octets of @buf, through a staging copy */
static bool read_buffer(ID3D11Buffer *buf, uint32_t size, unsigned char *out)
{
   D3D11_BUFFER_DESC desc;
   D3D11_MAPPED_SUBRESOURCE map;
   ID3D11Buffer *staging = NULL;
   bool ok = false;
   memset(&desc, 0, sizeof(desc));
   desc.ByteWidth = size;
   desc.Usage = D3D11_USAGE_STAGING;
   desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
   if (FAILED(ID3D11Device_CreateBuffer(s_dev, &desc, NULL, &staging)))
      return false;
   ID3D11DeviceContext1_CopyResource(s_ctx, (ID3D11Resource *)staging, (ID3D11Resource *)buf);
   if (SUCCEEDED(ID3D11DeviceContext1_Map(s_ctx, (ID3D11Resource *)staging, 0, D3D11_MAP_READ, 0, &map)))
   {
      memcpy(out, map.pData, size);
      ID3D11DeviceContext1_Unmap(s_ctx, (ID3D11Resource *)staging, 0);
      ok = true;
   }
   ID3D11Buffer_Release(staging);
   return ok;
}

static void fill(unsigned char *p, uint32_t n)
{
   uint32_t i;
   for (i = 0; i < n; i++)
      p[i] = (unsigned char)rnd(256);
}

static void test_cache(d3d11_buffers *b)
{
   static unsigned char model[CACHE], got[CACHE], data[CACHE], so[STREAMOUT];
   D3D11_BOX box;
   int round, overlap_ahead = 0, overlap_behind = 0, long_copies = 0;
   fill(model, CACHE);
   d3d11_buffers_upload(b, model, CACHE, 0);
   for (round = 0; round < 300; round++)
   {
      const unsigned kind = rnd(3);
      uint32_t size = 1 + rnd(kind == 2 ? 3 * SCRATCH : 512);
      uint32_t src = rnd(CACHE - size), dst;
      if (kind == 0)
      {
         fill(data, size);
         d3d11_buffers_upload(b, data, size, src);
         memcpy(model + src, data, size);
         continue;
      }
      /* now and then overlapping the source */
      dst = rnd(2) ? rnd(CACHE - size) : (rnd(2) ? src + rnd(size) : src - (src < size ? src : rnd(size)));
      if (dst > CACHE - size)
         dst = CACHE - size;
      if (dst != src && dst < src + size && src < dst + size)
      {
         if (dst > src)
            overlap_ahead++;
         else
            overlap_behind++;
      }
      long_copies += size > SCRATCH;
      d3d11_buffers_copy(b, src, dst, size);
      memmove(model + dst, model + src, size);
   }
   /* streamout, written as the GPU would, copied in */
   fill(so, STREAMOUT);
   box.left = 0;
   box.right = STREAMOUT;
   box.top = box.front = 0;
   box.bottom = box.back = 1;
   ID3D11DeviceContext1_UpdateSubresource(s_ctx, (ID3D11Resource *)b->streamout, 0, &box, so, STREAMOUT, STREAMOUT);
   d3d11_buffers_copy_streamout(b, 1000, 30000, 5000);
   memcpy(model + 30000, so + 1000, 5000);
   /* out of range: nothing */
   d3d11_buffers_copy_streamout(b, STREAMOUT - 10, 0, 20);
   d3d11_buffers_copy(b, CACHE - 10, 0, 20);
   UCHECK(read_buffer(b->cache, CACHE, got));
   UCHECK(memcmp(got, model, CACHE) == 0);
   UCHECK(overlap_ahead > 0 && overlap_behind > 0 && long_copies > 0);
   UCHECK(b->cache_srv != NULL);
   printf("d3d11: 300 uploads and copies in the buffer cache (%d overlapping ahead, %d behind, %d longer than the scratch)\n",
         overlap_ahead, overlap_behind, long_copies);
}

static void test_index(d3d11_buffers *b)
{
   static unsigned char owner[INDEX / D3D11_INDEX_GRANULE];
   static unsigned char got[INDEX], want[INDEX];
   uint32_t off[40], len[40], sz[40];
   int live = 0, round, i, refused = 0;
   uint32_t g, o;
   memset(owner, 0, sizeof(owner));
   memset(want, 0, sizeof(want));
   for (round = 0; round < 2000; round++)
   {
      if (live < 40 && (live == 0 || rnd(3)))
      {
         const uint32_t size = 1 + rnd(6 * D3D11_INDEX_GRANULE);
         const uint32_t n = (size + D3D11_INDEX_GRANULE - 1) / D3D11_INDEX_GRANULE;
         o = d3d11_index_reserve(b, size);
         if (o == ~0u)
         {
            /* refused only where no run of n is free */
            uint32_t run = 0, best = 0;
            for (g = 0; g < INDEX / D3D11_INDEX_GRANULE; g++)
            {
               run = owner[g] ? 0 : run + 1;
               best = run > best ? run : best;
            }
            UCHECK(best < n);
            refused++;
            continue;
         }
         UCHECK(o % D3D11_INDEX_GRANULE == 0 && o + size <= INDEX);
         for (g = o / D3D11_INDEX_GRANULE; g < o / D3D11_INDEX_GRANULE + n && g < INDEX / D3D11_INDEX_GRANULE; g++)
         {
            UCHECK(!owner[g]);
            owner[g] = 1;
         }
         fill(d3d11_index_memory(b, o), size);
         d3d11_index_upload(b, o, size);
         memcpy(want + o, d3d11_index_memory(b, o), size);
         off[live] = o;
         len[live] = n;
         sz[live] = size;
         live++;
      }
      else
      {
         const int k = (int)rnd((unsigned)live);
         d3d11_index_release(b, off[k]);
         for (g = off[k] / D3D11_INDEX_GRANULE; g < off[k] / D3D11_INDEX_GRANULE + len[k]; g++)
            owner[g] = 0;
         off[k] = off[live - 1];
         len[k] = len[live - 1];
         sz[k] = sz[live - 1];
         live--;
      }
   }
   /* every live allocation's indices in the buffer */
   UCHECK(read_buffer(b->index, INDEX, got));
   for (i = 0; i < live; i++)
      UCHECK(memcmp(got + off[i], want + off[i], sz[i]) == 0);
   for (i = 0; i < live; i++)
      d3d11_index_release(b, off[i]);
   /* emptied: all of it as one, then nothing more */
   o = d3d11_index_reserve(b, INDEX);
   UCHECK(o == 0);
   UCHECK(d3d11_index_reserve(b, 1) == ~0u);
   d3d11_index_release(b, o);
   /* full of single granules, one freed in the middle: found */
   for (g = 0; g < INDEX / D3D11_INDEX_GRANULE; g++)
      UCHECK(d3d11_index_reserve(b, 1) == g * D3D11_INDEX_GRANULE);
   d3d11_index_release(b, 37 * D3D11_INDEX_GRANULE);
   UCHECK(d3d11_index_reserve(b, 2 * D3D11_INDEX_GRANULE) == ~0u);
   UCHECK(d3d11_index_reserve(b, D3D11_INDEX_GRANULE) == 37 * D3D11_INDEX_GRANULE);
   for (g = 0; g < INDEX / D3D11_INDEX_GRANULE; g++)
      d3d11_index_release(b, g * D3D11_INDEX_GRANULE);
   UCHECK(b->index_free == INDEX / D3D11_INDEX_GRANULE);
   printf("d3d11: 2000 index heap reserves and releases, %d refused for want of a run\n", refused);
}

static void test_queries(d3d11_buffers *b)
{
   uint32_t q[D3D11_QUERIES], i, again;
   uint64_t samples = 1;
   int polls = 0;
   for (i = 0; i < D3D11_QUERIES; i++)
   {
      q[i] = d3d11_query_acquire(b);
      UCHECK(q[i] < D3D11_QUERIES);
   }
   UCHECK(d3d11_query_acquire(b) == ~0u);
   for (i = 0; i < D3D11_QUERIES; i++)
   {
      uint32_t k;
      for (k = 0; k < i; k++)
         UCHECK(q[k] != q[i]);
   }
   d3d11_query_release(b, q[100]);
   again = d3d11_query_acquire(b);
   UCHECK(again == q[100]);
   if (again >= D3D11_QUERIES)
      return;
   d3d11_query_begin(b, again);
   d3d11_query_end(b, again);
   ID3D11DeviceContext1_Flush(s_ctx);
   /* nothing drawn: no samples, once the GPU is there */
   /* the result reached without the pool waiting: asked again (the GPU
    * flushed, the test giving it time) until it is there */
   while (!d3d11_query_result(b, again, &samples) && polls < 20000)
   {
      if (++polls % 64 == 0)
      {
         ID3D11DeviceContext1_Flush(s_ctx);
         Sleep(1);
      }
   }
   UCHECK(samples == 0);
   for (i = 0; i < D3D11_QUERIES; i++)
      d3d11_query_release(b, q[i]);
   UCHECK(b->query_free_count == D3D11_QUERIES);
}

int d3d11_buffer_tests(ID3D11Device *dev, d3d11_device *d)
{
   d3d11_buffers b;
   s_dev = dev;
   s_ctx = d3d11_device_context(d);
   if (!d3d11_buffers_init(&b, d, CACHE, SCRATCH, STREAMOUT, INDEX))
   {
      printf("FAIL: d3d11_buffers_init\n");
      return 1;
   }
   test_cache(&b);
   test_index(&b);
   test_queries(&b);
   d3d11_buffers_free(&b);
   return s_fails;
}
