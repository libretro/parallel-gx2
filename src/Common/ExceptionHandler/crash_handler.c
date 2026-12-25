/* The host side of a crash (crash_handler.h) */

#if defined(__linux__) && !defined(_GNU_SOURCE)
/* REG_RIP in ucontext.h, and strsignal */
#define _GNU_SOURCE
#elif !defined(_WIN32) && !defined(__APPLE__) && !defined(_POSIX_C_SOURCE)
#define _POSIX_C_SOURCE 200809L
#endif

#include <stdarg.h>
#include <stdio.h>
#ifdef _MSC_VER
#include <compat/msvc.h>
#endif
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <dbghelp.h>
#include <encodings/utf.h>
#elif defined(__SWITCH__)
#include <unistd.h>
#else
#include <fcntl.h>
#include <signal.h>
#include <unistd.h>
#if defined(__linux__)
#include <sys/prctl.h>
#include <ucontext.h>
#endif
#if defined(__ANDROID__)
/* bionic ships no execinfo.h, but the unwinder the C++ runtime uses, and
 * dladdr to name what it finds */
#include <unwind.h>
#include <dlfcn.h>
#else
#include <execinfo.h>
#if defined(__linux__)
#include <dlfcn.h>
#endif
#endif
#endif

#include <retro_atomic.h>

#include "Cemu/Logging/log_sink.h"
#include "crash_handler.h"
#if defined(__linux__)
#include "elf_symbols.h"
#endif

#define LINE_MAX_ 1024

static crash_hooks_t s_hooks;
static char s_log_path[1024];
static char s_dump_dir[1024];
static char s_build_name[128];
static bool s_hand_to_previous;
static bool s_installed;
static retro_atomic_int_t s_begun;
static bool s_to_stderr = true;
static bool s_to_log    = true;

static void copy_str(char *dst, size_t size, const char *src)
{
   size_t n = src ? strlen(src) : 0;
   if (n >= size)
      n = size - 1;
   memcpy(dst, src ? src : "", n);
   dst[n] = '\0';
}

void crash_handler_set_hooks(const crash_hooks_t *hooks)
{
   s_hooks = *hooks;
}

void crash_handler_set_paths(const char *log_path, const char *dump_dir)
{
   copy_str(s_log_path, sizeof(s_log_path), log_path);
   copy_str(s_dump_dir, sizeof(s_dump_dir), dump_dir);
}

void crash_handler_set_build_name(const char *name)
{
   copy_str(s_build_name, sizeof(s_build_name), name);
}

void crash_handler_hand_to_previous(void)
{
   s_hand_to_previous = true;
}

/* ---- the report ------------------------------------------------------ */

static void write_stderr(const char *text, size_t len)
{
#ifdef _WIN32
   fwrite(text, 1, len, stderr);
#else
   while (len)
   {
      ssize_t n = write(STDERR_FILENO, text, len);
      if (n <= 0)
         return;
      text += n;
      len  -= (size_t)n;
   }
#endif
}

bool crash_log_begin(void)
{
   /* one report: a crash inside the report is not reported again */
   if (retro_atomic_exchange_int(&s_begun, 1))
      return false;
   /* written whether or not log.txt is switched on: it is the file that
    * says what happened */
   if (!log_sink_is_open() && s_log_path[0])
      log_sink_open(s_log_path);
   crash_log_channels(true, true);
   return true;
}

void crash_log_channels(bool to_stderr, bool to_log)
{
   s_to_stderr = to_stderr;
   s_to_log    = to_log;
}

void crash_log_write(const char *text, size_t len, bool new_line)
{
   if (s_to_log)
      log_sink_line(text, len, false, new_line);
   if (s_to_stderr)
   {
      write_stderr(text, len);
      if (new_line)
         write_stderr("\n", 1);
   }
}

void crash_log_line(const char *text)
{
   crash_log_write(text, strlen(text), true);
}

