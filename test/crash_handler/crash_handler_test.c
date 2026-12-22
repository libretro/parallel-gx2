/* The host side of a crash (src/Common/ExceptionHandler/crash_handler.c,
 * elf_symbols.c): a maps line found for an address, a backtrace line
 * demangled or named from the module's own symbol table, a symbol table
 * read with every offset checked against a file that lies, the report
 * written once to the log; and on POSIX, a crash in a child process
 * reported - the guest's line first, the signal, the emulator's part -
 * then ended, handed to the handler before it, or left to dump. C89, as
 * the C89 lane builds it. */

#if defined(__linux__) && !defined(_GNU_SOURCE)
#define _GNU_SOURCE
#elif !defined(_WIN32) && !defined(__APPLE__) && !defined(_POSIX_C_SOURCE)
#define _POSIX_C_SOURCE 200809L
#endif

#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef _WIN32
#include <sys/resource.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#endif
#ifdef __linux__
#include <dlfcn.h>
#endif

#include "Cemu/Logging/log_sink.h"
#include "Common/ExceptionHandler/crash_handler.h"
#include "Common/ExceptionHandler/elf_symbols.h"

static int s_failures;

#define CHECK(c) do { if (!(c)) { fprintf(stderr, "%s:%d: %s\n", \
   __FILE__, __LINE__, #c); s_failures++; } } while (0)

#define LOG "crash_handler_test.txt"

static char *read_all(const char *path, long *len)
{
   FILE *f = fopen(path, "rb");
   char *data;
   *len = 0;
   if (!f)
      return NULL;
   fseek(f, 0, SEEK_END);
   *len = ftell(f);
   fseek(f, 0, SEEK_SET);
   data = (char*)malloc((size_t)*len + 1);
   if (data && fread(data, 1, (size_t)*len, f) != (size_t)*len)
   {
      free(data);
      data = NULL;
   }
   fclose(f);
   if (data)
      data[*len] = '\0';
   return data;
}

static void test_maps(void)
{
   static const char maps[] =
      "00400000-00452000 r-xp 00000000 08:02 173521      /usr/bin/thing\n"
      "7f0000000000-7f0000021000 rw-p 00000000 00:00 0   \n"
      "7ffd1000-7ffd2000 rw-p 00000000 00:00 0                  [stack]";
   char out[200];
   crash_describe_in_maps(maps, strlen(maps), 0x400010, out, sizeof(out));
   CHECK(strcmp(out, "00400000-00452000 r-xp 00000000 08:02 173521      /usr/bin/thing (+0x10)") == 0);
   crash_describe_in_maps(maps, strlen(maps), (uintptr_t)0x7f0000000fffull, out, sizeof(out));
   CHECK(strcmp(out, "7f0000000000-7f0000021000 rw-p 00000000 00:00 0 (+0xfff)") == 0);
   /* the last line, with no newline */
   crash_describe_in_maps(maps, strlen(maps), 0x7ffd1000, out, sizeof(out));
   CHECK(strstr(out, "[stack] (+0x0)") != NULL);
   /* the end is not inside */
   crash_describe_in_maps(maps, strlen(maps), 0x452000, out, sizeof(out));
   CHECK(strcmp(out, "unmapped") == 0);
   crash_describe_in_maps(maps, strlen(maps), 0, out, sizeof(out));
   CHECK(strcmp(out, "null") == 0);
   /* no room for the offset: the line alone, cut */
   crash_describe_in_maps(maps, strlen(maps), 0x400010, out, 20);
   CHECK(strlen(out) == 19 && !strncmp(out, "00400000-00452000 r", 19));
}

/* An ELF64 file in memory: a header, three sections (none, .symtab,
 * .strtab) and three symbols: none, an object and a function. */
#define ELF_LEN 0x200
static unsigned char s_elf[ELF_LEN];

static void put16(unsigned char *p, unsigned v) { p[0] = (unsigned char)v; p[1] = (unsigned char)(v >> 8); }
static void put32(unsigned char *p, unsigned long v) { put16(p, (unsigned)(v & 0xFFFF)); put16(p + 2, (unsigned)(v >> 16)); }
static void put64(unsigned char *p, unsigned long v) { put32(p, v); put32(p + 4, 0); }

