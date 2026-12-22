/* log.txt, with no lock and nothing allocated (log_sink.h) */

/* pwrite, localtime_r and O_CLOEXEC, also under -std=c89 */
#if !defined(_WIN32) && !defined(_POSIX_C_SOURCE)
#define _POSIX_C_SOURCE 200809L
#endif

#include <stdint.h>
#include <string.h>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <stdlib.h>
#include <encodings/utf.h>
#else
#include <errno.h>
#include <fcntl.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>
#endif

#include <retro_atomic.h>

#include "util/helpers/use_gate.h"
#include "log_sink.h"

/* a line this long or shorter goes out in one write */
#define LOG_SINK_ONE_WRITE 512

#ifdef _WIN32
typedef HANDLE log_handle_t;
#else
typedef int log_handle_t;
#endif

/* The gate's users write; the file, whether it is open and where it ends
 * change only while a change has the gate to itself. s_ready keeps lines logged before
 * log_sink_init away from a gate that is not one yet. */
static use_gate_t s_gate;
static retro_atomic_int_t s_ready;
static retro_atomic_int_t s_enabled;
static retro_atomic_64_t s_end;
static log_handle_t s_file;
static bool s_open;

bool log_sink_init(void)
{
   if (retro_atomic_load_acquire_int(&s_ready))
      return true;
   if (!use_gate_init(&s_gate))
      return false;
   retro_atomic_int_init(&s_enabled, 1);
   retro_atomic_64_init(&s_end, 0);
   retro_atomic_store_release_int(&s_ready, 1);
   return true;
}