void crash_log_printf(const char *fmt, ...)
{
   char line[LINE_MAX_];
   int n;
   va_list ap;
   va_start(ap, fmt);
   n = vsnprintf(line, sizeof(line), fmt, ap);
   va_end(ap);
   if (n < 0)
      return;
   crash_log_write(line, (size_t)n < sizeof(line) ? (size_t)n : sizeof(line) - 1, true);
}

void crash_log_header(const char *header)
{
   crash_log_line("-----------------------------------------");
   crash_log_write("   ", 3, false);
   crash_log_line(header);
   crash_log_line("-----------------------------------------");
}

/* "0x" and v in lower-case hex, into out (19 octets) */
static const char *hex64(char *out, uint64_t v)
{
   char tmp[16];
   int n = 0, i = 2;
   do
   {
      tmp[n++] = "0123456789abcdef"[v & 15];
      v >>= 4;
   } while (v);
   out[0] = '0';
   out[1] = 'x';
   while (n)
      out[i++] = tmp[--n];
   out[i] = '\0';
   return out;
}

static int hex_digit(char c)
{
   if (c >= '0' && c <= '9')
      return c - '0';
   if (c >= 'a' && c <= 'f')
      return c - 'a' + 10;
   if (c >= 'A' && c <= 'F')
      return c - 'A' + 10;
   return -1;
}

/* hex digits at *p, an optional 0x first; false for none */
static bool parse_hex(const char **p, const char *end, uint64_t *v)
{
   const char *s = *p;
   bool any      = false;
   *v = 0;
   if (end - s >= 2 && s[0] == '0' && (s[1] == 'x' || s[1] == 'X'))
      s += 2;
   while (s < end && hex_digit(*s) >= 0)
   {
      *v  = (*v << 4) | (uint64_t)hex_digit(*s++);
      any = true;
   }
   *p = s;
   return any;
}

/* one maps line: whether it holds addr, and then its description */
static bool maps_line(const char *line, size_t len, uintptr_t addr,
      char *out, size_t size)
{
   const char *p = line, *end = line + len;
   uint64_t start, stop;
   char off[20];
   if (!parse_hex(&p, end, &start) || p >= end || *p++ != '-'
         || !parse_hex(&p, end, &stop))
      return false;
   if ((uint64_t)addr < start || (uint64_t)addr >= stop)
      return false;
   while (len && (line[len - 1] == '\n' || line[len - 1] == ' '
            || line[len - 1] == '\r'))
      len--;
   hex64(off, (uint64_t)addr - start);
   if (size)
   {
      size_t n = len < size - 1 ? len : size - 1;
      memcpy(out, line, n);
      out[n] = '\0';
      n = strlen(out);
      if (n + 5 + strlen(off) < size)
      {
         memcpy(out + n, " (+", 3);
         memcpy(out + n + 3, off, strlen(off));
         out[n + 3 + strlen(off)]     = ')';
         out[n + 3 + strlen(off) + 1] = '\0';
      }
   }
   return true;
}

void crash_describe_in_maps(const char *maps, size_t maps_len,
      uintptr_t addr, char *out, size_t size)
{
   const char *p = maps, *end = maps + maps_len;
   if (!addr)
   {
      copy_str(out, size, "null");
      return;
   }
   while (p < end)
   {
      const char *nl = (const char*)memchr(p, '\n', (size_t)(end - p));
      const char *le = nl ? nl + 1 : end;
      if (maps_line(p, (size_t)(le - p), addr, out, size))
         return;
      p = le;
   }
   copy_str(out, size, "unmapped");
}

#if defined(__linux__) && (defined(__aarch64__) || defined(__x86_64__))
/* The same over /proc/self/maps, read a piece at a time with read(): the
 * file can be larger than any buffer kept for it, and a handler may not
 * call stdio. */
