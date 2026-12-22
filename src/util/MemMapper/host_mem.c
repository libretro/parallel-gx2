/* Address space and its pages (host_mem.h) */

#if !defined(_WIN32) && !defined(__APPLE__) && !defined(_POSIX_C_SOURCE)
#define _POSIX_C_SOURCE 200809L
#endif
#if defined(__linux__) && !defined(_DEFAULT_SOURCE)
/* MAP_ANONYMOUS */
#define _DEFAULT_SOURCE
#endif

#include <stdint.h>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
#include <sys/mman.h>
#include <unistd.h>
#ifndef MAP_ANONYMOUS
#define MAP_ANONYMOUS MAP_ANON
#endif
#endif

#include "host_mem.h"

#ifdef _WIN32

size_t host_mem_page_size(void)
{
   SYSTEM_INFO si;
   GetSystemInfo(&si);
   return (size_t)si.dwPageSize;
}

static DWORD protection(unsigned prot)
{
   switch (prot & 7)
   {
      case HOST_MEM_READ:                                   return PAGE_READONLY;
      case HOST_MEM_READ | HOST_MEM_WRITE:                  return PAGE_READWRITE;
      case HOST_MEM_READ | HOST_MEM_EXEC:                   return PAGE_EXECUTE_READ;
      case HOST_MEM_READ | HOST_MEM_WRITE | HOST_MEM_EXEC:  return PAGE_EXECUTE_READWRITE;
      default:                                              break;
   }
   return PAGE_NOACCESS;
}

void *host_mem_reserve(void *base, size_t size, unsigned prot)
{
   return VirtualAlloc(base, size, MEM_RESERVE, protection(prot));
}

void host_mem_release(void *base, size_t size)
{
   (void)size;
   /* MEM_RELEASE takes the whole reservation, and a size of 0 */
   VirtualFree(base, 0, MEM_RELEASE);
}

void *host_mem_commit(void *base, size_t size, unsigned prot, bool from_reservation)
{
   /* inside a reservation the system answers with base's page: base, as
    * elsewhere */
   if (from_reservation)
      return VirtualAlloc(base, size, MEM_COMMIT, protection(prot)) ? base : NULL;
   return VirtualAlloc(base, size, MEM_RESERVE | MEM_COMMIT, protection(prot));
}

void host_mem_decommit(void *base, size_t size, bool from_reservation)
{
   if (from_reservation)
      VirtualFree(base, size, MEM_DECOMMIT);
   else
      VirtualFree(base, 0, MEM_RELEASE);
}

#else

size_t host_mem_page_size(void)
{
   const long n = sysconf(_SC_PAGESIZE);
   return n > 0 ? (size_t)n : 4096;
}

static int protection(unsigned prot)
{
   switch (prot & 7)
   {
      case HOST_MEM_READ:                                   return PROT_READ;
      case HOST_MEM_READ | HOST_MEM_WRITE:                  return PROT_READ | PROT_WRITE;
      case HOST_MEM_READ | HOST_MEM_EXEC:                   return PROT_READ | PROT_EXEC;
      case HOST_MEM_READ | HOST_MEM_WRITE | HOST_MEM_EXEC:  return PROT_READ | PROT_WRITE | PROT_EXEC;
      default:                                              break;
   }
   return PROT_NONE;
}

void *host_mem_reserve(void *base, size_t size, unsigned prot)
{
   void *p = mmap(base, size, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
   (void)prot;
   return p == MAP_FAILED ? NULL : p;
}

void host_mem_release(void *base, size_t size)
{
   munmap(base, size);
}

void *host_mem_commit(void *base, size_t size, unsigned prot, bool from_reservation)
{
   void *p;
   if (from_reservation)
   {
      /* the pages holding the range, from the one base is in */
      const uintptr_t mask = (uintptr_t)host_mem_page_size() - 1;
      const uintptr_t page = (uintptr_t)base & ~mask;
      const size_t len     = size + (size_t)((uintptr_t)base - page);
      return mprotect((void*)page, len, protection(prot)) == 0 ? base : NULL;
   }
   p = mmap(base, size, protection(prot), MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
   return p == MAP_FAILED ? NULL : p;
}

void host_mem_decommit(void *base, size_t size, bool from_reservation)
{
   /* inside a reservation the pages are only made inaccessible: what was
    * in them is there again when they are committed again */
   if (from_reservation)
      mprotect(base, size, PROT_NONE);
   else
      munmap(base, size);
}

#endif
