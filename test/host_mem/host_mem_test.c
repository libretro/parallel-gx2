/* Address space and its pages (src/util/MemMapper/host_mem.c): a
 * reservation's pages committed and written, from a base inside a page
 * too, given back and committed again; a commit outside any
 * reservation; failures as NULL, not the system's own failure value; and
 * reservations of 64 GiB taken and given back four thousand times, more
 * than the address space holds if one were kept. C89, as the C89 lane
 * builds it. */

#if !defined(_WIN32) && !defined(__APPLE__) && !defined(_POSIX_C_SOURCE)
#define _POSIX_C_SOURCE 200809L
#endif

#include <stdio.h>
#include <string.h>
#ifndef _WIN32
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

#include "util/MemMapper/host_mem.h"

static int s_failures;

#define CHECK(c) do { if (!(c)) { fprintf(stderr, "%s:%d: %s\n", \
   __FILE__, __LINE__, #c); s_failures++; } } while (0)

#define RW (HOST_MEM_READ | HOST_MEM_WRITE)

static void test_reservation(void)
{
   const size_t page = host_mem_page_size();
   const size_t size = (size_t)1 << 30;
   unsigned char *base, *p;
   size_t i;
   CHECK(page >= 4096 && (page & (page - 1)) == 0);
   base = (unsigned char*)host_mem_reserve(NULL, size, RW);
   CHECK(base != NULL);
   if (!base)
      return;
   /* pages in the middle, written to the last octet */
   p = (unsigned char*)host_mem_commit(base + 64 * page, 4 * page, RW, true);
   CHECK(p == base + 64 * page);
   for (i = 0; i < 4 * page; i++)
      p[i] = (unsigned char)i;
   CHECK(p[4 * page - 1] == (unsigned char)(4 * page - 1));
   /* from inside a page, as far as the range goes: its last octet too */
   p = (unsigned char*)host_mem_commit(base + 200 * page + 100, page, RW, true);
   CHECK(p == base + 200 * page + 100);
   if (p)
   {
      p[0]        = 1;
      p[page - 1] = 2;
      CHECK(p[0] == 1 && p[page - 1] == 2);
   }
   /* given back, and committed again: zeroed on Windows, kept elsewhere */
   host_mem_decommit(base + 64 * page, 4 * page, true);
   p = (unsigned char*)host_mem_commit(base + 64 * page, 4 * page, RW, true);
   CHECK(p == base + 64 * page);
#ifdef _WIN32
   if (p)
      CHECK(p[5] == 0 && p[4 * page - 1] == 0);
#else
   if (p)
      CHECK(p[5] == 5 && p[4 * page - 1] == (unsigned char)(4 * page - 1));
#endif
#ifndef _WIN32
   {
      /* decommitted: a read faults (in a child, which it ends) */
      pid_t pid;
      int status = 0;
      host_mem_decommit(base + 64 * page, 4 * page, true);
      fflush(stdout);
      if ((pid = fork()) == 0)
      {
         volatile unsigned char v = base[64 * page];
         (void)v;
         _exit(0);
      }
      waitpid(pid, &status, 0);
      /* a signal, or a sanitizer's report of it: not the read's exit */
      CHECK(!(WIFEXITED(status) && WEXITSTATUS(status) == 0));
   }
#endif
   /* read-only and read-execute commit too */
   CHECK(host_mem_commit(base + 300 * page, page, HOST_MEM_READ, true) == base + 300 * page);
   CHECK(host_mem_commit(base + 301 * page, page, HOST_MEM_READ | HOST_MEM_EXEC, true) == base + 301 * page);
   host_mem_release(base, size);
}

static void test_fresh(void)
{
   const size_t page = host_mem_page_size();
   unsigned char *p = (unsigned char*)host_mem_commit(NULL, 3 * page,
         HOST_MEM_READ | HOST_MEM_WRITE | HOST_MEM_EXEC, false);
   CHECK(p != NULL);
   if (!p)
      return;
   memset(p, 0xC3, 3 * page);
   CHECK(p[3 * page - 1] == 0xC3);
   host_mem_decommit(p, 3 * page, false);
}

static void test_failures(void)
{
   /* more than any address space: NULL, not (void*)-1 */
   const size_t huge = ((size_t)-1 / 2) & ~(size_t)0xFFFF;
   CHECK(host_mem_reserve(NULL, huge, RW) == NULL);
   CHECK(host_mem_commit(NULL, huge, RW, false) == NULL);
}

static void test_given_back(void)
{
#if defined(_WIN64) || defined(__LP64__) || defined(_LP64)
   const size_t size = (size_t)64 << 30;
   int i, got = 0;
   /* 4000 x 64 GiB is past 128 TiB: kept ones would run it out */
   for (i = 0; i < 4000; i++)
   {
      void *p = host_mem_reserve(NULL, size, RW);
      if (!p)
         break;
      got++;
      host_mem_release(p, size);
   }
   CHECK(got == 4000);
#endif
}

int main(void)
{
   test_reservation();
   test_fresh();
   test_failures();
   test_given_back();
   if (s_failures)
   {
      fprintf(stderr, "host_mem_test: %d failed\n", s_failures);
      return 1;
   }
   printf("host_mem_test: all passed\n");
   return 0;
}