static void describe_address(uintptr_t addr, char *out, size_t size)
{
   static char buf[4096];
   size_t have = 0;
   int fd;
   if (!addr)
   {
      copy_str(out, size, "null");
      return;
   }
   if ((fd = open("/proc/self/maps", O_RDONLY)) < 0)
   {
      copy_str(out, size, "unknown");
      return;
   }
   for (;;)
   {
      ssize_t n = read(fd, buf + have, sizeof(buf) - have);
      char *p, *end;
      if (n <= 0)
         break;
      have += (size_t)n;
      p     = buf;
      end   = buf + have;
      for (;;)
      {
         char *nl = (char*)memchr(p, '\n', (size_t)(end - p));
         if (!nl)
            break;
         if (maps_line(p, (size_t)(nl + 1 - p), addr, out, size))
         {
            close(fd);
            return;
         }
         p = nl + 1;
      }
      /* the line not ended yet to the front; one longer than the buffer
       * is dropped */
      have = (size_t)(end - p);
      if (have == sizeof(buf))
         have = 0;
      memmove(buf, p, have);
   }
   close(fd);
   if (have)
      crash_describe_in_maps(buf, have, addr, out, size);
   else
      copy_str(out, size, "unmapped");
}
#endif

/* ---- backtrace lines --------------------------------------------------- */

static void append(char *out, size_t size, size_t *at, const char *s, size_t n)
{
   if (*at + 1 >= size)
      return;
   if (n > size - 1 - *at)
      n = size - 1 - *at;
   memcpy(out + *at, s, n);
   *at += n;
   out[*at] = '\0';
}

void crash_format_frame(const char *line, char *out, size_t size)
{
   const char *open_p = strrchr(line, '(');
   const char *close_p = strrchr(line, ')');
   const char *plus = strrchr(line, '+');
   char sym[512], off[20];
   const char *name;
   size_t at = 0, n;
   uint64_t looked_off = 0;
   bool looked = false;
   if (!size)
      return;
   out[0] = '\0';
   if (!open_p || !close_p || !plus || plus < open_p || plus > close_p)
   {
      append(out, size, &at, line, strlen(line));
      return;
   }
   n = (size_t)(plus - open_p - 1);
   if (n >= sizeof(sym))
      n = sizeof(sym) - 1;
   memcpy(sym, open_p + 1, n);
   sym[n] = '\0';
#if defined(__linux__)
   if (!sym[0])
   {
      /* no dynamic symbol: the module's own table, by the offset */
      char module[1024];
      const char *p = plus + 1;
      uint64_t offset;
      size_t m = (size_t)(open_p - line);
      if (m < sizeof(module) && parse_hex(&p, close_p, &offset))
      {
         memcpy(module, line, m);
         module[m] = '\0';
         looked = elf_symbol_lookup(module, offset, sym, sizeof(sym), &looked_off);
      }
   }
#endif
   name = sym;
   append(out, size, &at, line, (size_t)(open_p - line) + 1);
   if (sym[0] && s_hooks.demangle)
   {
      char d[512];
      if (s_hooks.demangle(sym, d, sizeof(d)))
      {
         append(out, size, &at, d, strlen(d));
         name = NULL;
      }
   }
   if (name)
      append(out, size, &at, name, strlen(name));
   append(out, size, &at, "+", 1);
   if (looked)
   {
      hex64(off, looked_off);
      append(out, size, &at, off, strlen(off));
      append(out, size, &at, close_p, strlen(close_p));
   }
   else
      append(out, size, &at, plus + 1, strlen(plus + 1));
}

#if defined(__SWITCH__)
/* ---- the Switch -------------------------------------------------------- */

/* A fault goes to the exception handler of the program, the frontend: a
 * module has none, and newlib's signals are only raise()'s. */
void crash_handler_init(void)
{
   (void)s_hooks;
   (void)s_dump_dir;
   (void)s_build_name;
   (void)s_hand_to_previous;
   (void)s_installed;
}

void crash_handler_shutdown(void)
{
}

