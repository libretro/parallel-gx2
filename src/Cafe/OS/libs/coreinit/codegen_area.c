/* The guest's code generation area (codegen_area.h) */

#include <string.h>

#include "codegen_area.h"

void cg_init(codegen_area_t *cg, uint8_t *shadow, uint32_t capacity)
{
   retro_atomic_int_init(&cg->ready, 0);
   cg->start = 0;
   cg->size = 0;
   cg->shadow = shadow;
   cg->capacity = capacity;
}

bool cg_open(codegen_area_t *cg, uint32_t start, uint32_t size)
{
   if (size > cg->capacity || start % CG_LINE != 0 || size % CG_LINE != 0)
      return false;
   cg->start = start;
   cg->size = size;
   memset(cg->shadow, 0, size);
   retro_atomic_store_release_int(&cg->ready, 1);
   return true;
}

bool cg_range(const codegen_area_t *cg, uint32_t *start, uint32_t *size)
{
   if (!retro_atomic_load_acquire_int((retro_atomic_int_t*)&cg->ready))
   {
      *start = 0;
      *size = 0;
      return false;
   }
   *start = cg->start;
   *size = cg->size;
   return true;
}

bool cg_holds(const codegen_area_t *cg, uint32_t addr, uint32_t size)
{
   uint32_t s, n;
   if (!cg_range(cg, &s, &n))
      return false;
   return addr >= s && (uint64_t)addr + size <= (uint64_t)s + n;
}

static bool line(codegen_area_t *cg, const uint8_t *base, uint32_t s, uint32_t ea,
      void (*invalidate)(void *user, uint32_t ea), void *user)
{
   uint8_t *copy = cg->shadow + (ea - s);
   const uint8_t *now = base + ea;
   if (memcmp(now, copy, CG_LINE) == 0)
      return false;
   invalidate(user, ea);
   memcpy(copy, now, CG_LINE);
   return true;
}

bool cg_icbi(codegen_area_t *cg, const uint8_t *base, uint32_t ea,
      void (*invalidate)(void *user, uint32_t ea), void *user)
{
   uint32_t s, n;
   ea &= ~(uint32_t)(CG_LINE - 1);
   if (!cg_range(cg, &s, &n) || ea < s || (uint64_t)ea >= (uint64_t)s + n)
      return false;
   return line(cg, base, s, ea, invalidate, user);
}

uint32_t cg_invalidate(codegen_area_t *cg, const uint8_t *base, uint32_t start, uint32_t size,
      void (*invalidate)(void *user, uint32_t ea), void *user)
{
   uint32_t s, n, count = 0;
   uint64_t ea, last, end;
   if (!cg_range(cg, &s, &n))
      return 0;
   /* the console's lines, then those of the area among them */
   ea = start & ~(uint64_t)(CG_LINE - 1);
   last = ((uint64_t)start + size + CG_LINE - 1) & ~(uint64_t)(CG_LINE - 1);
   end = (uint64_t)s + n;
   if (ea < s)
      ea = s;
   for (; ea <= last && ea < end; ea += CG_LINE)
      count += line(cg, base, s, (uint32_t)ea, invalidate, user);
   return count;
}
