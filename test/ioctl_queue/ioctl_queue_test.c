/* The deprecated IOSU devices' request queues
 * (src/Cafe/IOSU/legacy/ioctl_queue.c): each device's requests in the
 * order pushed, a full queue refusing, an emptied one taking requests
 * again, workers parked on six devices taking what four threads push with
 * none lost or taken twice, a shutdown letting every parked worker out and
 * keeping them out until cleared, and the wait for workers to be gone,
 * woken by the last one out or back at its deadline. C89, as the C89 lane
 * builds it. */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <boolean.h>
#include <retro_atomic.h>
#include <features/features_cpu.h>
#include <rthreads/rthreads.h>

#include "Cafe/IOSU/legacy/ioctl_queue.h"

static int s_failures;

#define CHECK(c) do { if (!(c)) { fprintf(stderr, "%s:%d: %s\n", \
   __FILE__, __LINE__, #c); s_failures++; } } while (0)

/* requests are pointers into this, never dereferenced by the queue */
#define PRODUCERS 4
#define PER_PRODUCER 3000
static char s_items[PRODUCERS * PER_PRODUCER];

#define WORKERS 6
static const unsigned s_worker_device[WORKERS] = { 4, 5, 6, 7, 8, 9 };

static void test_basics(void)
{
   unsigned i;
   char a, b, c;
   CHECK(!ioctl_queue_push(IOCTL_QUEUE_DEVICES, &a));
   CHECK(ioctl_queue_push(4, &a));
   CHECK(ioctl_queue_push(5, &c));
   CHECK(ioctl_queue_push(4, &b));
   CHECK(ioctl_queue_wait(4) == &a);
   CHECK(ioctl_queue_wait(5) == &c);
   CHECK(ioctl_queue_wait(4) == &b);

   /* full, then emptied */
   for (i = 0; i < IOCTL_QUEUE_SLOTS; i++)
      CHECK(ioctl_queue_push(7, &s_items[i]));
   CHECK(!ioctl_queue_push(7, &a));
   CHECK(ioctl_queue_push(8, &a));
   ioctl_queue_clear();
   for (i = 0; i < IOCTL_QUEUE_SLOTS; i++)
      CHECK(ioctl_queue_push(7, &s_items[i]));
   CHECK(ioctl_queue_wait(7) == &s_items[0]);
   ioctl_queue_clear();
   CHECK(ioctl_queue_push(8, &b));
   CHECK(ioctl_queue_wait(8) == &b);
}

static void test_shutdown_latch(void)
{
   char a;
   CHECK(ioctl_queue_push(6, &a));
   ioctl_queue_shutdown();
   /* out at once, request or not, and as often as asked */
   CHECK(ioctl_queue_wait(6) == NULL);
   CHECK(ioctl_queue_wait(9) == NULL);
   ioctl_queue_clear_shutdown();
   CHECK(ioctl_queue_wait(6) == &a);
}

static retro_atomic_int_t s_taken;
static unsigned char s_seen[PRODUCERS * PER_PRODUCER];
static int s_last[WORKERS][PRODUCERS];
static int s_out_of_order;

static void worker(void *arg)
{
   int w = (int)(size_t)arg;
   int p;
   for (p = 0; p < PRODUCERS; p++)
      s_last[w][p] = -1;
   ioctl_queue_worker_enter();
   for (;;)
   {
      char *e = (char*)ioctl_queue_wait(s_worker_device[w]);
      size_t n;
      if (!e)
         break;
      n = (size_t)(e - s_items);
      s_seen[n]++;
      /* one worker per device: each producer's in its order */
      p = (int)(n / PER_PRODUCER);
      if ((int)(n % PER_PRODUCER) <= s_last[w][p])
         s_out_of_order++;
      s_last[w][p] = (int)(n % PER_PRODUCER);
      retro_atomic_inc_int(&s_taken);
   }
   ioctl_queue_worker_leave();
}

static void producer(void *arg)
{
   int p = (int)(size_t)arg;
   int i;
   for (i = 0; i < PER_PRODUCER; i++)
   {
      const unsigned dev = s_worker_device[(i * 7 + p) % WORKERS];
      /* full: the worker empties it */
      while (!ioctl_queue_push(dev, &s_items[p * PER_PRODUCER + i]))
         sthread_yield();
   }
}

static void test_workers(void)
{
   sthread_t *workers[WORKERS], *producers[PRODUCERS];
   int i;
   retro_atomic_int_init(&s_taken, 0);
   CHECK(ioctl_queue_workers() == 0);
   for (i = 0; i < WORKERS; i++)
      workers[i] = sthread_create(worker, (void*)(size_t)i);
   for (i = 0; i < PRODUCERS; i++)
      producers[i] = sthread_create(producer, (void*)(size_t)i);
   for (i = 0; i < PRODUCERS; i++)
      if (producers[i])
         sthread_join(producers[i]);
   while (retro_atomic_load_acquire_int(&s_taken) < PRODUCERS * PER_PRODUCER)
      sthread_yield();
   /* parked now, every one: the shutdown lets them out */
   ioctl_queue_shutdown();
   CHECK(ioctl_queue_wait_workers(10000));
   CHECK(ioctl_queue_workers() == 0);
   for (i = 0; i < WORKERS; i++)
      if (workers[i])
         sthread_join(workers[i]);
   for (i = 0; i < PRODUCERS * PER_PRODUCER; i++)
      if (s_seen[i] != 1)
      {
         CHECK(s_seen[i] == 1);
         break;
      }
   CHECK(s_out_of_order == 0);
   ioctl_queue_clear_shutdown();
}

static retro_atomic_int_t s_go;

static void late_leaver(void *arg)
{
   (void)arg;
   while (!retro_atomic_load_acquire_int(&s_go))
      sthread_yield();
   ioctl_queue_worker_leave();
}

static void test_wait_workers(void)
{
   sthread_t *t;
   retro_time_t start;
   CHECK(ioctl_queue_wait_workers(0));
   /* one that does not leave: back at the deadline, not before */
   ioctl_queue_worker_enter();
   CHECK(ioctl_queue_workers() == 1);
   start = cpu_features_get_time_usec();
   CHECK(!ioctl_queue_wait_workers(100));
   CHECK(cpu_features_get_time_usec() - start >= 90000);
   /* and woken when it does, long before a far deadline */
   retro_atomic_int_init(&s_go, 0);
   t = sthread_create(late_leaver, NULL);
   CHECK(t != NULL);
   start = cpu_features_get_time_usec();
   retro_atomic_store_release_int(&s_go, 1);
   CHECK(ioctl_queue_wait_workers(60000));
   CHECK(cpu_features_get_time_usec() - start < 30000000);
   CHECK(ioctl_queue_workers() == 0);
   if (t)
      sthread_join(t);
}

int main(void)
{
   CHECK(ioctl_queue_init());
   test_basics();
   test_shutdown_latch();
   test_workers();
   test_wait_workers();
   if (s_failures)
   {
      fprintf(stderr, "ioctl_queue_test: %d failed\n", s_failures);
      return 1;
   }
   printf("ioctl_queue_test: all passed\n");
   return 0;
}
