#ifndef COMMON_EXCEPTIONHANDLER_CRASH_HANDLER_H
#define COMMON_EXCEPTIONHANDLER_CRASH_HANDLER_H

/* The host side of a crash: the signal handlers (POSIX) or the unhandled
 * exception filter (Windows), the report's host part - registers, where
 * they point, the backtrace with its symbols, a minidump on Windows - and
 * handing the crash on to whoever handled it before. C89.
 *
 * Everything the report needs from the emulator (what the guest was
 * running, the recompiler's tables, the settings) comes through hooks set
 * before crash_handler_init, and the paths are copied in then: nothing on
 * the way out formats a string on the heap, and on POSIX the report is
 * written with write() and the log's positional writes, which a signal
 * handler may call. */

#include <stddef.h>
#include <stdint.h>

#include <boolean.h>
#include <retro_common_api.h>

RETRO_BEGIN_DECLS

typedef struct crash_hooks
{
   /* one line of where the guest was, written first */
   void (*guest_brief)(void);
   /* the rest of the emulator's part of the report */
   void (*report)(void);
   /* what the thread was doing (Breadcrumb.h), or NULL */
   const char *(*breadcrumb)(void);
   /* a line about a faulting address the emulator knows, into out; false
    * for one it does not */
   bool (*describe_fault)(uintptr_t addr, char *out, size_t size);
   /* 0 none, 1 a dump (Windows: lite), 2 a full one (Windows) */
   int (*dump_mode)(void);
   /* a C++ symbol's name as written, into out; false for one it is not */
   bool (*demangle)(const char *symbol, char *out, size_t size);
} crash_hooks_t;

/* before crash_handler_init; the strings are copied */
void crash_handler_set_hooks(const crash_hooks_t *hooks);
void crash_handler_set_paths(const char *log_path, const char *dump_dir);
void crash_handler_set_build_name(const char *name);
/* a crash is reported and then handed to the handler there was before
 * (a library in a process that is not its own) */
void crash_handler_hand_to_previous(void);

void crash_handler_init(void);
/* what init replaced, put back */
void crash_handler_shutdown(void);

/* The report. crash_log_begin is true only for the first crash, and opens
 * the log if it is closed. Lines go to stderr and to the log, as set. */
bool crash_log_begin(void);
void crash_log_channels(bool to_stderr, bool to_log);
void crash_log_write(const char *text, size_t len, bool new_line);
void crash_log_line(const char *text);
void crash_log_printf(const char *fmt, ...);
void crash_log_header(const char *header);

/* the /proc/self/maps line holding addr, cut to its trailing spaces, and
 * addr's offset into it; "null" and "unmapped" for those, from text the
 * caller read (testable without a crash) */
void crash_describe_in_maps(const char *maps, size_t maps_len,
      uintptr_t addr, char *out, size_t size);

/* a backtrace_symbols line "module(symbol+0xoff) [0xaddr]" with its
 * symbol demangled (through the hook), or looked up in the module's own symbol table where
 * the line has none; the line as it was otherwise */
void crash_format_frame(const char *line, char *out, size_t size);

RETRO_END_DECLS

#endif
