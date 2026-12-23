/* The Direct3D 12 renderer's buffers (d3d12_buffer.c), read back from the
 * GPU against a copy kept here:
 *  - the cache: an upload larger than the upload ring, random uploads and
 *    copies within it - longer than the scratch, overlapping either way -
 *    moved to a draw's states and back between them, streamout copied in;
 *  - the index heap: random reserves and releases, none overlapping another
 *    or out of the heap, every free granule found again (a full heap
 *    refused, emptied it gives all of it as one), what the core writes
 *    where the GPU reads it; a released allocation not handed out again
 *    while the GPU may still be on the work recorded before the release;
 *  - occlusion queries: the heap taken whole and given back, a result not
 *    there before the GPU is, then the samples a triangle passed.
 * C89. */

#define COBJMACROS
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <d3d12.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "Cafe/HW/Latte/Renderer/D3D12/d3d12_buffer.h"

static int s_fails;
#define UCHECK(x) do { if (!(x)) { printf("%s:%d: CHECK(%s)\n", __FILE__, __LINE__, #x); s_fails++; } } while (0)

static uint32_t s_seed = 4242;
static unsigned rnd(unsigned n)
{
   s_seed = s_seed * 1664525u + 1013904223u;
   return (s_seed >> 8) % n;
}

#define CACHE (256u * 1024u)
#define SCRATCH 4096u
#define STREAMOUT 16384u
#define INDEX (64u * D3D12_INDEX_GRANULE)

static ID3D12Device *s_dev;
static d3d12_device *s_d;

static ID3D12Resource *readback_make(uint32_t size)
{
   D3D12_HEAP_PROPERTIES hp;
   D3D12_RESOURCE_DESC rd;
   ID3D12Resource *r = NULL;
   memset(&hp, 0, sizeof(hp));
   hp.Type = D3D12_HEAP_TYPE_READBACK;
   memset(&rd, 0, sizeof(rd));
   rd.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
   rd.Width = size;
   rd.Height = 1;
   rd.DepthOrArraySize = 1;
   rd.MipLevels = 1;
   rd.SampleDesc.Count = 1;
   rd.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
   if (FAILED(ID3D12Device_CreateCommittedResource(s_dev, &hp, D3D12_HEAP_FLAG_NONE, &rd,
         D3D12_RESOURCE_STATE_COPY_DEST, NULL, &IID_ID3D12Resource, (void **)&r)))
      return NULL;
   return r;
}

/* @size octets of @buf (in *@state, put back after) into @out */
static bool read_buffer(ID3D12Resource *buf, D3D12_RESOURCE_STATES *state, uint32_t size, unsigned char *out)
{
   ID3D12Resource *rb = readback_make(size);
   const D3D12_RESOURCE_STATES was = state ? *state : D3D12_RESOURCE_STATE_GENERIC_READ;
   void *m = NULL;
   bool ok = false;
   if (!rb)
      return false;
   if (state)
      d3d12_transition(s_d, buf, state, D3D12_RESOURCE_STATE_COPY_SOURCE);
   ID3D12GraphicsCommandList_CopyBufferRegion(d3d12_device_list(s_d), rb, 0, buf, 0, size);
   if (state)
      d3d12_transition(s_d, buf, state, was);
   d3d12_device_wait(s_d, d3d12_device_submit(s_d));
   if (SUCCEEDED(ID3D12Resource_Map(rb, 0, NULL, &m)))
   {
      memcpy(out, m, size);
      ID3D12Resource_Unmap(rb, 0, NULL);
      ok = true;
   }
   ID3D12Resource_Release(rb);
   return ok;
}

static void fill(unsigned char *p, uint32_t n)
{
   uint32_t i;
   for (i = 0; i < n; i++)
      p[i] = (unsigned char)rnd(256);
}

