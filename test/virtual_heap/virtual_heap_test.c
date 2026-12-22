/* The OpenGL index cache's heap (src/util/VirtualHeap/virtual_heap.c):
 * ranges lowest offset first, sizes rounded to 256, a range freed reused,
 * none past the end or overlapping another, every entry of the pool usable
 * and NULL once they are all in use; and against the C++ heap it
 * replaces, a million allocations and frees landing at the same offsets.
 * C89, as the C89 lane builds it. */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "util/VirtualHeap/VirtualHeap.h"

static int s_failures;

#define CHECK(c) do { if (!(c)) { fprintf(stderr, "%s:%d: %s\n", \
   __FILE__, __LINE__, #c); s_failures++; } } while (0)

/* The C++ heap's placement, kept here as the reference: a sorted array of
 * ranges, the first gap from offset 0 that fits, each gap's start rounded
 * up to 256 after the range before it. */
#define REF_MAX VIRTUAL_HEAP_ENTRIES
typedef struct { uint32_t start, end; int id; } ref_range_t;
static ref_range_t s_ref[REF_MAX];
static int s_ref_count;
static uint32_t s_ref_size;

static long ref_allocate(uint32_t size, int id)
{
   uint32_t at = 0;
   int i;
   size = (size + 255) & ~(uint32_t)255;
   for (i = 0; i < s_ref_count; i++)
   {
      if ((uint64_t)at + size <= s_ref[i].start)
         break;
      at = (s_ref[i].end + 255) & ~(uint32_t)255;
   }
   if ((uint64_t)at + size > s_ref_size || s_ref_count == REF_MAX)
      return -1;
   memmove(&s_ref[i + 1], &s_ref[i], (size_t)(s_ref_count - i) * sizeof(s_ref[0]));
   s_ref[i].start = at;
   s_ref[i].end   = at + size;
   s_ref[i].id    = id;
   s_ref_count++;
   return (long)at;
}

static void ref_free(int id)
{
   int i;
   for (i = 0; i < s_ref_count; i++)
      if (s_ref[i].id == id)
      {
         memmove(&s_ref[i], &s_ref[i + 1], (size_t)(s_ref_count - i - 1) * sizeof(s_ref[0]));
         s_ref_count--;
         return;
      }
}

/* the list in order, linked both ways, inside the heap, the stats right */
static int check_order(VirtualBufferHeap_t *h)
{
   VirtualBufferHeapEntry_t *e, *prev = NULL;
   uint32_t n = 0, bytes = 0;
   for (e = h->firstEntry; e; prev = e, e = e->next)
   {
      if (e->previous != prev || e->endOffset > h->virtualSize
            || e->startOffset % 256 || (e->endOffset - e->startOffset) % 256)
         return 0;
      if (prev && e->startOffset < prev->endOffset)
         return 0;
      n++;
      bytes += e->endOffset - e->startOffset;
   }
   return n == h->stats.numActiveAllocs && bytes == h->stats.allocatedMemory;
}

static void test_basics(void)
{
   VirtualBufferHeap_t *h = virtualBufferHeap_create(4000);
   VirtualBufferHeapEntry_t *a, *b, *c, *d, *z;
   CHECK(h != NULL);
   if (!h)
      return;
   CHECK(h->virtualSize == 4000);
   {
      /* rounded up to 32 */
      VirtualBufferHeap_t *odd = virtualBufferHeap_create(4001);
      CHECK(odd && odd->virtualSize == 4032);
      virtualBufferHeap_destroy(odd);
   }
   a = virtualBufferHeap_allocate(h, 1);
   b = virtualBufferHeap_allocate(h, 300);
   c = virtualBufferHeap_allocate(h, 256);
   CHECK(a && a->startOffset == 0 && a->endOffset == 256);
   CHECK(b && b->startOffset == 256 && b->endOffset == 768);
   CHECK(c && c->startOffset == 768 && c->endOffset == 1024);
   CHECK(check_order(h));
   /* the lowest gap it fits in */
   virtualBufferHeap_free(h, b);
   d = virtualBufferHeap_allocate(h, 200);
   CHECK(d && d->startOffset == 256);
   b = virtualBufferHeap_allocate(h, 600);
   CHECK(b && b->startOffset == 1024);
   d = virtualBufferHeap_allocate(h, 256);
   CHECK(d && d->startOffset == 512);
   CHECK(check_order(h));
   /* no room past the end, but up to it */
   CHECK(virtualBufferHeap_allocate(h, 4000 - 1536 + 1) == NULL);
   /* not rounded around to none */
   CHECK(virtualBufferHeap_allocate(h, 0xFFFFFFF0u) == NULL);
   CHECK(virtualBufferHeap_allocate(h, 0xFFFFFF01u) == NULL);
   z = virtualBufferHeap_allocate(h, 4000 - 1792);
   CHECK(z == NULL);
   z = virtualBufferHeap_allocate(h, 2048);
   CHECK(z && z->startOffset == 1792 && z->endOffset == 3840);
   /* none: a range of none, where the first gap is */
   virtualBufferHeap_free(h, a);
   a = virtualBufferHeap_allocate(h, 0);
   CHECK(a && a->startOffset == 0 && a->endOffset == 0);
   CHECK(check_order(h));
   /* the first one freed, then the last */
   virtualBufferHeap_free(h, a);
   virtualBufferHeap_free(h, z);
   CHECK(check_order(h) && h->firstEntry && h->firstEntry->startOffset == 256);
   virtualBufferHeap_destroy(h);
}

