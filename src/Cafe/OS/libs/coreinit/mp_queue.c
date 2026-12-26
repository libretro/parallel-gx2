/* The guest's MP task queues (mp_queue.h). The console keeps counts per
 * core; the queue's are all kept at core 1's, as Cemu did. */

#include <retro_endianness.h>

#include "mp_queue.h"

#define T_THIS    0x00
#define T_QUEUE   0x04
#define T_STATE   0x08
#define T_FUNC    0x0C
#define T_DATA    0x10
#define T_SIZE    0x14
#define T_RESULT  0x18
#define T_CORE    0x1C
#define T_RUNTIME 0x20
#define T_USER    0x28

#define Q_THIS  0x00
#define Q_STATE 0x04
#define Q_COUNT 0x08
#define Q_READY 0x0C
#define Q_RUN   0x10
#define Q_DONE  0x14
#define Q_NEXT  0x20
#define Q_END   0x2C
#define Q_TASKS 0x38
#define Q_SIZE  0x3C

#define CORES 3
/* the core whose counts are kept */
#define C1 4

static uint32_t rd(uint8_t *b, uint32_t a)
{
   return retro_get_unaligned_32be(b + a);
}

static void wr(uint8_t *b, uint32_t a, uint32_t v)
{
   retro_set_unaligned_32be(b + a, v);
}

static void add(uint8_t *b, uint32_t a, uint32_t v)
{
   wr(b, a, rd(b, a) + v);
}

void mpq_task_init(uint8_t *b, uint32_t task, uint32_t func, uint32_t data, uint32_t size)
{
   wr(b, task + T_THIS, task);
   wr(b, task + T_CORE, MP_NO_CORE);
   wr(b, task + T_FUNC, func);
   wr(b, task + T_DATA, data);
   wr(b, task + T_SIZE, size);
   wr(b, task + T_STATE, MP_TASK_INIT);
   wr(b, task + T_USER, 0);
   retro_set_unaligned_64be(b + task + T_RUNTIME, 0);
}

void mpq_task_start(uint8_t *b, uint32_t task, uint32_t core)
{
   wr(b, task + T_CORE, core);
   wr(b, task + T_STATE, MP_TASK_RUN);
}

void mpq_task_finish(uint8_t *b, uint32_t task, uint32_t result, int64_t runtime)
{
   wr(b, task + T_RESULT, result);
   wr(b, task + T_STATE, MP_TASK_DONE);
   retro_set_unaligned_64be(b + task + T_RUNTIME, (uint64_t)runtime);
}

uint32_t mpq_task_state(uint8_t *b, uint32_t task)
{
   return rd(b, task + T_STATE);
}

uint32_t mpq_task_queue(uint8_t *b, uint32_t task)
{
   return rd(b, task + T_QUEUE);
}

void mpq_task_info(uint8_t *b, uint32_t task, uint8_t *info)
{
   retro_set_unaligned_32be(info, rd(b, task + T_STATE));
   retro_set_unaligned_32be(info + 8, rd(b, task + T_CORE));
   retro_set_unaligned_64be(info + 0x10, retro_get_unaligned_64be(b + task + T_RUNTIME));
}

void mpq_init(uint8_t *b, uint32_t q, uint32_t tasks, uint32_t count)
{
   unsigned i;
   wr(b, q + Q_THIS, q);
   wr(b, q + Q_STATE, MP_TASKQ_INIT);
   wr(b, q + Q_READY, 0);
   wr(b, q + Q_COUNT, 0);
   wr(b, q + Q_RUN, 0);
   for (i = 0; i < CORES; i++)
   {
      wr(b, q + Q_DONE + i * 4, 0);
      wr(b, q + Q_NEXT + i * 4, 0);
      wr(b, q + Q_END + i * 4, 0);
   }
   wr(b, q + Q_TASKS, tasks);
   wr(b, q + Q_SIZE, count);
}