static void make_elf(void)
{
   unsigned char *sh, *sym;
   memset(s_elf, 0, sizeof(s_elf));
   memcpy(s_elf, "\177ELF", 4);
   s_elf[4] = 2;
   put64(s_elf + 0x28, 0x40);  /* e_shoff */
   put16(s_elf + 0x3A, 0x40);  /* e_shentsize */
   put16(s_elf + 0x3C, 3);     /* e_shnum */
   /* section 1: .symtab at 0x100, 3 symbols, its names in section 2 */
   sh = s_elf + 0x80;
   put32(sh + 0x04, 2);
   put64(sh + 0x18, 0x100);
   put64(sh + 0x20, 3 * 0x18);
   put32(sh + 0x28, 2);
   put64(sh + 0x38, 0x18);
   /* section 2: .strtab at 0x180 */
   sh = s_elf + 0xC0;
   put32(sh + 0x04, 3);
   put64(sh + 0x18, 0x180);
   put64(sh + 0x20, 0x20);
   memcpy(s_elf + 0x180, "\0an_object\0a_function\0", 22);
   /* symbol 1: an object over 0x1000..0x1100 */
   sym = s_elf + 0x100 + 0x18;
   put32(sym, 1);
   sym[4] = 1;
   put64(sym + 0x08, 0x1000);
   put64(sym + 0x10, 0x100);
   /* symbol 2: a function over 0x2000..0x2040 */
   sym = s_elf + 0x100 + 0x30;
   put32(sym, 11);
   sym[4] = 0x12; /* global function */
   put64(sym + 0x08, 0x2000);
   put64(sym + 0x10, 0x40);
}

static void test_elf(void)
{
   char name[64];
   uint64_t off = 99;
   make_elf();
   CHECK(elf_symbol_lookup_mem(s_elf, ELF_LEN, 0x2010, name, sizeof(name), &off));
   CHECK(strcmp(name, "a_function") == 0 && off == 0x10);
   CHECK(elf_symbol_lookup_mem(s_elf, ELF_LEN, 0x2000, name, sizeof(name), &off) && off == 0);
   /* past it, before it, and an object's: none */
   CHECK(!elf_symbol_lookup_mem(s_elf, ELF_LEN, 0x2040, name, sizeof(name), &off));
   CHECK(!elf_symbol_lookup_mem(s_elf, ELF_LEN, 0x1fff, name, sizeof(name), &off));
   CHECK(!elf_symbol_lookup_mem(s_elf, ELF_LEN, 0x1010, name, sizeof(name), &off));
   /* a name cut to the room */
   CHECK(elf_symbol_lookup_mem(s_elf, ELF_LEN, 0x2010, name, 4, &off) && !strcmp(name, "a_f"));

   /* files that lie: each read stays inside */
   CHECK(!elf_symbol_lookup_mem(s_elf, 0x3F, 0x2010, name, sizeof(name), &off));
   CHECK(!elf_symbol_lookup_mem(s_elf, 0xF0, 0x2010, name, sizeof(name), &off));
   s_elf[4] = 1;
   CHECK(!elf_symbol_lookup_mem(s_elf, ELF_LEN, 0x2010, name, sizeof(name), &off));
   make_elf();
   put32(s_elf + 0x28, 0xFFFFFFF0ul);
   put32(s_elf + 0x2C, 0xFFFFFFFFul);
   CHECK(!elf_symbol_lookup_mem(s_elf, ELF_LEN, 0x2010, name, sizeof(name), &off));
   make_elf();
   put64(s_elf + 0x80 + 0x20, 0x1000); /* symbols past the end */
   CHECK(!elf_symbol_lookup_mem(s_elf, ELF_LEN, 0x2010, name, sizeof(name), &off));
   make_elf();
   put16(s_elf + 0x3A, 0x20); /* section headers shorter than one */
   CHECK(!elf_symbol_lookup_mem(s_elf, ELF_LEN, 0x2010, name, sizeof(name), &off));
   make_elf();
   put32(s_elf + 0x80 + 0x28, 7); /* names in a section there is not */
   CHECK(!elf_symbol_lookup_mem(s_elf, ELF_LEN, 0x2010, name, sizeof(name), &off));
   make_elf();
   put64(s_elf + 0xC0 + 0x18, 0x1F0); /* names past the end */
   CHECK(!elf_symbol_lookup_mem(s_elf, ELF_LEN, 0x2010, name, sizeof(name), &off));
   make_elf();
   put32(s_elf + 0x100 + 0x30, 0x40); /* a name past its table */
   CHECK(!elf_symbol_lookup_mem(s_elf, ELF_LEN, 0x2010, name, sizeof(name), &off));
   make_elf();
   /* a name running to the table's end, unended: cut there */
   put64(s_elf + 0xC0 + 0x20, 14);
   CHECK(elf_symbol_lookup_mem(s_elf, ELF_LEN, 0x2010, name, sizeof(name), &off) && !strcmp(name, "a_f"));
   make_elf();
   put64(s_elf + 0x80 + 0x38, 0x20); /* symbols not of their size */
   CHECK(!elf_symbol_lookup_mem(s_elf, ELF_LEN, 0x2010, name, sizeof(name), &off));
   CHECK(!elf_symbol_lookup("no_such_file_here", 0, name, sizeof(name), &off));
}