static void test_pool(void)
{
   VirtualBufferHeap_t *h = virtualBufferHeap_create(VIRTUAL_HEAP_ENTRIES * 256 * 2);
   VirtualBufferHeapEntry_t *last = NULL;
   int i, got = 0;
   if (!h)
   {
      CHECK(h != NULL);
      return;
   }
   for (i = 0; i < VIRTUAL_HEAP_ENTRIES; i++)
      if ((last = virtualBufferHeap_allocate(h, 256)))
         got++;
   CHECK(got == VIRTUAL_HEAP_ENTRIES);
   /* every entry in use: none, not a crash */
   CHECK(virtualBufferHeap_allocate(h, 256) == NULL);
   if (last)
      virtualBufferHeap_free(h, last);
   CHECK(virtualBufferHeap_allocate(h, 256) != NULL);
   CHECK(check_order(h));
   virtualBufferHeap_destroy(h);
}

#define LIVE 3000
static VirtualBufferHeapEntry_t *s_live[LIVE];
static int s_live_id[LIVE];

static uint32_t s_rng = 12345;
static uint32_t rnd(void)
{
   s_rng = s_rng * 1103515245u + 12345u;
   return s_rng >> 8;
}

static void test_against_reference(void)
{
   const uint32_t heap_size = 8u << 20;
   VirtualBufferHeap_t *h = virtualBufferHeap_create(heap_size);
   long ops, mismatches = 0, nulls = 0;
   int next_id = 1;
   if (!h)
   {
      CHECK(h != NULL);
      return;
   }
   s_ref_size  = h->virtualSize;
   s_ref_count = 0;
   for (ops = 0; ops < 1000000; ops++)
   {
      const int slot = (int)(rnd() % LIVE);
      if (s_live[slot])
      {
         virtualBufferHeap_free(h, s_live[slot]);
         ref_free(s_live_id[slot]);
         s_live[slot] = NULL;
      }
      else
      {
         /* mostly small, now and then large */
         const uint32_t size = rnd() % 8 ? rnd() % 6000 : rnd() % (heap_size / 8);
         long want = ref_allocate(size, next_id);
         VirtualBufferHeapEntry_t *e = virtualBufferHeap_allocate(h, size);
         if (want < 0)
            nulls++;
         if ((want < 0) != (e == NULL) || (e && (long)e->startOffset != want))
            mismatches++;
         if (e)
         {
            s_live[slot]    = e;
            s_live_id[slot] = next_id;
         }
         else if (want >= 0)
            ref_free(next_id);
         next_id++;
      }
      if (ops % 50000 == 0 && !check_order(h))
      {
         CHECK(!"the list out of order");
         break;
      }
   }
   CHECK(mismatches == 0);
   CHECK(nulls > 0);
   CHECK(check_order(h));
   virtualBufferHeap_destroy(h);
}

int main(void)
{
   test_basics();
   test_pool();
   test_against_reference();
   if (s_failures)
   {
      fprintf(stderr, "virtual_heap_test: %d failed\n", s_failures);
      return 1;
   }
   printf("virtual_heap_test: all passed\n");
   return 0;
}
