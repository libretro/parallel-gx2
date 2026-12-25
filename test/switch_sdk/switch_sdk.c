/* libnx's memory and code memory, on Linux (switch.h). What the console
 * refuses is refused, or stops the test: a mapping outside any reservation or
 * over another, one that is not whole pages, more of them than a process
 * gets, memory freed or closed while it is mapped. Memory that is lent has no
 * access, as there; what is run is not where the core writes.
 *
 * SWITCH_JIT names the console: "alias", the Switch 2's loader, which takes
 * the code (the default); "dual", two mappings of the same memory; "single",
 * one that is written or run; "none". */

#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

#include "switch.h"
#include "kaihen.h"

#define PAGE     4096u
#define HANDLES  200

struct VirtmemReservation
{
   struct VirtmemReservation *next;
   char *at;
   size_t size;
};

typedef struct transfer
{
   int used;
   char *memory;
   size_t size;
   char *mapped;
} transfer_t;

static VirtmemReservation *s_reservations;
static transfer_t s_transfers[HANDLES];
static int s_locked;
static int s_jits;

static void stop(const char *what)
{
   fprintf(stderr, "switch_sdk: %s\n", what);
   abort();
}

void mutexLock(Mutex *m)
{
   if (*m)
      stop("a lock taken twice");
   *m = 1;
}

void mutexUnlock(Mutex *m)
{
   *m = 0;
}

void virtmemLock(void)   { mutexLock(&s_locked); }
void virtmemUnlock(void) { mutexUnlock(&s_locked); }

