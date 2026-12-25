#ifndef COMMON_SWITCH_SYS_MMAN_H
#define COMMON_SWITCH_SYS_MMAN_H

/* What xbyak_aarch64 asks of mmap, on the Switch, which has none: code is
 * assembled in pages of the heap, and what runs is a copy of it
 * (Recompiler/BackendAArch64/switch_code.h). Only for xbyak and what
 * includes it. C89. */

#include <stddef.h>
#include <stdint.h>
#include <malloc.h>
#include <stdlib.h>

#define PROT_NONE     0
#define PROT_READ     1
#define PROT_WRITE    2
#define PROT_EXEC     4
#define MAP_PRIVATE   0x02
#define MAP_ANONYMOUS 0x20
#define MAP_FAILED    ((void*)-1)

static __inline__ void *mmap(void *addr, size_t size, int prot, int flags, int fd, long offset)
{
   void *p = memalign(0x1000, size);
   (void)addr;
   (void)prot;
   (void)flags;
   (void)fd;
   (void)offset;
   return p ? p : MAP_FAILED;
}

static __inline__ int munmap(void *addr, size_t size)
{
   (void)size;
   free(addr);
   return 0;
}

static __inline__ int mprotect(void *addr, size_t size, int prot)
{
   (void)addr;
   (void)size;
   (void)prot;
   return 0;
}

#endif