#elif !defined(_WIN32)
/* ---- POSIX signals ----------------------------------------------------- */

static const int s_signals[] = { SIGINT, SIGTERM, SIGABRT, SIGBUS, SIGFPE,
   SIGILL, SIGQUIT, SIGSEGV, SIGSYS, SIGTRAP };
#define SIGNAL_COUNT (sizeof(s_signals) / sizeof(s_signals[0]))
static struct sigaction s_previous[SIGNAL_COUNT];

#ifdef __ANDROID__
typedef struct android_unwind
{
   void **frames;
   size_t count;
   size_t capacity;
} android_unwind_t;

static _Unwind_Reason_Code android_frame(struct _Unwind_Context *ctx, void *arg)
{
   android_unwind_t *st = (android_unwind_t*)arg;
   const uintptr_t ip   = (uintptr_t)_Unwind_GetIP(ctx);
   if (!ip)
      return _URC_NO_REASON;
   if (st->count >= st->capacity)
      return _URC_END_OF_STACK;
   st->frames[st->count++] = (void*)ip;
   return _URC_NO_REASON;
}

/* module+offset, what addr2line against the unstripped .so wants: the
 * load base is random, so the raw addresses mean nothing alone */
static void print_android_backtrace(void **frames, size_t size)
{
   size_t i;
   if (!size)
   {
      crash_log_line("Backtrace unavailable (the unwinder returned no frames)");
      return;
   }
   for (i = 0; i < size; i++)
   {
      const uintptr_t addr = (uintptr_t)frames[i];
      char a[20], b[20], c[20];
      Dl_info info;
      memset(&info, 0, sizeof(info));
      if (dladdr(frames[i], &info) && info.dli_fname)
      {
         if (info.dli_sname)
            crash_log_printf("#%02u %s  %s+%s  %s+%s", (unsigned)i, hex64(a, addr),
                  info.dli_fname, hex64(b, addr - (uintptr_t)info.dli_fbase),
                  info.dli_sname, hex64(c, addr - (uintptr_t)info.dli_saddr));
         else
            crash_log_printf("#%02u %s  %s+%s", (unsigned)i, hex64(a, addr),
                  info.dli_fname, hex64(b, addr - (uintptr_t)info.dli_fbase));
      }
      else
         crash_log_printf("#%02u %s  <unmapped>", (unsigned)i, hex64(a, addr));
   }
}
#endif

/* the previous action back for this signal, and the signal to it: a fault
 * runs its instruction again under it, a sent signal (abort, raise, kill)
 * is sent again, delivered once this handler returns */
static void hand_to_previous(int sig, siginfo_t *info)
{
   size_t i;
   for (i = 0; i < SIGNAL_COUNT; i++)
      if (s_signals[i] == sig)
      {
         sigaction(sig, &s_previous[i], NULL);
         break;
      }
   if (info->si_code <= 0 || sig == SIGTRAP)
      raise(sig);
}

