/* A core's locked cache (locked_cache.h) */

#include <string.h>

#include "locked_cache.h"

#define M_FREE 0
#define M_USED 1
#define M_END  2

void lc_init(locked_cache_t *lc)
{
   memset(lc, 0, sizeof(*lc));
}

uint32_t lc_alloc(locked_cache_t *lc, uint32_t size)
{
   uint32_t n, i, f;
   if (size == 0 || size > LC_SIZE)
      return LC_NONE;
   n = (size + LC_GRANULE - 1) / LC_GRANULE;
   for (i = 0; i + n <= LC_GRANULES; i++)
   {
      for (f = 0; f < n; f++)
         if (lc->mask[i + f] != M_FREE)
            break;
      if (f < n)
         continue;
      for (f = 0; f + 1 < n; f++)
         lc->mask[i + f] = M_USED;
      lc->mask[i + n - 1] = M_END;
      lc->allocated += n;
      return i * LC_GRANULE;
   }
   return LC_NONE;
}

void lc_dealloc(locked_cache_t *lc, uint32_t offset)
{
   uint32_t i;
   if (offset >= LC_SIZE || offset % LC_GRANULE != 0)
      return;
   i = offset / LC_GRANULE;
   /* the start of an allocation: after a free granule or another's end */
   if (i > 0 && lc->mask[i - 1] != M_END && lc->mask[i - 1] != M_FREE)
      return;
   for (; i < LC_GRANULES && lc->mask[i] != M_FREE; i++)
   {
      const int end = lc->mask[i] == M_END;
      lc->mask[i] = M_FREE;
      lc->allocated--;
      if (end)
         break;
   }
}

uint32_t lc_unallocated(const locked_cache_t *lc)
{
   return LC_SIZE - lc->allocated * LC_GRANULE;
}

uint32_t lc_allocatable(const locked_cache_t *lc)
{
   uint32_t best = 0, run = 0, i;
   for (i = 0; i < LC_GRANULES; i++)
   {
      run = lc->mask[i] == M_FREE ? run + 1 : 0;
      if (run > best)
         best = run;
   }
   return best * LC_GRANULE;
}

void lc_dma_enable(locked_cache_t *lc)
{
   lc->dma_enabled++;
}

void lc_dma_disable(locked_cache_t *lc)
{
   if (lc->dma_enabled)
      lc->dma_enabled--;
}

uint32_t lc_dma_bytes(uint32_t blocks)
{
   blocks &= 0x7F;
   return (blocks ? blocks : 128) * 32;
}
