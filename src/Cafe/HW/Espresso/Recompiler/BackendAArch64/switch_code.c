/* The memory recompiled code runs from on the Switch (switch_code.h), by
 * libnx: mapped twice, once to write and once to run. On the Switch 2 the
 * loader may own the mapping that is run; the code is then handed to it. */

#include <string.h>

#include <switch.h>
#ifdef __SWITCH2__
#include <kaihen.h>
#endif

#include "switch_code.h"

/* made as the code grows into them */
#define REGION_SIZE  (32u * 1024u * 1024u)
#define REGION_COUNT 8
/* a cache line, so that no two functions share one */
#define CODE_ALIGN   64u

typedef struct code_region
{
   Jit jit;
   size_t used;
   size_t keep;
} code_region_t;

static code_region_t s_regions[REGION_COUNT];
static unsigned s_region_count;
static unsigned s_region;      /* the one being filled */

static bool region_make(code_region_t *r)
{
   memset(r, 0, sizeof(*r));
   if (R_FAILED(jitCreate(&r->jit, REGION_SIZE)))
      return false;
   if (r->jit.type == JitType_CodeMemory)
      return true;
#ifdef __SWITCH2__
   /* the loader's mapping stays executable as it is written */
   if (r->jit.rw_addr != r->jit.src_addr)
      return true;
#endif
   /* the other kind is only ever one of the two, all of it: no use with the
    * code already in it running */
   jitClose(&r->jit);
   return false;
}

void *switch_code_place(const void *code, size_t size)
{
   code_region_t *r;
   char *rw, *rx;
   if (!size || size > REGION_SIZE)
      return NULL;
   for (;; s_region++)
   {
      if (s_region == s_region_count)
      {
         if (s_region_count == REGION_COUNT || !region_make(&s_regions[s_region_count]))
            return NULL;
         s_region_count++;
      }
      r = &s_regions[s_region];
      if (size <= REGION_SIZE - r->used)
         break;
   }
   rw = (char*)jitGetRwAddr(&r->jit) + r->used;
   rx = (char*)jitGetRxAddr(&r->jit) + r->used;
   memcpy(rw, code, size);
#ifdef __SWITCH2__
   if (r->jit.type != JitType_CodeMemory)
   {
      if (R_FAILED(kaihenPublishJitAlias(&r->jit, r->used, rw, size)))
         return NULL;
   }
   else
#endif
      armDCacheFlush(rw, size);
   armICacheInvalidate(rx, size);
   r->used += (size + CODE_ALIGN - 1) & ~(size_t)(CODE_ALIGN - 1);
   return rx;
}

void switch_code_keep(void)
{
   unsigned i;
   for (i = 0; i < s_region_count; i++)
      s_regions[i].keep = s_regions[i].used;
}

void switch_code_rewind(void)
{
   unsigned i;
   for (i = 0; i < s_region_count; i++)
      s_regions[i].used = s_regions[i].keep;
   s_region = 0;
}

/* The core is a module of the frontend's, which stays */
static void __attribute__((destructor(101))) switch_code_end(void)
{
   while (s_region_count)
      jitClose(&s_regions[--s_region_count].jit);
   s_region = 0;
}