static void crash_signal(int sig, siginfo_t *info, void *context)
{
   void *frames[128];
   size_t count;
   (void)context;
   if (!crash_log_begin())
      return;

#if defined(__linux__) && (defined(__aarch64__) || defined(__x86_64__))
   {
      /* The registers that say where this came from - backtrace() cannot
       * unwind past the signal frame on arm64, where lr is the return
       * address of the call that faulted - and which mappings they are in:
       * a pc in a stack or an anonymous rw- region is a jump into what is
       * not code, a different bug from a bad read. */
      const mcontext_t *mc   = &((ucontext_t*)context)->uc_mcontext;
      /* a sent signal (abort, raise, kill) has no faulting address */
      const uintptr_t fault  = (uintptr_t)(info && info->si_code > 0 ? info->si_addr : NULL);
#if defined(__aarch64__)
      const uintptr_t pc     = (uintptr_t)mc->pc;
      const uintptr_t lr     = (uintptr_t)mc->regs[30];
      const uintptr_t sp     = (uintptr_t)mc->sp;
#else
      const uintptr_t pc     = (uintptr_t)mc->gregs[REG_RIP];
      const uintptr_t sp     = (uintptr_t)mc->gregs[REG_RSP];
#endif
      char a[20], b[20], d[20], where[600];
      char tname[32];
      const char *crumb;
#if defined(__aarch64__)
      char c[20];
      crash_log_printf("fault=%s pc=%s lr=%s sp=%s", hex64(a, fault),
            hex64(b, pc), hex64(c, lr), hex64(d, sp));
#else
      crash_log_printf("fault=%s pc=%s sp=%s", hex64(a, fault),
            hex64(b, pc), hex64(d, sp));
#endif
      memset(tname, 0, sizeof(tname));
      if (prctl(PR_GET_NAME, tname, 0, 0, 0) != 0)
         copy_str(tname, sizeof(tname), "?");
      crash_log_printf("thread: %s", tname);
      if (s_hooks.breadcrumb && (crumb = s_hooks.breadcrumb()))
         crash_log_printf("  doing: %s", crumb);
      describe_address(pc, where, sizeof(where));
      crash_log_printf("  pc in %s", where);
#if defined(__aarch64__)
      describe_address(lr, where, sizeof(where));
      crash_log_printf("  lr in %s", where);
#endif
      if (fault && fault != pc)
      {
         describe_address(fault, where, sizeof(where));
         crash_log_printf("  fault in %s", where);
         if (s_hooks.describe_fault && s_hooks.describe_fault(fault, where, sizeof(where)))
            crash_log_printf("  %s", where);
      }
   }
#endif

   /* before the backtrace, which can fault and take the rest with it */
   if (s_hooks.guest_brief)
      s_hooks.guest_brief();

   {
      const char *name = strsignal(sig);
      char line[128];
      int n = snprintf(line, sizeof(line), "%s!\n",
            name ? name : "Unknown core dumping signal");
      if (n > 0)
      {
         ssize_t w = write(STDOUT_FILENO, line, (size_t)n < sizeof(line) ? (size_t)n : sizeof(line) - 1);
         (void)w;
      }
   }

#ifdef __ANDROID__
   {
      android_unwind_t st;
      st.frames   = frames;
      st.count    = 0;
      st.capacity = 128;
      _Unwind_Backtrace(android_frame, &st);
      count = st.count;
   }
#else
   count = (size_t)backtrace(frames, 128);
#endif
#if defined(__linux__) && defined(__x86_64__)
   /* the deepest entry is the handler's: the crash's address in its place */
   if (count)
      frames[0] = (void*)((ucontext_t*)context)->uc_mcontext.gregs[REG_RIP];
#endif

   crash_log_printf("Error: signal %d:", sig);
#if defined(__ANDROID__)
   print_android_backtrace(frames, count);
#elif defined(__linux__)
   {
      /* as backtrace_symbols writes them, but without its allocation: a
       * crash inside malloc would hang the report on malloc's lock */
      size_t i;
      for (i = 0; i < count; i++)
      {
         char line[LINE_MAX_], out[LINE_MAX_], a[20], b[20];
         const uintptr_t addr = (uintptr_t)frames[i];
         Dl_info info;
         memset(&info, 0, sizeof(info));
         if (dladdr(frames[i], &info) && info.dli_fname)
         {
            if (info.dli_sname)
               snprintf(line, sizeof(line), "%s(%s+%s) [%s]", info.dli_fname,
                     info.dli_sname, hex64(a, addr - (uintptr_t)info.dli_saddr), hex64(b, addr));
            else
               snprintf(line, sizeof(line), "%s(+%s) [%s]", info.dli_fname,
                     hex64(a, addr - (uintptr_t)info.dli_fbase), hex64(b, addr));
         }
         else
            snprintf(line, sizeof(line), "[%s]", hex64(b, addr));
         crash_format_frame(line, out, sizeof(out));
         crash_log_line(out);
      }
   }
#else
   backtrace_symbols_fd(frames, (int)count, STDERR_FILENO);
#endif

   {
      static const char where[] = "\nStacktrace and additional info written to:\n";
      write_stderr(where, sizeof(where) - 1);
   }
   write_stderr(s_log_path, strlen(s_log_path));
   write_stderr("\n", 1);

   crash_log_channels(false, true);
   if (s_hooks.report)
      s_hooks.report();
   crash_log_channels(true, true);

   if (s_hand_to_previous)
   {
      hand_to_previous(sig, info);
      return;
   }
   if (s_hooks.dump_mode && s_hooks.dump_mode())
   {
      /* the default action, which dumps core */
      signal(sig, SIG_DFL);
      raise(sig);
      return;
   }
   _Exit(1);
}

