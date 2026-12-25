/* Address space and its pages (host_mem.h) on the Switch, by libnx.
 *
 * A reservation is a range of the address space libnx hands to nobody else.
 * Pages committed in it are memory of the heap, mapped there as transfer
 * memory: the one mapping at an address of the caller's choice that every
 * process is allowed, and one the system's services read and write through
 * as they do the heap. The memory itself has no other access while it is
 * mapped.
 *
 * Every page that is mapped can be read and written, whatever was asked
 * for: such a mapping cannot be made anything else. Pages taken back stay
 * mapped until their reservation goes, which is what they do elsewhere. */

#include <malloc.h>
#include <stdlib.h>
#include <string.h>

#include <switch.h>

#include "host_mem.h"

#define PAGE_SIZE_NX 0x1000u
/* A process has a couple of hundred of these mappings: a small range takes
 * what is around it along */
#define MAP_GRAIN    0x40000u

typedef struct mapping
{
   struct mapping *next;     /* by address */
   uint8_t *base;
   size_t size;
   void *memory;
   Handle handle;
} mapping_t;

typedef struct reservation
{
   struct reservation *next;
   uint8_t *base;
   size_t size;
   VirtmemReservation *rv;
   mapping_t *mappings;
} reservation_t;

static Mutex s_lock;
static reservation_t *s_reservations;

size_t host_mem_page_size(void)
{
   return PAGE_SIZE_NX;
}

void *host_mem_reserve(void *base, size_t size, unsigned prot)
{
   reservation_t *r = (reservation_t*)calloc(1, sizeof(*r));
   (void)base;
   (void)prot;
   if (!r)
      return NULL;
   r->size = (size + PAGE_SIZE_NX - 1) & ~(size_t)(PAGE_SIZE_NX - 1);
   virtmemLock();
   r->base = (uint8_t*)virtmemFindAslr(r->size, PAGE_SIZE_NX);
   if (r->base)
      r->rv = virtmemAddReservation(r->base, r->size);
   virtmemUnlock();
   if (!r->rv)
   {
      free(r);
      return NULL;
   }
   mutexLock(&s_lock);
   r->next        = s_reservations;
   s_reservations = r;
   mutexUnlock(&s_lock);
   return r->base;
}

/* false: the pages are still there, and so is their memory */
static bool mapping_end(mapping_t *m)
{
   if (R_FAILED(svcUnmapTransferMemory(m->handle, m->base, m->size)))
      return false;
   svcCloseHandle(m->handle);
   free(m->memory);
   free(m);
   return true;
}

static void reservation_end(reservation_t *r)
{
   bool gone    = true;
   mapping_t *m = r->mappings;
   while (m)
   {
      mapping_t *next = m->next;
      if (!mapping_end(m))
         gone = false;
      m = next;
   }
   /* an address that is still mapped is not to be found free */
   if (gone)
   {
      virtmemLock();
      virtmemRemoveReservation(r->rv);
      virtmemUnlock();
   }
   free(r);
}

void host_mem_release(void *base, size_t size)
{
   reservation_t **link, *r = NULL;
   (void)size;
   mutexLock(&s_lock);
   for (link = &s_reservations; *link; link = &(*link)->next)
   {
      if ((*link)->base != (uint8_t*)base)
         continue;
      r     = *link;
      *link = r->next;
      break;
   }
   mutexUnlock(&s_lock);
   if (r)
      reservation_end(r);
}

static mapping_t *mapping_new(uint8_t *base, size_t size)
{
   mapping_t *m = (mapping_t*)calloc(1, sizeof(*m));
   if (!m)
      return NULL;
   m->base   = base;
   m->size   = size;
   m->memory = memalign(PAGE_SIZE_NX, size);
   if (m->memory)
   {
      memset(m->memory, 0, size);
      if (R_SUCCEEDED(svcCreateTransferMemory(&m->handle, m->memory, size, Perm_None)))
      {
         if (R_SUCCEEDED(svcMapTransferMemory(m->handle, base, size, Perm_None)))
            return m;
         svcCloseHandle(m->handle);
      }
      free(m->memory);
   }
   free(m);
   return NULL;
}

/* what of [from, to) is not mapped yet */
static bool reservation_map(reservation_t *r, uint8_t *from, uint8_t *to)
{
   uint8_t *low     = r->base;          /* nothing is mapped from here */
   uint8_t *end     = r->base + r->size;
   mapping_t **link = &r->mappings;
   while (from < to)
   {
      mapping_t *m = *link;
      if (!m || from < m->base)
      {
         /* a gap, as far as the next mapping, taken in whole grains of it */
         uint8_t *high = m ? m->base : end;
         size_t first  = (size_t)(from - r->base) & ~(size_t)(MAP_GRAIN - 1);
         size_t last   = (size_t)((to < high ? to : high) - r->base);
         mapping_t *n;
         last  = (last + MAP_GRAIN - 1) & ~(size_t)(MAP_GRAIN - 1);
         if (first < (size_t)(low - r->base))
            first = (size_t)(low - r->base);
         if (last > (size_t)(high - r->base))
            last = (size_t)(high - r->base);
         if (!(n = mapping_new(r->base + first, last - first)))
            return false;
         n->next = m;
         *link   = m = n;
      }
      if (from < m->base + m->size)
         from = m->base + m->size;
      low  = m->base + m->size;
      link = &m->next;
   }
   return true;
}

void *host_mem_commit(void *base, size_t size, unsigned prot, bool from_reservation)
{
   (void)prot;
   if (from_reservation)
   {
      uint8_t *from = (uint8_t*)((uintptr_t)base & ~(uintptr_t)(PAGE_SIZE_NX - 1));
      uint8_t *to   = (uint8_t*)(((uintptr_t)base + size + PAGE_SIZE_NX - 1)
            & ~(uintptr_t)(PAGE_SIZE_NX - 1));
      reservation_t *r;
      bool ok = false;
      mutexLock(&s_lock);
      for (r = s_reservations; r; r = r->next)
         if (from >= r->base && to <= r->base + r->size && to >= from)
         {
            ok = reservation_map(r, from, to);
            break;
         }
      mutexUnlock(&s_lock);
      return ok ? base : NULL;
   }
   {
      void *p;
      size = (size + PAGE_SIZE_NX - 1) & ~(size_t)(PAGE_SIZE_NX - 1);
      p    = memalign(PAGE_SIZE_NX, size);
      if (p)
         memset(p, 0, size);
      return p;
   }
}

void host_mem_decommit(void *base, size_t size, bool from_reservation)
{
   (void)size;
   if (!from_reservation)
      free(base);
}

/* The core is a module of the frontend's: what it leaves mapped stays, a
 * gigabyte and more, with nobody to give it back. The last of its
 * destructors to run. */
static void __attribute__((destructor(101))) host_mem_end(void)
{
   while (s_reservations)
   {
      reservation_t *r = s_reservations;
      s_reservations   = r->next;
      reservation_end(r);
   }
}
