/* A heap of fixed-size granules (granule_heap.h). C89. */

#include <stdlib.h>
#include <string.h>

#include "granule_heap.h"

bool granule_heap_init(granule_heap *h, uint32_t granules)
{
   memset(h, 0, sizeof(*h));
   if (!granules)
      return false;
   h->used = (uint32_t *)calloc((granules + 31) / 32, sizeof(uint32_t));
   h->len = (uint32_t *)calloc(granules, sizeof(uint32_t));
   if (!h->used || !h->len)
   {
      granule_heap_free(h);
      return false;
   }
   h->granules = granules;
   h->free = granules;
   return true;
}

void granule_heap_free(granule_heap *h)
{
   free(h->used);
   free(h->len);
   memset(h, 0, sizeof(*h));
}

static bool granule_used(const granule_heap *h, uint32_t g)
{
   return (h->used[g >> 5] >> (g & 31)) & 1u;
}

static void granules_mark(granule_heap *h, uint32_t first, uint32_t count, bool used)
{
   uint32_t g;
   for (g = first; g < first + count; g++)
   {
      if (used)
         h->used[g >> 5] |= 1u << (g & 31);
      else
         h->used[g >> 5] &= ~(1u << (g & 31));
   }
}

/* The first run of @n free granules in [@from, @to), ~0 where none */
static uint32_t granules_find(const granule_heap *h, uint32_t from, uint32_t to, uint32_t n)
{
   uint32_t g = from, start = from, run = 0;
   while (g < to)
   {
      if (!(g & 31) && h->used[g >> 5] == 0xffffffffu)
      {
         g += 32;
         start = g;
         run = 0;
         continue;
      }
      if (granule_used(h, g))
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

uint32_t granule_heap_reserve(granule_heap *h, uint32_t n)
{
   uint32_t g;
   if (!n || n > h->free)
      return ~0u;
   g = granules_find(h, h->next, h->granules, n);
   if (g == ~0u)
      g = granules_find(h, 0, h->next + n - 1 < h->granules ? h->next + n - 1 : h->granules, n);
   if (g == ~0u)
      return ~0u;
   granules_mark(h, g, n, true);
   h->len[g] = n;
   h->free -= n;
   h->next = g + n < h->granules ? g + n : 0;
   return g;
}

uint32_t granule_heap_length(const granule_heap *h, uint32_t g)
{
   return g < h->granules ? h->len[g] : 0;
}

void granule_heap_release(granule_heap *h, uint32_t g)
{
   uint32_t n;
   if (g >= h->granules || !h->len[g])
      return;
   n = h->len[g];
   granules_mark(h, g, n, false);
   h->len[g] = 0;
   h->free += n;
}