static void crash_interrupt(int sig)
{
   /* Ctrl+C in a console: no clean way out yet, and every way out but this
    * ends in a SIGABRT from threads being destroyed */
   (void)sig;
   _Exit(0);
}

void crash_handler_init(void)
{
   struct sigaction action;
   size_t i;
#ifndef __ANDROID__
   {
      /* the first backtrace() loads the unwinder, which allocates: done
       * here, not in a handler */
      void *frame[1];
      backtrace(frame, 1);
   }
#endif
   for (i = 0; i < SIGNAL_COUNT; i++)
      sigaction(s_signals[i], NULL, &s_previous[i]);
   s_installed = true;

   memset(&action, 0, sizeof(action));
   sigfillset(&action.sa_mask);
   if (!s_hand_to_previous)
   {
      /* Ctrl+C and SIGTERM stay the frontend's in a library */
      action.sa_handler = crash_interrupt;
      sigaction(SIGINT, &action, NULL);
      sigaction(SIGTERM, &action, NULL);
   }
   action.sa_handler   = NULL;
   action.sa_flags     = SA_SIGINFO;
   action.sa_sigaction = crash_signal;
   for (i = 2; i < SIGNAL_COUNT; i++)
      sigaction(s_signals[i], &action, NULL);
}

void crash_handler_shutdown(void)
{
   size_t i;
   if (!s_installed)
      return;
   for (i = 0; i < SIGNAL_COUNT; i++)
      sigaction(s_signals[i], &s_previous[i], NULL);
   s_installed = false;
}

#else
/* ---- Windows ------------------------------------------------------------ */

static LPTOP_LEVEL_EXCEPTION_FILTER s_previous_filter;

static const char *base_name(const char *path)
{
   const char *s = path + strlen(path);
   while (s > path && s[-1] != '\\' && s[-1] != '/')
      s--;
   return s;
}

static BOOL CALLBACK minidump_callback(PVOID param,
      const PMINIDUMP_CALLBACK_INPUT in, PMINIDUMP_CALLBACK_OUTPUT out)
{
   (void)param;
   if (!in || !out)
      return FALSE;
   switch (in->CallbackType)
   {
      case IncludeModuleCallback:
      case IncludeThreadCallback:
      case ThreadCallback:
      case ThreadExCallback:
         return TRUE;
      case ModuleCallback:
         if (!(out->ModuleWriteFlags & ModuleReferencedByMemory))
            out->ModuleWriteFlags &= ~ModuleWriteModule;
         return TRUE;
      default:
         break;
   }
   return FALSE;
}

/* dir\prefix_YYYYMMDD_hhmmss.ext, in UTC */
static void stamped_path(char *out, size_t size, const char *prefix, const char *ext)
{
   SYSTEMTIME t;
   GetSystemTime(&t);
   snprintf(out, size, "%s\\%s_%04u%02u%02u_%02u%02u%02u.%s", s_dump_dir, prefix,
         (unsigned)t.wYear, (unsigned)t.wMonth, (unsigned)t.wDay,
         (unsigned)t.wHour, (unsigned)t.wMinute, (unsigned)t.wSecond, ext);
}