/* a function this program's own symbol table names */
void crash_test_known_function(void);
void crash_test_known_function(void)
{
   static volatile int v;
   v++;
   v++;
}

/* the core's is the C++ runtime's; this one knows one name */
static bool fake_demangle(const char *sym, char *out, size_t size)
{
   if (strcmp(sym, "_ZN3foo3barEi") || size < 14)
      return false;
   strcpy(out, "foo::bar(int)");
   return true;
}

static void test_frames(void)
{
   char out[512];
   crash_hooks_t hooks;
   memset(&hooks, 0, sizeof(hooks));
   hooks.demangle = fake_demangle;
   crash_handler_set_hooks(&hooks);
   crash_format_frame("no parentheses at all", out, sizeof(out));
   CHECK(strcmp(out, "no parentheses at all") == 0);
   crash_format_frame("lib.so(sym) [0x1]", out, sizeof(out));
   CHECK(strcmp(out, "lib.so(sym) [0x1]") == 0);
   /* a + outside the parentheses is no offset */
   crash_format_frame("a+b.so(sym) [0x1]", out, sizeof(out));
   CHECK(strcmp(out, "a+b.so(sym) [0x1]") == 0);
   crash_format_frame("lib.so(sym) [0x1+2]", out, sizeof(out));
   CHECK(strcmp(out, "lib.so(sym) [0x1+2]") == 0);
   crash_format_frame("lib.so(plain+0x10) [0x1234]", out, sizeof(out));
   CHECK(strcmp(out, "lib.so(plain+0x10) [0x1234]") == 0);
   crash_format_frame("/x/lib.so(_ZN3foo3barEi+0x10) [0x1234]", out, sizeof(out));
   CHECK(strcmp(out, "/x/lib.so(foo::bar(int)+0x10) [0x1234]") == 0);
   /* one it does not know, as it is */
   crash_format_frame("/x/lib.so(_ZN3baz+0x10) [0x1234]", out, sizeof(out));
   CHECK(strcmp(out, "/x/lib.so(_ZN3baz+0x10) [0x1234]") == 0);
   /* cut to the room */
   crash_format_frame("lib.so(plain+0x10) [0x1234]", out, 8);
   CHECK(strcmp(out, "lib.so(") == 0);
#ifdef __linux__
   {
      /* no dynamic symbol: the module's own table, as from its base */
      Dl_info info;
      char line[600];
      const void *fn = (const void*)(size_t)&crash_test_known_function;
      memset(&info, 0, sizeof(info));
      if (dladdr(fn, &info) && info.dli_fname)
      {
         const unsigned long off = (unsigned long)((const char*)fn - (const char*)info.dli_fbase) + 4;
         sprintf(line, "/proc/self/exe(+0x%lx) [0x1]", off);
         crash_format_frame(line, out, sizeof(out));
         CHECK(strcmp(out, "/proc/self/exe(crash_test_known_function+0x4) [0x1]") == 0);
         if (strcmp(out, "/proc/self/exe(crash_test_known_function+0x4) [0x1]"))
            fprintf(stderr, "got %s\n", out);
      }
   }
#endif
}

