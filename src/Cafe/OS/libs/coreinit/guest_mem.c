/* coreinit's memory calls on guest memory (guest_mem.h). C89. */

#include <string.h>

#include "guest_mem.h"

#define GSPACE ((uint64_t)1 << 32)

uint32_t gmem_lines(uint32_t addr, uint32_t size, uint32_t *start)
{
   uint64_t first = addr & ~(uint64_t)31;
   uint64_t end   = ((uint64_t)addr + size + 31) & ~(uint64_t)31;
   uint64_t len;
   if (end > GSPACE)
      end = GSPACE;
   len = end - first;
   /* the whole space: what a 32-bit length holds of it */
   if (len > 0xFFFFFFE0u)
      len = 0xFFFFFFE0u;
   *start = (uint32_t)first;
   return (uint32_t)len;
}

bool gmem_dc_valid(uint32_t start, uint32_t range)
{
   int64_t last = (int64_t)start + range - 1;
   return start >= 0xE8000000u && start < 0xEC000000u
      && last >= 0xE8000000 && last < 0xEC000000;
}

uint32_t gmem_fit(uint32_t addr, uint32_t size)
{
   uint64_t room = GSPACE - addr;
   return (uint64_t)size > room ? (uint32_t)room : size;
}

uint32_t gmem_move(uint8_t *base, uint32_t dst, uint32_t src, uint32_t size)
{
   uint32_t n = gmem_fit(src, gmem_fit(dst, size));
   if (n)
      memmove(base + dst, base + src, n);
   return n;
}

uint32_t gmem_set(uint8_t *base, uint32_t dst, int value, uint32_t size)
{
   uint32_t n = gmem_fit(dst, size);
   if (n)
      memset(base + dst, value, n);
   return n;
}