static bool write_minidump(int mode, EXCEPTION_POINTERS *pep)
{
   char path[1200];
   wchar_t *wdir, *wpath;
   HANDLE file;
   MINIDUMP_EXCEPTION_INFORMATION mdei;
   MINIDUMP_CALLBACK_INFORMATION mci;
   MINIDUMP_TYPE type;
   BOOL ok;
   if (!mode)
      return true;
   if (!s_dump_dir[0] || !(wdir = utf8_to_utf16_string_alloc(s_dump_dir)))
      return false;
   CreateDirectoryW(wdir, NULL);
   free(wdir);
   stamped_path(path, sizeof(path), "crash", "dmp");
   if (!(wpath = utf8_to_utf16_string_alloc(path)))
      return false;
   file = CreateFileW(wpath, GENERIC_READ | GENERIC_WRITE, 0, NULL,
         CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
   free(wpath);
   if (file == INVALID_HANDLE_VALUE)
      return false;
   mdei.ThreadId          = GetCurrentThreadId();
   mdei.ExceptionPointers = pep;
   mdei.ClientPointers    = FALSE;
   mci.CallbackRoutine    = (MINIDUMP_CALLBACK_ROUTINE)minidump_callback;
   mci.CallbackParam      = NULL;
   if (mode == 2)
      type = (MINIDUMP_TYPE)(MiniDumpWithPrivateReadWriteMemory | MiniDumpWithDataSegs
            | MiniDumpWithHandleData | MiniDumpWithFullMemoryInfo
            | MiniDumpWithThreadInfo | MiniDumpWithUnloadedModules);
   else
      type = (MINIDUMP_TYPE)(MiniDumpWithIndirectlyReferencedMemory | MiniDumpScanMemory);
   ok = MiniDumpWriteDump(GetCurrentProcess(), GetCurrentProcessId(), file, type,
         &mdei, NULL, &mci);
   CloseHandle(file);
   return ok != FALSE;
}

static void log_stack_trace(void)
{
   HANDLE process = GetCurrentProcess();
   union
   {
      SYMBOL_INFO info;
      char room[sizeof(SYMBOL_INFO) + 256];
   } sym;
   void *stack[64];
   unsigned i, frames;
   SymInitialize(process, NULL, TRUE);
   frames = CaptureStackBackTrace(0, 40, stack, NULL);
   crash_log_header("Stack trace");
   for (i = 0; i < frames; i++)
   {
      const DWORD64 addr = (DWORD64)(uintptr_t)stack[i];
      char module[512], a[20], b[20];
      HMODULE m;
      memset(&sym, 0, sizeof(sym));
      sym.info.SizeOfStruct = sizeof(SYMBOL_INFO);
      sym.info.MaxNameLen   = 255;
      if (!SymFromAddr(process, addr, NULL, &sym.info))
         sym.info.Name[0] = '\0';
      module[0] = '\0';
      if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS
               | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR)(uintptr_t)addr, &m))
      {
         GetModuleFileNameA(m, module, sizeof(module));
         module[sizeof(module) - 1] = '\0';
         crash_log_printf("%s +%s %-16s %s", hex64(a, addr),
               hex64(b, addr - (DWORD64)(uintptr_t)m), base_name(module), sym.info.Name);
      }
      else
         crash_log_printf("%s +0x0 %-16s %s", hex64(a, addr), "NULL", sym.info.Name);
   }
}