bool mpq_enqueue(uint8_t *b, uint32_t q, uint32_t task)
{
   const uint32_t state = rd(b, q + Q_STATE);
   const uint32_t end = rd(b, q + Q_END + C1);
   if (rd(b, task + T_STATE) != MP_TASK_INIT || end >= rd(b, q + Q_SIZE))
      return false;
   if (state != MP_TASKQ_INIT && state != MP_TASKQ_RUN && state != MP_TASKQ_STOPPING
         && state != MP_TASKQ_STOP && state != MP_TASKQ_DONE)
      return false;
   wr(b, task + T_QUEUE, q);
   wr(b, task + T_STATE, MP_TASK_READY);
   wr(b, q + Q_THIS, q);
   wr(b, q + Q_END + C1, end + 1);
   add(b, q + Q_COUNT, 1);
   add(b, q + Q_READY, 1);
   wr(b, rd(b, q + Q_TASKS) + end * 4, task);
   if (state == MP_TASKQ_DONE)
      wr(b, q + Q_STATE, MP_TASKQ_RUN);
   return true;
}

bool mpq_start(uint8_t *b, uint32_t q)
{
   const uint32_t state = rd(b, q + Q_STATE);
   if (state != MP_TASKQ_INIT && state != MP_TASKQ_STOP)
      return false;
   wr(b, q + Q_STATE, MP_TASKQ_RUN);
   return true;
}

bool mpq_stop(uint8_t *b, uint32_t q)
{
   if (rd(b, q + Q_STATE) != MP_TASKQ_RUN)
      return false;
   wr(b, q + Q_STATE, rd(b, q + Q_RUN) == 0 ? MP_TASKQ_STOP : MP_TASKQ_STOPPING);
   return true;
}

bool mpq_reset(uint8_t *b, uint32_t q)
{
   const uint32_t state = rd(b, q + Q_STATE);
   const uint32_t end = rd(b, q + Q_END + C1);
   const uint32_t tasks = rd(b, q + Q_TASKS);
   uint32_t i;
   if (state != MP_TASKQ_DONE && state != MP_TASKQ_STOP)
      return false;
   wr(b, q + Q_STATE, MP_TASKQ_INIT);
   wr(b, q + Q_RUN, 0);
   wr(b, q + Q_COUNT, end);
   wr(b, q + Q_READY, end);
   for (i = 0; i < CORES; i++)
   {
      wr(b, q + Q_DONE + i * 4, 0);
      wr(b, q + Q_NEXT + i * 4, 0);
   }
   for (i = 0; i < end; i++)
   {
      const uint32_t task = rd(b, tasks + i * 4);
      wr(b, task + T_RESULT, 0);
      wr(b, task + T_CORE, MP_NO_CORE);
      retro_set_unaligned_64be(b + task + T_RUNTIME, 0);
      wr(b, task + T_STATE, MP_TASK_READY);
   }
   return true;
}

void mpq_term(uint8_t *b, uint32_t q)
{
   if (rd(b, q + Q_STATE) == MP_TASKQ_RUN)
      wr(b, q + Q_STATE, MP_TASKQ_STOP);
}

void mpq_info(uint8_t *b, uint32_t q, uint8_t *info)
{
   retro_set_unaligned_32be(info, rd(b, q + Q_STATE));
   retro_set_unaligned_32be(info + 4, rd(b, q + Q_COUNT));
   retro_set_unaligned_32be(info + 8, rd(b, q + Q_READY));
   retro_set_unaligned_32be(info + 12, rd(b, q + Q_RUN));
   retro_set_unaligned_32be(info + 16, rd(b, q + Q_DONE + C1));
}

bool mpq_run_begin(uint8_t *b, uint32_t task)
{
   uint32_t q, state;
   if (rd(b, task + T_STATE) != MP_TASK_READY)
      return false;
   q = rd(b, task + T_QUEUE);
   state = rd(b, q + Q_STATE);
   if (state == MP_TASKQ_STOPPING || state == MP_TASKQ_STOP)
      return false;
   add(b, q + Q_READY, 0xFFFFFFFFu);
   add(b, q + Q_RUN, 1);
   return true;
}