#ifdef _WIN32
static bool log_open_handle(const char *path, log_handle_t *out)
{
   wchar_t *wpath = utf8_to_utf16_string_alloc(path);
   HANDLE h;
   if (!wpath)
      return false;
   h = CreateFileW(wpath, GENERIC_WRITE,
         FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL,
         CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
   free(wpath);
   if (h == INVALID_HANDLE_VALUE)
      return false;
   *out = h;
   return true;
}

static void log_write_at(const char *data, size_t len, int64_t at)
{
   while (len)
   {
      OVERLAPPED ov;
      DWORD done  = 0;
      DWORD chunk = len > 0x40000000 ? 0x40000000 : (DWORD)len;
      memset(&ov, 0, sizeof(ov));
      ov.Offset     = (DWORD)at;
      ov.OffsetHigh = (DWORD)((uint64_t)at >> 32);
      if (!WriteFile(s_file, data, chunk, &done, &ov) || !done)
         return;
      data += done;
      len  -= done;
      at   += done;
   }
}

static void log_close_handle(void)
{
   CloseHandle(s_file);
}

void log_sink_stamp_now(char *out)
{
   SYSTEMTIME t;
   GetLocalTime(&t);
   log_sink_stamp(out, t.wHour, t.wMinute, t.wSecond, t.wMilliseconds);
}
#else
static bool log_open_handle(const char *path, log_handle_t *out)
{
   int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
   if (fd < 0)
      return false;
   *out = fd;
   return true;
}

static void log_write_at(const char *data, size_t len, int64_t at)
{
   while (len)
   {
      ssize_t done = pwrite(s_file, data, len, (off_t)at);
      if (done < 0 && errno == EINTR)
         continue;
      if (done <= 0)
         return;
      data += done;
      len  -= (size_t)done;
      at   += done;
   }
}

static void log_close_handle(void)
{
   close(s_file);
}

void log_sink_stamp_now(char *out)
{
   struct timeval tv;
   struct tm t;
   time_t s;
   gettimeofday(&tv, NULL);
   s = (time_t)tv.tv_sec;
   memset(&t, 0, sizeof(t));
   localtime_r(&s, &t);
   log_sink_stamp(out, t.tm_hour, t.tm_min, t.tm_sec, (int)(tv.tv_usec / 1000));
}
#endif

bool log_sink_open(const char *path)
{
   bool ok;
   if (!retro_atomic_load_acquire_int(&s_ready))
      return false;
   if (use_gate_is_open(&s_gate))
      return true;
   use_gate_change_begin(&s_gate);
   /* another change may have opened it first */
   if (!s_open && log_open_handle(path, &s_file))
   {
      retro_atomic_store_release_64(&s_end, 0);
      s_open = true;
   }
   ok = s_open;
   use_gate_change_end(&s_gate, ok);
   return ok;
}

void log_sink_close(void)
{
   if (!retro_atomic_load_acquire_int(&s_ready)
         || !use_gate_is_open(&s_gate))
      return;
   /* the lines already being written are let finish first */
   use_gate_change_begin(&s_gate);
   if (s_open)
      log_close_handle();
   s_open = false;
   use_gate_change_end(&s_gate, false);
}

bool log_sink_is_open(void)
{
   return retro_atomic_load_acquire_int(&s_ready)
      && use_gate_is_open(&s_gate);
}

bool log_sink_set_enabled(bool enabled)
{
   return retro_atomic_exchange_int(&s_enabled, enabled ? 1 : 0) != 0;
}

bool log_sink_enabled(void)
{
   return retro_atomic_load_acquire_int(&s_enabled) != 0;
}

void log_sink_write(const char *data, size_t len)
{
   if (!len || !retro_atomic_load_acquire_int(&s_ready)
         || !use_gate_enter(&s_gate))
      return;
   log_write_at(data, len, retro_atomic_fetch_add_64(&s_end, (int64_t)len));
   use_gate_leave(&s_gate);
}

void log_sink_line(const char *text, size_t len, bool date, bool new_line)
{
   char line[LOG_SINK_ONE_WRITE];
   char stamp[LOG_SINK_STAMP_LEN + 1];
   size_t pre = 0, total;
   int64_t at;
   if (!retro_atomic_load_acquire_int(&s_ready)
         || !use_gate_enter(&s_gate))
      return;
   if (date)
   {
      log_sink_stamp_now(stamp);
      pre = LOG_SINK_STAMP_LEN;
   }
   total = pre + len + (new_line ? 1 : 0);
   if (total)
   {
      at = retro_atomic_fetch_add_64(&s_end, (int64_t)total);
      if (total <= sizeof(line))
      {
         memcpy(line, stamp, pre);
         memcpy(line + pre, text, len);
         if (new_line)
            line[pre + len] = '\n';
         log_write_at(line, total, at);
      }
      else
      {
         /* the caller's text where it lies, into the place kept for it */
         log_write_at(stamp, pre, at);
         log_write_at(text, len, at + (int64_t)pre);
         if (new_line)
            log_write_at("\n", 1, at + (int64_t)(pre + len));
      }
   }
   use_gate_leave(&s_gate);
}

static void log_two_digits(char *out, int v)
{
   out[0] = (char)('0' + v / 10 % 10);
   out[1] = (char)('0' + v % 10);
}

void log_sink_stamp(char *out, int hour, int minute, int second, int ms)
{
   out[0] = '[';
   log_two_digits(out + 1, hour);
   out[3] = ':';
   log_two_digits(out + 4, minute);
   out[6] = ':';
   log_two_digits(out + 7, second);
   out[9]  = '.';
   out[10] = (char)('0' + ms / 100 % 10);
   log_two_digits(out + 11, ms % 100);
   out[13] = ']';
   out[14] = ' ';
   out[15] = '\0';
}

const char *log_sink_type_name(int type)
{
   /* LogType's values (CemuLogging.h) */
   switch (type)
   {
      case 2:  return "Unsupported API calls";
      case 61: return "Invalid API usage";
      case 17: return "Coreinit Logging";
      case 0:  return "Coreinit File-Access";
      case 3:  return "Coreinit Thread-Synchronization";
      case 8:  return "Coreinit Memory";
      case 15: return "Coreinit MP";
      case 16: return "Coreinit Thread";
      case 13: return "nn::nfp";
      case 24: return "nn::fp";
      case 25: return "nn::boss";
      case 1:  return "GX2";
      case 4:  return "Audio";
      case 5:  return "Input";
      case 6:  return "Socket";
      case 7:  return "Save";
      case 46: return "System APIs";
      case 9:  return "H264";
      case 43: return "NFC";
      case 44: return "NTAG";
      case 14: return "Graphic pack patches";
      case 11: return "Texture cache";
      case 29: return "Texture readback";
      case 10: return "OpenGL debug output";
      case 12: return "Vulkan validation layer";
      default: break;
   }
   return NULL;
}