static void test_log(void)
{
   static char long_path[2000];
   char *data;
   long len;
   /* longer than kept: cut, not past the end */
   memset(long_path, 'x', sizeof(long_path) - 1);
   crash_handler_set_paths(long_path, long_path);
   crash_handler_set_build_name(long_path);
   remove(LOG);
   crash_handler_set_paths(LOG, ".");
   /* the log not open: the first crash opens it, and only the first */
   CHECK(crash_log_begin());
   CHECK(!crash_log_begin());
   CHECK(log_sink_is_open());
   crash_log_channels(false, true);
   crash_log_header("Head");
   crash_log_printf("n=%d %s", 42, "x");
   crash_log_write("ab", 2, false);
   crash_log_line("c");
   crash_log_channels(false, false);
   crash_log_line("nowhere");
   log_sink_close();
   data = read_all(LOG, &len);
   CHECK(data && !strcmp(data,
         "-----------------------------------------\n   Head\n"
         "-----------------------------------------\nn=42 x\nabc\n"));
   free(data);
   remove(LOG);
}

#ifndef _WIN32
static void brief(void) { crash_log_line("GUEST-BRIEF"); }
static void report(void) { crash_log_line("EMULATOR-REPORT"); }
static const char *crumb(void) { return "testing"; }
static int s_mode;
static int dump_mode(void) { return s_mode; }

static void previous_handler(int sig)
{
   (void)sig;
   _exit(42);
}

/* a child that crashes as asked, and how it ended */
static int crash_child(int how, int *signalled)
{
   pid_t pid;
   int status = 0;
   fflush(stdout);
   fflush(stderr);
   pid = fork();
   if (pid == 0)
   {
      crash_hooks_t hooks;
      struct rlimit no_core;
      no_core.rlim_cur = 0;
      no_core.rlim_max = 0;
      setrlimit(RLIMIT_CORE, &no_core);
      memset(&hooks, 0, sizeof(hooks));
      hooks.guest_brief = brief;
      hooks.report      = report;
      hooks.breadcrumb  = crumb;
      hooks.dump_mode   = dump_mode;
      s_mode = how == 2;
      crash_handler_set_hooks(&hooks);
      crash_handler_set_paths(LOG, ".");
      if (how == 1 || how == 4)
      {
         signal(SIGSEGV, previous_handler);
         signal(SIGINT, previous_handler);
         crash_handler_hand_to_previous();
      }
      crash_handler_init();
      if (how == 5)
         *(volatile int*)(size_t)8 = 1; /* a real fault */
      else if (how >= 3)
         raise(SIGINT);
      else
         raise(SIGSEGV);
      _exit(99);
   }
   waitpid(pid, &status, 0);
   *signalled = WIFSIGNALED(status) ? WTERMSIG(status) : 0;
   return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
}

static void test_crashes(void)
{
   char *data;
   long len;
   int sig, code;
   /* reported, then ended */
   remove(LOG);
   code = crash_child(0, &sig);
   CHECK(code == 1 && sig == 0);
   data = read_all(LOG, &len);
   CHECK(data != NULL);
   if (data)
   {
      const char *g = strstr(data, "GUEST-BRIEF");
      const char *s = strstr(data, "Error: signal 11:");
      const char *r = strstr(data, "EMULATOR-REPORT");
      CHECK(g && s && r && g < s && s < r);
      /* frames between the signal and the report */
      CHECK(s && r && memchr(s, '\n', (size_t)(r - s)) && r - s > 40);
#if defined(__linux__) && (defined(__x86_64__) || defined(__aarch64__))
      /* the registers' mappings, the thread and what it was doing */
      CHECK(strstr(data, "fault=") && strstr(data, "  pc in ") && strstr(data, "thread: "));
      CHECK(strstr(data, "  doing: testing") != NULL);
      /* raised, not faulted: no faulting address to place */
      CHECK(strstr(data, "fault=0x0 ") && !strstr(data, "  fault in "));
#endif
      free(data);
   }
#if defined(__linux__) && (defined(__x86_64__) || defined(__aarch64__))
   /* a fault: its address, and that nothing is mapped there */
   remove(LOG);
   code = crash_child(5, &sig);
   CHECK(code == 1);
   data = read_all(LOG, &len);
   CHECK(data && strstr(data, "fault=0x8 ") && strstr(data, "  fault in unmapped"));
   free(data);
#endif
   /* handed to the handler before it: reported, then that handler */
   remove(LOG);
   code = crash_child(1, &sig);
   CHECK(code == 42);
   data = read_all(LOG, &len);
   CHECK(data && strstr(data, "EMULATOR-REPORT"));
   free(data);
   /* left to the system, to dump */
   remove(LOG);
   code = crash_child(2, &sig);
   CHECK(sig == SIGSEGV);
   /* Ctrl+C: out at once, nothing reported */
   remove(LOG);
   code = crash_child(3, &sig);
   CHECK(code == 0 && sig == 0);
   data = read_all(LOG, &len);
   CHECK(!data || !strstr(data, "EMULATOR-REPORT"));
   free(data);
   /* in a library, Ctrl+C stays the process's */
   code = crash_child(4, &sig);
   CHECK(code == 42);
   remove(LOG);
}
#endif