void *virtmemFindAslr(size_t size, size_t guard)
{
   void *p;
   (void)guard;
   if (!s_locked)
      stop("virtmemFindAslr without the lock");
   if (size >= (size_t)1 << 38)
      return NULL;
   p = mmap(NULL, size, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
   return p == MAP_FAILED ? NULL : p;
}

VirtmemReservation *virtmemAddReservation(void *at, size_t size)
{
   VirtmemReservation *rv = (VirtmemReservation*)calloc(1, sizeof(*rv));
   if (!s_locked)
      stop("virtmemAddReservation without the lock");
   rv->at         = (char*)at;
   rv->size       = size;
   rv->next       = s_reservations;
   s_reservations = rv;
   return rv;
}

void virtmemRemoveReservation(VirtmemReservation *rv)
{
   VirtmemReservation **link = &s_reservations;
   int i;
   if (!s_locked)
      stop("virtmemRemoveReservation without the lock");
   for (i = 0; i < HANDLES; i++)
      if (s_transfers[i].mapped >= rv->at && s_transfers[i].mapped < rv->at + rv->size)
         stop("a reservation given up with memory mapped in it");
   while (*link && *link != rv)
      link = &(*link)->next;
   if (!*link)
      stop("no such reservation");
   *link = rv->next;
   munmap(rv->at, rv->size);
   free(rv);
}

Result svcCreateTransferMemory(Handle *out, void *at, size_t size, uint32_t perm)
{
   int i;
   if (((uintptr_t)at | size) & (PAGE - 1) || !size || perm != Perm_None)
      return 1;
   for (i = 0; i < HANDLES; i++)
   {
      if (s_transfers[i].used)
         continue;
      s_transfers[i].used   = 1;
      s_transfers[i].memory = (char*)at;
      s_transfers[i].size   = size;
      s_transfers[i].mapped = NULL;
      if (mprotect(at, size, PROT_NONE))
         stop("mprotect");
      *out = (Handle)i + 1;
      return 0;
   }
   return 2;
}

static transfer_t *transfer_of(Handle handle)
{
   if (!handle || handle > HANDLES || !s_transfers[handle - 1].used)
      stop("no such handle");
   return &s_transfers[handle - 1];
}

Result svcMapTransferMemory(Handle handle, void *at, size_t size, uint32_t perm)
{
   transfer_t *t = transfer_of(handle);
   const VirtmemReservation *rv;
   int i;
   if (size != t->size || (uintptr_t)at & (PAGE - 1) || perm != Perm_None || t->mapped)
      return 1;
   for (rv = s_reservations; rv; rv = rv->next)
      if ((char*)at >= rv->at && (char*)at + size <= rv->at + rv->size)
         break;
   if (!rv)
      stop("memory mapped outside any reservation");
   for (i = 0; i < HANDLES; i++)
      if (s_transfers[i].mapped && (char*)at < s_transfers[i].mapped + s_transfers[i].size
            && s_transfers[i].mapped < (char*)at + size)
         stop("memory mapped over other memory");
   /* the pages themselves, to the address; back where they were at the end */
   mprotect(t->memory, size, PROT_READ | PROT_WRITE);
   if (mremap(t->memory, size, size, MREMAP_MAYMOVE | MREMAP_FIXED, at) != at)
      stop("mremap");
   if (mmap(t->memory, size, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED, -1, 0) != t->memory)
      stop("mmap");
   t->mapped = (char*)at;
   return 0;
}

Result svcUnmapTransferMemory(Handle handle, void *at, size_t size)
{
   transfer_t *t = transfer_of(handle);
   if (t->mapped != (char*)at || t->size != size)
      stop("unmapped otherwise than mapped");
   if (mremap(at, size, size, MREMAP_MAYMOVE | MREMAP_FIXED, t->memory) != t->memory)
      stop("mremap");
   mprotect(t->memory, size, PROT_NONE);
   if (mmap(at, size, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED | MAP_NORESERVE, -1, 0) != at)
      stop("mmap");
   t->mapped = NULL;
   return 0;
}

Result svcCloseHandle(Handle handle)
{
   transfer_t *t = transfer_of(handle);
   if (t->mapped)
      stop("a handle closed with its memory mapped");
   mprotect(t->memory, t->size, PROT_READ | PROT_WRITE);
   t->used = 0;
   return 0;
}

int switch_sdk_transfers(void)
{
   int i, n = 0;
   for (i = 0; i < HANDLES; i++)
      n += s_transfers[i].used;
   return n;
}

/* ---- code memory ------------------------------------------------------- */

static const char *jit_kind(void)
{
   const char *kind = getenv("SWITCH_JIT");
   return kind ? kind : "alias";
}

Result jitCreate(Jit *jit, size_t size)
{
   const char *kind = jit_kind();
   int fd;
   memset(jit, 0, sizeof(*jit));
   if (!strcmp(kind, "none"))
      return 1;
   fd = memfd_create("jit", 0);
   if (fd < 0 || ftruncate(fd, (off_t)size))
      return 1;
   jit->size     = size;
   jit->type     = strcmp(kind, "dual") ? JitType_SetProcessMemoryPermission : JitType_CodeMemory;
   jit->src_addr = mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
   jit->rx_addr  = mmap(NULL, size, PROT_READ | PROT_EXEC, MAP_SHARED, fd, 0);
   close(fd);
   if (!strcmp(kind, "single"))
      jit->rw_addr = jit->src_addr;
   else if (!strcmp(kind, "dual"))
      jit->rw_addr = jit->src_addr;
   else /* the loader's: written elsewhere, run once it has it */
      jit->rw_addr = mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
   s_jits++;
   return 0;
}

Result jitClose(Jit *jit)
{
   if (jit->rw_addr != jit->src_addr)
      munmap(jit->rw_addr, jit->size);
   munmap(jit->src_addr, jit->size);
   munmap(jit->rx_addr, jit->size);
   s_jits--;
   return 0;
}

int switch_sdk_jits(void)
{
   return s_jits;
}

Result kaihenPublishJitAlias(Jit *jit, size_t offset, const void *bytes, size_t size)
{
   if (jit->rw_addr == jit->src_addr || offset > jit->size || size > jit->size - offset)
      return 1;
   memcpy((char*)jit->src_addr + offset, bytes, size);
   return 0;
}

void armDCacheFlush(void *at, size_t size)
{
   (void)at;
   (void)size;
}

void armICacheInvalidate(void *at, size_t size)
{
   __builtin___clear_cache((char*)at, (char*)at + size);
}
