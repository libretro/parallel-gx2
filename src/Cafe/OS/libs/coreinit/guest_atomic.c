/* The guest's OS*Atomic (guest_atomic.h): the word held big-endian, the
 * host's compare-and-swap on it as it lies */

#include <retro_atomic.h>
#include <retro_endianness.h>

#include "guest_atomic.h"

#if !defined(RETRO_ATOMIC_LOCK_FREE) || !defined(RETRO_ATOMIC_HAS_64)
#error "the guest's atomics want the host's lock-free 32- and 64-bit atomics"
#endif

/* host order and the word's, both ways */
#define BE32(v) retro_cpu_to_be32(v)
#define BE64(v) retro_cpu_to_be64(v)

static retro_atomic_int_t *w32(void *mem)
{
   return (retro_atomic_int_t*)mem;
}

static retro_atomic_64_t *w64(void *mem)
{
   return (retro_atomic_64_t*)mem;
}

uint32_t gatomic_load32(void *mem)
{
   return BE32((uint32_t)retro_atomic_load_acquire_int(w32(mem)));
}

uint32_t gatomic_swap32(void *mem, uint32_t v)
{
   return BE32((uint32_t)retro_atomic_exchange_int(w32(mem), (int)BE32(v)));
}

bool gatomic_cas32(void *mem, uint32_t expected, uint32_t v, uint32_t *prev)
{
   const int e = (int)BE32(expected);
   for (;;)
   {
      const int cur = retro_atomic_load_acquire_int(w32(mem));
      if (cur != e)
      {
         if (prev)
            *prev = BE32((uint32_t)cur);
         return false;
      }
      if (retro_atomic_cas_int(w32(mem), e, (int)BE32(v)))
      {
         if (prev)
            *prev = expected;
         return true;
      }
   }
}

uint32_t gatomic_add32(void *mem, uint32_t v)
{
   for (;;)
   {
      const int cur = retro_atomic_load_acquire_int(w32(mem));
      const uint32_t old = BE32((uint32_t)cur);
      if (retro_atomic_cas_int(w32(mem), cur, (int)BE32(old + v)))
         return old;
   }
}

uint64_t gatomic_get64(void *mem)
{
   return BE64((uint64_t)retro_atomic_load_acquire_64(w64(mem)));
}

uint64_t gatomic_swap64(void *mem, uint64_t v)
{
   return BE64((uint64_t)retro_atomic_exchange_64(w64(mem), (int64_t)BE64(v)));
}

bool gatomic_cas64(void *mem, uint64_t expected, uint64_t v, uint64_t *prev)
{
   const int64_t e = (int64_t)BE64(expected);
   for (;;)
   {
      const int64_t cur = retro_atomic_load_acquire_64(w64(mem));
      if (cur != e)
      {
         if (prev)
            *prev = BE64((uint64_t)cur);
         return false;
      }
      if (retro_atomic_cas_64(w64(mem), e, (int64_t)BE64(v)))
      {
         if (prev)
            *prev = expected;
         return true;
      }
   }
}

/* op: 0 add, 1 and, 2 or */
static uint64_t rmw64(void *mem, uint64_t v, int op)
{
   for (;;)
   {
      const int64_t cur = retro_atomic_load_acquire_64(w64(mem));
      const uint64_t old = BE64((uint64_t)cur);
      const uint64_t nv = op == 0 ? old + v : op == 1 ? (old & v) : (old | v);
      if (retro_atomic_cas_64(w64(mem), cur, (int64_t)BE64(nv)))
         return old;
   }
}

uint64_t gatomic_add64(void *mem, uint64_t v)
{
   return rmw64(mem, v, 0);
}

uint64_t gatomic_and64(void *mem, uint64_t v)
{
   return rmw64(mem, v, 1);
}

uint64_t gatomic_or64(void *mem, uint64_t v)
{
   return rmw64(mem, v, 2);
}