#ifdef _WIN32
#include <windows.h>
static void win_report(void) { crash_log_line("EMULATOR-REPORT"); }
static int s_win_dump;
static int win_dump_mode(void) { return s_win_dump; }

/* the files in DUMPS like pattern, removed; how many */
#define DUMPS "crash_handler_dumps"
static int take_files(const char *pattern)
{
   WIN32_FIND_DATAA fd;
   char path[300];
   int n = 0;
   HANDLE h;
   snprintf(path, sizeof(path), DUMPS "\\%s", pattern);
   h = FindFirstFileA(path, &fd);
   if (h == INVALID_HANDLE_VALUE)
      return 0;
   do
   {
      snprintf(path, sizeof(path), DUMPS "\\%s", fd.cFileName);
      if (fd.nFileSizeLow || fd.nFileSizeHigh)
         n++;
      DeleteFileA(path);
   } while (FindNextFileA(h, &fd));
   FindClose(h);
   return n;
}

/* this program again, crashing, its report read back */
static void test_windows_crash(const char *self)
{
   char cmd[1200], *data;
   long len;
   remove(LOG);
   snprintf(cmd, sizeof(cmd), "\"%s\" crash", self);
   system(cmd);
   data = read_all(LOG, &len);
   CHECK(data != NULL);
   if (data)
   {
      const char *t = strstr(data, "Stack trace");
      const char *x = strstr(data, "Exception 0xc0000005 at ");
      const char *r = strstr(data, "EMULATOR-REPORT");
      CHECK(strstr(data, "Crashlog for test build") != NULL);
      CHECK(t && x && r && t < x && x < r);
#if defined(_M_X64) || defined(__x86_64__)
      CHECK(strstr(data, "RAX=") != NULL);
#endif
      free(data);
   }
   remove(LOG);
   /* with a dump: the dump, and the log beside it */
   snprintf(cmd, sizeof(cmd), "\"%s\" dump", self);
   system(cmd);
   CHECK(take_files("crash_*.dmp") == 1);
   CHECK(take_files("log_*.txt") == 1);
   RemoveDirectoryA(DUMPS);
   remove(LOG);
}
#endif

int main(int argc, char **argv)
{
#ifdef _WIN32
   if (argc > 1 && (!strcmp(argv[1], "crash") || !strcmp(argv[1], "dump")))
   {
      crash_hooks_t hooks;
      memset(&hooks, 0, sizeof(hooks));
      hooks.report    = win_report;
      hooks.dump_mode = win_dump_mode;
      log_sink_init();
      crash_handler_set_hooks(&hooks);
      s_win_dump = !strcmp(argv[1], "dump");
      crash_handler_set_paths(LOG, DUMPS);
      crash_handler_set_build_name("test build");
      crash_handler_init();
      *(volatile int*)(size_t)8 = 1;
      return 99;
   }
#else
   (void)argc;
   (void)argv;
#endif
   CHECK(log_sink_init());
   test_maps();
   test_elf();
   test_frames();
#ifndef _WIN32
   test_crashes();
#else
   test_windows_crash(argv[0]);
#endif
   test_log();
   if (s_failures)
   {
      fprintf(stderr, "crash_handler_test: %d failed\n", s_failures);
      return 1;
   }
   printf("crash_handler_test: all passed\n");
   return 0;
}