static void create_crash_log(EXCEPTION_POINTERS *e)
{
   const int mode = s_hooks.dump_mode ? s_hooks.dump_mode() : 0;
   bool dumped;
   char a[20], b[20], c[20];
   if (!crash_log_begin())
      return;
   /* the log only: a crash in a GUI-less process has no console */
   crash_log_channels(false, true);
   dumped = write_minidump(mode, e);
   if (!dumped)
      crash_log_printf("couldn't write minidump %s", hex64(a, GetLastError()));
   crash_log_line("");
   crash_log_printf("Crashlog for %s", s_build_name);
   {
      SYSTEMTIME t;
      GetSystemTime(&t);
      crash_log_printf("Date: %02u-%02u-%04u %02u:%02u:%02u", (unsigned)t.wDay,
            (unsigned)t.wMonth, (unsigned)t.wYear, (unsigned)t.wHour,
            (unsigned)t.wMinute, (unsigned)t.wSecond);
      crash_log_line("");
   }
   log_stack_trace();
   if (e->ExceptionRecord)
   {
      const uintptr_t at = (uintptr_t)e->ExceptionRecord->ExceptionAddress;
      char module[512];
      HMODULE m;
      if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS
               | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR)at, &m))
      {
         module[0] = '\0';
         GetModuleFileNameA(m, module, sizeof(module));
         module[sizeof(module) - 1] = '\0';
         crash_log_printf("Exception %s at %s(+%s) in module %s",
               hex64(a, (uint32_t)e->ExceptionRecord->ExceptionCode), hex64(b, at),
               hex64(c, at - (uintptr_t)m), base_name(module));
      }
      else
         crash_log_printf("Exception %s at %s",
               hex64(a, (uint32_t)e->ExceptionRecord->ExceptionCode), hex64(b, at));
   }
   crash_log_printf("process at %s", hex64(a, (uintptr_t)GetModuleHandle(NULL)));
#if defined(_M_X64) || defined(__x86_64__)
   {
      const CONTEXT *c = e->ContextRecord;
      crash_log_line("");
      crash_log_printf("RAX=%016llx RBX=%016llx RCX=%016llx RDX=%016llx",
            (unsigned long long)c->Rax, (unsigned long long)c->Rbx,
            (unsigned long long)c->Rcx, (unsigned long long)c->Rdx);
      crash_log_printf("RSP=%016llx RBP=%016llx RDI=%016llx RSI=%016llx",
            (unsigned long long)c->Rsp, (unsigned long long)c->Rbp,
            (unsigned long long)c->Rdi, (unsigned long long)c->Rsi);
      crash_log_printf("R8 =%016llx R9 =%016llx R10=%016llx R11=%016llx",
            (unsigned long long)c->R8, (unsigned long long)c->R9,
            (unsigned long long)c->R10, (unsigned long long)c->R11);
      crash_log_printf("R12=%016llx R13=%016llx R14=%016llx R15=%016llx",
            (unsigned long long)c->R12, (unsigned long long)c->R13,
            (unsigned long long)c->R14, (unsigned long long)c->R15);
   }
#endif
   if (s_hooks.report)
      s_hooks.report();
   crash_log_channels(true, true);

   /* the log beside the dump */
   if (dumped && mode && s_log_path[0])
   {
      char path[1200];
      wchar_t *from, *to;
      stamped_path(path, sizeof(path), "log", "txt");
      from = utf8_to_utf16_string_alloc(s_log_path);
      to   = utf8_to_utf16_string_alloc(path);
      if (from && to)
         CopyFileW(from, to, FALSE);
      free(from);
      free(to);
   }
}

static LONG WINAPI crash_filter(EXCEPTION_POINTERS *e)
{
   create_crash_log(e);
   if (s_hand_to_previous)
      return s_previous_filter ? s_previous_filter(e) : EXCEPTION_CONTINUE_SEARCH;
   exit(0);
   return EXCEPTION_NONCONTINUABLE_EXCEPTION;
}

void crash_handler_init(void)
{
   s_previous_filter = SetUnhandledExceptionFilter(crash_filter);
   s_installed       = true;
   SetErrorMode(SEM_FAILCRITICALERRORS);
}

void crash_handler_shutdown(void)
{
   if (!s_installed)
      return;
   SetUnhandledExceptionFilter(s_previous_filter);
   s_previous_filter = NULL;
   s_installed       = false;
}
#endif
