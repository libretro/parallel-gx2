#ifndef CEMU_LOGGING_LOG_SINK_H
#define CEMU_LOGGING_LOG_SINK_H

/* log.txt, written from any thread with no lock and nothing allocated.
 * C89.
 *
 * A line reserves its place in the file with one atomic add and is written
 * there with positional writes, straight from the caller's text: lines
 * from every thread come out whole and none is lost, without relying on
 * the system to keep appends whole (Wine does not). Nothing is held in the
 * process, so a line is in the file (the page cache) as soon as the call
 * returns, which is what a crash report needs.
 *
 * Opening and closing take turns (use_gate.h): a close turns new lines
 * away, waits for the ones already being written and then closes. */

#include <stddef.h>

#include <boolean.h>
#include <retro_common_api.h>

RETRO_BEGIN_DECLS

/* "[hh:mm:ss.mmm] " */
#define LOG_SINK_STAMP_LEN 15

/* once, before anything else here; the sink is never freed, as a detached
 * thread may still log at exit */
bool log_sink_init(void);

/* path in UTF-8; created empty unless it is already open */
bool log_sink_open(const char *path);
void log_sink_close(void);
/* a look, not a promise */
bool log_sink_is_open(void);

/* whether log.txt is wanted at all; returns what it was */
bool log_sink_set_enabled(bool enabled);
bool log_sink_enabled(void);

/* any thread: dropped while the file is closed */
void log_sink_write(const char *data, size_t len);
/* text with the time before it and a newline after it, as asked, in one
 * place in the file */
void log_sink_line(const char *text, size_t len, bool date, bool new_line);

/* the time as a line starts with it, into out (LOG_SINK_STAMP_LEN + 1) */
void log_sink_stamp(char *out, int hour, int minute, int second, int ms);
void log_sink_stamp_now(char *out);

/* the name a log type's lines are filtered by, or NULL for none */
const char *log_sink_type_name(int type);

RETRO_END_DECLS

#endif