static void test_cache(d3d12_buffers *b)
{
   static unsigned char model[CACHE], got[CACHE], data[CACHE], so[STREAMOUT];
   int round, overlap_ahead = 0, overlap_behind = 0, long_copies = 0, submits = 0;
   const uint64_t before = d3d12_device_submit(s_d);
   fill(model, CACHE);
   /* (larger than the upload ring: submitted as it fills) */
   d3d12_buffers_upload(b, model, CACHE, 0);
   UCHECK(d3d12_device_pending(s_d) > before + 1);
   for (round = 0; round < 300; round++)
   {
      const unsigned kind = rnd(5);
      uint32_t size = 1 + rnd(kind == 2 ? 3 * SCRATCH : 512);
      uint32_t src = rnd(CACHE - size), dst;
      if (kind == 3)
      {
         /* as a draw would read it, and the work so far now and then
          * submitted */
         d3d12_buffers_for_draw(b);
         UCHECK(b->cache_state == D3D12_CACHE_READ && b->streamout_state == D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
         if (rnd(2))
         {
            d3d12_device_submit(s_d);
            submits++;
         }
         continue;
      }
      if (kind == 0 || kind == 4)
      {
         fill(data, size);
         d3d12_buffers_upload(b, data, size, src);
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
      d3d12_buffers_copy(b, src, dst, size);
      memmove(model + dst, model + src, size);
   }
   /* streamout, written as the GPU would, copied in */
   fill(so, STREAMOUT);
   {
      d3d12_upload u;
      UCHECK(d3d12_upload_alloc(s_d, STREAMOUT, 16, &u));
      memcpy(u.cpu, so, STREAMOUT);
      d3d12_transition(s_d, b->streamout, &b->streamout_state, D3D12_RESOURCE_STATE_COPY_DEST);
      ID3D12GraphicsCommandList_CopyBufferRegion(d3d12_device_list(s_d), b->streamout, 0, u.buffer, u.offset, STREAMOUT);
   }
   d3d12_buffers_copy_streamout(b, 1000, 30000, 5000);
   memcpy(model + 30000, so + 1000, 5000);
   /* out of range: nothing */
   d3d12_buffers_copy_streamout(b, STREAMOUT - 10, 0, 20);
   d3d12_buffers_copy(b, CACHE - 10, 0, 20);
   d3d12_buffers_for_draw(b);
   UCHECK(read_buffer(b->cache, &b->cache_state, CACHE, got));
   UCHECK(memcmp(got, model, CACHE) == 0);
   UCHECK(overlap_ahead > 0 && overlap_behind > 0 && long_copies > 0 && submits > 0);
   UCHECK(b->cache_srv != ~0u && b->streamout_uav != ~0u);
   printf("d3d12: 300 uploads, copies and draws' moves in the buffer cache (%d overlapping ahead, %d behind, %d longer than the scratch)\n",
         overlap_ahead, overlap_behind, long_copies);
}

static void test_index(d3d12_buffers *b)
{
   static unsigned char owner[INDEX / D3D12_INDEX_GRANULE];
   static unsigned char got[INDEX], want[INDEX];
   uint32_t off[40], len[40], sz[40];
   int live = 0, round, i, refused = 0;
   uint32_t g, o;
   memset(owner, 0, sizeof(owner));
   for (round = 0; round < 2000; round++)
   {
      if (live < 40 && (live == 0 || rnd(3)))
      {
         const uint32_t size = 1 + rnd(6 * D3D12_INDEX_GRANULE);
         const uint32_t n = (size + D3D12_INDEX_GRANULE - 1) / D3D12_INDEX_GRANULE;
         o = d3d12_index_reserve(b, size);
         if (o == ~0u)
         {
            /* refused only where no run of n is free */
            uint32_t run = 0, best = 0;
            for (g = 0; g < INDEX / D3D12_INDEX_GRANULE; g++)
            {
               run = owner[g] ? 0 : run + 1;
               best = run > best ? run : best;
            }
            UCHECK(best < n);
            refused++;
            continue;
         }
         UCHECK(o % D3D12_INDEX_GRANULE == 0 && o + size <= INDEX);
         for (g = o / D3D12_INDEX_GRANULE; g < o / D3D12_INDEX_GRANULE + n && g < INDEX / D3D12_INDEX_GRANULE; g++)
         {
            UCHECK(!owner[g]);
            owner[g] = 1;
         }
         fill(d3d12_index_memory(b, o), size);
         memcpy(want + o, d3d12_index_memory(b, o), size);
         off[live] = o;
         len[live] = n;
         sz[live] = size;
         live++;
      }
      else
      {
         /* (nothing recorded: handed out again at once) */
         const int k = (int)rnd((unsigned)live);
         d3d12_index_release(b, off[k]);
         for (g = off[k] / D3D12_INDEX_GRANULE; g < off[k] / D3D12_INDEX_GRANULE + len[k]; g++)
            owner[g] = 0;
         off[k] = off[live - 1];
         len[k] = len[live - 1];
         sz[k] = sz[live - 1];
         live--;
      }
   }
   /* every live allocation's indices where the GPU reads them */
   UCHECK(read_buffer(b->index, NULL, INDEX, got));
   for (i = 0; i < live; i++)
      UCHECK(memcmp(got + off[i], want + off[i], sz[i]) == 0);
   for (i = 0; i < live; i++)
      d3d12_index_release(b, off[i]);
   /* emptied: all of it as one, then nothing more */
   o = d3d12_index_reserve(b, INDEX);
   UCHECK(o == 0);
   UCHECK(d3d12_index_reserve(b, 1) == ~0u);
   d3d12_index_release(b, o);
   /* full of single granules, one freed in the middle while a list that
    * may read it is recorded: not handed out until the GPU is past it */
   for (g = 0; g < INDEX / D3D12_INDEX_GRANULE; g++)
      UCHECK(d3d12_index_reserve(b, 1) == g * D3D12_INDEX_GRANULE);
   d3d12_device_list(s_d);
   d3d12_index_release(b, 37 * D3D12_INDEX_GRANULE);
   UCHECK(d3d12_index_reserve(b, D3D12_INDEX_GRANULE) == ~0u);
   d3d12_device_wait(s_d, d3d12_device_submit(s_d));
   UCHECK(d3d12_index_reserve(b, 2 * D3D12_INDEX_GRANULE) == ~0u);
   UCHECK(d3d12_index_reserve(b, D3D12_INDEX_GRANULE) == 37 * D3D12_INDEX_GRANULE);
   for (g = 0; g < INDEX / D3D12_INDEX_GRANULE; g++)
      d3d12_index_release(b, g * D3D12_INDEX_GRANULE);
   UCHECK(d3d12_index_reserve(b, INDEX) == 0);
   d3d12_index_release(b, 0);
   d3d12_index_reserve(b, 1);
   UCHECK(b->index_heap.free == INDEX / D3D12_INDEX_GRANULE - 1);
   d3d12_index_release(b, 0);
   /* next fit: a granule given back is not the next one handed out */
   {
      const uint32_t first = d3d12_index_reserve(b, 1);
      uint32_t second;
      d3d12_index_release(b, first);
      second = d3d12_index_reserve(b, 1);
      UCHECK(first != ~0u && second == first + D3D12_INDEX_GRANULE);
      d3d12_index_release(b, second);
   }
   printf("d3d12: 2000 index heap reserves and releases, %d refused for want of a run\n", refused);
}

static void test_queries(d3d12_buffers *b, void (*draw)(void))
{
   uint32_t q[D3D12_QUERIES], i, again;
   uint64_t samples = 1;
   for (i = 0; i < D3D12_QUERIES; i++)
   {
      q[i] = d3d12_query_acquire(b);
      UCHECK(q[i] < D3D12_QUERIES);
   }
   UCHECK(d3d12_query_acquire(b) == ~0u);
   for (i = 0; i < D3D12_QUERIES; i++)
   {
      uint32_t k;
      for (k = 0; k < i; k++)
         UCHECK(q[k] != q[i]);
   }
   d3d12_query_release(b, q[100]);
   again = d3d12_query_acquire(b);
   UCHECK(again == q[100]);
   if (again >= D3D12_QUERIES)
      return;
   /* never ended: no result */
   UCHECK(!d3d12_query_result(b, again, &samples));
   /* nothing drawn: no samples, once the GPU is there and not before */
   d3d12_query_begin(b, again);
   d3d12_query_end(b, again);
   UCHECK(!d3d12_query_result(b, again, &samples));
   d3d12_device_wait(s_d, d3d12_device_submit(s_d));
   UCHECK(d3d12_query_result(b, again, &samples) && samples == 0);
   /* the device test's triangle, apex at the middle of an 8 x 8 target
    * (its three top rows whole, two texels of the fourth): 26 samples */
   if (draw)
   {
      samples = 0;
      d3d12_query_begin(b, q[7]);
      draw();
      d3d12_query_end(b, q[7]);
      d3d12_device_wait(s_d, d3d12_device_submit(s_d));
      UCHECK(d3d12_query_result(b, q[7], &samples));
      printf("d3d12: occlusion query: %u samples passed\n", (unsigned)samples);
      UCHECK(samples == 26);
   }
   for (i = 0; i < D3D12_QUERIES; i++)
      d3d12_query_release(b, q[i]);
   UCHECK(b->query_free_count == D3D12_QUERIES);
}

int d3d12_buffer_tests(ID3D12Device *dev, d3d12_device *d, void (*draw)(void))
{
   d3d12_buffers b;
   s_dev = dev;
   s_d = d;
   if (!d3d12_buffers_init(&b, d, CACHE, SCRATCH, STREAMOUT, INDEX))
   {
      printf("FAIL: d3d12_buffers_init\n");
      return 1;
   }
   test_cache(&b);
   test_index(&b);
   test_queries(&b, draw);
   d3d12_buffers_free(&b);
   d3d12_device_wait(s_d, d3d12_device_submit(s_d));
   return s_fails;
}