void mpq_run_end(uint8_t *b, uint32_t q, uint32_t n)
{
   const uint32_t run = rd(b, q + Q_RUN) - n;
   const uint32_t done = rd(b, q + Q_DONE + C1) + n;
   wr(b, q + Q_RUN, run);
   wr(b, q + Q_DONE + C1, done);
   if (rd(b, q + Q_STATE) == MP_TASKQ_STOPPING && run == 0)
      wr(b, q + Q_STATE, MP_TASKQ_STOP);
   if (rd(b, q + Q_COUNT) == done)
      wr(b, q + Q_STATE, MP_TASKQ_DONE);
}

bool mpq_take(uint8_t *b, uint32_t q, int32_t granularity, uint32_t *first, uint32_t *n)
{
   const int32_t next = (int32_t)rd(b, q + Q_NEXT + C1);
   const int32_t end = (int32_t)rd(b, q + Q_END + C1);
   int64_t to;
   if (next == end || end < next)
      return false;
   /* at least one: none at all ran nothing, for good */
   to = (int64_t)next + (granularity < 1 ? 1 : granularity);
   if ((int64_t)end < to)
      to = end;
   *first = (uint32_t)next;
   *n = (uint32_t)(to - next);
   wr(b, q + Q_NEXT + C1, (uint32_t)to);
   add(b, q + Q_READY, 0u - *n);
   add(b, q + Q_RUN, *n);
   return true;
}

uint32_t mpq_deque(uint8_t *b, uint32_t q)
{
   const uint32_t next = rd(b, q + Q_NEXT + C1);
   if (rd(b, q + Q_STATE) != MP_TASKQ_RUN || next == rd(b, q + Q_END + C1))
      return 0;
   wr(b, q + Q_NEXT + C1, next + 1);
   return rd(b, rd(b, q + Q_TASKS) + next * 4);
}

uint32_t mpq_deque_tasks(uint8_t *b, uint32_t q, uint8_t *tasks, int32_t max)
{
   const int32_t next = (int32_t)rd(b, q + Q_NEXT + C1);
   const int32_t end = (int32_t)rd(b, q + Q_END + C1);
   const uint32_t array = rd(b, q + Q_TASKS);
   int64_t to;
   int32_t i;
   if (rd(b, q + Q_STATE) != MP_TASKQ_RUN || max <= 0 || end < next)
      return 0;
   to = (int64_t)next + max;
   if ((int64_t)end < to)
      to = end;
   wr(b, q + Q_NEXT + C1, (uint32_t)to);
   for (i = next; i < to; i++)
      retro_set_unaligned_32be(tasks + (uint32_t)(i - next) * 4, rd(b, array + (uint32_t)i * 4));
   return (uint32_t)(to - next);
}

uint32_t mpq_state(uint8_t *b, uint32_t q)
{
   return rd(b, q + Q_STATE);
}

uint32_t mpq_running(uint8_t *b, uint32_t q)
{
   return rd(b, q + Q_RUN);
}

uint32_t mpq_task_at(uint8_t *b, uint32_t q, uint32_t index)
{
   return rd(b, rd(b, q + Q_TASKS) + index * 4);
}

bool mpq_wait_met(uint32_t state, uint32_t wait_state)
{
   bool run = (wait_state & MP_TASKQ_RUN) != 0;
   bool stop = (wait_state & MP_TASKQ_STOP) != 0;
   bool done = (wait_state & MP_TASKQ_DONE) != 0;
   for (;;)
   {
      if (!run && !stop && !done)
         return true;
      if (run && (state & MP_TASKQ_RUN))
         run = done = false;
      else if (stop && (state & MP_TASKQ_STOP))
         stop = done = false;
      else if (done && (state & MP_TASKQ_DONE))
         run = stop = done = false;
      else
         return false;
   }
}
