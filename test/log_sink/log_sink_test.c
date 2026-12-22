/* log.txt (src/Cemu/Logging/log_sink.c): nothing written before the sink
 * is ready, the time a line starts with, the names lines are filtered by,
 * a line with and without its time and newline, short and long, opening an
 * open file and one that cannot be, lines from eight threads at once all
 * there and whole, the file closed and opened under them two hundred times
 * with nothing torn or left as a hole, and nothing written while it is
 * closed. C89, as the C89 lane builds it. */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <boolean.h>
#include <retro_atomic.h>
#include <rthreads/rthreads.h>

#include "Cemu/Logging/log_sink.h"

static int s_failures;

#define CHECK(c) do { if (!(c)) { fprintf(stderr, "%s:%d: %s\n", \
   __FILE__, __LINE__, #c); s_failures++; } } while (0)

#define PATH "log_sink_test.txt"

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

static long file_size(const char *path)
{
   long len;
   char *data = read_all(path, &len);
   free(data);
   return data ? len : -1;
}

static bool is_digit(char c)
{
   return c >= '0' && c <= '9';
}

/* "[hh:mm:ss.mmm] " with each field in range */
static bool is_stamp(const char *s)
{
   int i;
   static const char shape[] = "[00:00:00.000] ";
   for (i = 0; i < LOG_SINK_STAMP_LEN; i++)
      if (shape[i] == '0' ? !is_digit(s[i]) : s[i] != shape[i])
         return false;
   return (s[1] - '0') * 10 + (s[2] - '0') < 24
      && s[4] < '6' && s[7] < '6';
}

static void test_before_init(void)
{
   /* a gate never set up is not one: nothing goes anywhere */
   remove(PATH);
   log_sink_line("early", 5, true, true);
   log_sink_write("early", 5);
   CHECK(!log_sink_is_open());
   CHECK(!log_sink_open(PATH));
   CHECK(file_size(PATH) < 0);
}

static void test_stamp_and_names(void)
{
   char s[LOG_SINK_STAMP_LEN + 1];
   log_sink_stamp(s, 1, 2, 3, 45);
   CHECK(strcmp(s, "[01:02:03.045] ") == 0);
   log_sink_stamp(s, 23, 59, 58, 999);
   CHECK(strcmp(s, "[23:59:58.999] ") == 0);
   log_sink_stamp(s, 0, 0, 0, 100);
   CHECK(strcmp(s, "[00:00:00.100] ") == 0);
   memset(s, 'x', sizeof(s));
   log_sink_stamp_now(s);
   CHECK(is_stamp(s) && s[LOG_SINK_STAMP_LEN] == '\0');

   CHECK(strcmp(log_sink_type_name(2), "Unsupported API calls") == 0);
   CHECK(strcmp(log_sink_type_name(61), "Invalid API usage") == 0);
   CHECK(strcmp(log_sink_type_name(0), "Coreinit File-Access") == 0);
   CHECK(strcmp(log_sink_type_name(3), "Coreinit Thread-Synchronization") == 0);
   CHECK(strcmp(log_sink_type_name(46), "System APIs") == 0);
   CHECK(strcmp(log_sink_type_name(12), "Vulkan validation layer") == 0);
   /* Force, Placeholder and the recompiler's go out unfiltered */
   CHECK(log_sink_type_name(63) == NULL);
   CHECK(log_sink_type_name(62) == NULL);
   CHECK(log_sink_type_name(60) == NULL);
   CHECK(log_sink_type_name(-1) == NULL);
}

static void test_enabled(void)
{
   CHECK(log_sink_enabled());
   CHECK(log_sink_set_enabled(false));
   CHECK(!log_sink_enabled());
   CHECK(!log_sink_set_enabled(false));
   CHECK(!log_sink_set_enabled(true));
   CHECK(log_sink_enabled());
}

static void test_lines(void)
{
   static char big[2000];
   char *data;
   long len;
   size_t i;
   for (i = 0; i < sizeof(big); i++)
      big[i] = (char)('a' + i % 26);

   CHECK(!log_sink_open("no_such_folder_here/log.txt"));
   CHECK(!log_sink_is_open());

   CHECK(log_sink_open(PATH));
   CHECK(log_sink_is_open());
   log_sink_line("one", 3, true, true);
   log_sink_line("two", 3, false, true);
   log_sink_line("three", 5, false, false);
   log_sink_line("", 0, false, false);
   log_sink_write("|raw|", 5);
   log_sink_write("", 0);
   log_sink_line("", 0, false, true);
   /* past one write's worth: written from where it lies */
   log_sink_line(big, sizeof(big), true, true);
   log_sink_line(big, 512 - LOG_SINK_STAMP_LEN - 1, true, true);
   log_sink_line(big, 512 - LOG_SINK_STAMP_LEN, true, true);
   /* opening it again keeps it, and what is in it */
   CHECK(log_sink_open(PATH));
   log_sink_line("end", 3, false, true);
   log_sink_close();
   CHECK(!log_sink_is_open());

   data = read_all(PATH, &len);
   CHECK(data != NULL);
   if (!data)
      return;
   {
      const char *p = data;
      const long want = LOG_SINK_STAMP_LEN + 4 + 4 + 5 + 5 + 1
         + (LOG_SINK_STAMP_LEN + 2000 + 1)
         + 512 + (512 + 1) + 4;
      CHECK(len == want);
      if (len != want)
      {
         free(data);
         return;
      }
      CHECK(is_stamp(p) && memcmp(p + LOG_SINK_STAMP_LEN, "one\n", 4) == 0);
      p += LOG_SINK_STAMP_LEN + 4;
      CHECK(memcmp(p, "two\nthree|raw|\n", 15) == 0);
      p += 15;
      CHECK(is_stamp(p) && memcmp(p + LOG_SINK_STAMP_LEN, big, 2000) == 0
            && p[LOG_SINK_STAMP_LEN + 2000] == '\n');
      p += LOG_SINK_STAMP_LEN + 2001;
      CHECK(is_stamp(p) && memcmp(p + LOG_SINK_STAMP_LEN, big, 512 - LOG_SINK_STAMP_LEN - 1) == 0
            && p[511] == '\n');
      p += 512;
      CHECK(is_stamp(p) && memcmp(p + LOG_SINK_STAMP_LEN, big, 512 - LOG_SINK_STAMP_LEN) == 0
            && p[512] == '\n');
      p += 513;
      CHECK(memcmp(p, "end\n", 4) == 0);
   }
   free(data);

   /* closed: nothing written, and closing again is nothing */
   log_sink_line("late", 4, true, true);
   log_sink_write("late", 4);
   log_sink_close();
   CHECK(file_size(PATH) == len);

   /* opened again: a new, empty file */
   CHECK(log_sink_open(PATH));
   log_sink_line("new", 3, false, true);
   log_sink_close();
   CHECK(file_size(PATH) == 4);
}

#define THREADS 8
#define LINES 2000

/* "T<t>:<seq>:" then a letter for the thread, long enough to straddle one
 * write's worth, and a newline */
static size_t make_line(char *out, int t, int seq)
{
   int n = sprintf(out, "T%d:%d:", t, seq);
   int fill = 200 + (seq * 37) % 700;
   memset(out + n, 'a' + t, (size_t)fill);
   out[n + fill] = '\n';
   return (size_t)(n + fill + 1);
}

/* the line at p whole: returns its length, 0 if torn */
static size_t whole_line(const char *p, const char *end)
{
   char want[1000];
   int t, seq;
   size_t n;
   if (sscanf(p, "T%d:%d:", &t, &seq) != 2 || t < 0 || t >= THREADS || seq < 0)
      return 0;
   n = make_line(want, t, seq);
   if ((size_t)(end - p) < n || memcmp(p, want, n) != 0)
      return 0;
   return n;
}

static retro_atomic_int_t s_stop;
static long s_written[THREADS];

static void writer(void *arg)
{
   int t = (int)(size_t)arg;
   char line[1000];
   int i;
   for (i = 0; i < LINES; i++)
   {
      size_t n = make_line(line, t, i);
      /* both ways in: the line call, and a bare write */
      if (i & 1)
         log_sink_write(line, n);
      else
         log_sink_line(line, n - 1, false, true);
      s_written[t] += (long)n;
   }
}

static void toggled_writer(void *arg)
{
   int t = (int)(size_t)arg;
   char line[1000];
   int i;
   for (i = 0; !retro_atomic_load_acquire_int(&s_stop); i++)
   {
      size_t n = make_line(line, t, i % 100000);
      log_sink_line(line, n - 1, false, true);
   }
}

static void check_lines(long *count)
{
   long len;
   char *data = read_all(PATH, &len);
   const char *p, *end;
   *count = -1;
   CHECK(data != NULL);
   if (!data)
      return;
   *count = 0;
   p = data;
   end = data + len;
   while (p < end)
   {
      size_t n = whole_line(p, end);
      if (!n)
      {
         CHECK(!"a line torn, or a hole");
         break;
      }
      p += n;
      (*count)++;
   }
   free(data);
}

static void test_threads(void)
{
   sthread_t *threads[THREADS];
   long count, total = 0;
   int i;
   CHECK(log_sink_open(PATH));
   for (i = 0; i < THREADS; i++)
      threads[i] = sthread_create(writer, (void*)(size_t)i);
   for (i = 0; i < THREADS; i++)
   {
      CHECK(threads[i] != NULL);
      if (threads[i])
         sthread_join(threads[i]);
      total += s_written[i];
   }
   log_sink_close();
   CHECK(file_size(PATH) == total);
   check_lines(&count);
   CHECK(count == (long)THREADS * LINES);
}

static void test_toggled(void)
{
   sthread_t *threads[THREADS];
   long count;
   int i, round;
   CHECK(log_sink_open(PATH));
   retro_atomic_int_init(&s_stop, 0);
   for (i = 0; i < THREADS; i++)
      threads[i] = sthread_create(toggled_writer, (void*)(size_t)i);
   for (round = 0; round < 200; round++)
   {
      log_sink_close();
      CHECK(!log_sink_is_open());
      CHECK(log_sink_open(PATH));
   }
   retro_atomic_store_release_int(&s_stop, 1);
   for (i = 0; i < THREADS; i++)
      if (threads[i])
         sthread_join(threads[i]);
   log_sink_close();
   /* what the last opening got: every line whole, no hole */
   check_lines(&count);
   CHECK(count >= 0);
}

int main(void)
{
   test_before_init();
   CHECK(log_sink_init());
   CHECK(log_sink_init());
   test_stamp_and_names();
   test_enabled();
   test_lines();
   test_threads();
   test_toggled();
   remove(PATH);
   if (s_failures)
   {
      fprintf(stderr, "log_sink_test: %d failed\n", s_failures);
      return 1;
   }
   printf("log_sink_test: all passed\n");
   return 0;
}
