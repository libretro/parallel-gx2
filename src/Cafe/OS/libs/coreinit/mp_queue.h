#ifndef COREINIT_MP_QUEUE_H
#define COREINIT_MP_QUEUE_H

/* The guest's MP task queues, in the console's layout in guest memory (base
 * is where guest address 0 sits; addresses are guest addresses, 0 is none):
 * a task (0x2C bytes) and a queue (0x50, its spinlock at 0x40 the
 * caller's) with the array of its tasks. The states and counts; running a
 * task's function, its time and the waits are the caller's, which holds
 * its one lock for every queue around the calls marked so. C89. */

#include <stdint.h>
#include <boolean.h>
#include <retro_common_api.h>

RETRO_BEGIN_DECLS

#define MP_TASK_SIZE 0x2C
#define MP_TASKQ_SIZE 0x50
#define MP_TASKQ_SPINLOCK 0x40
#define MP_TASKQ_INFO_SIZE 0x14
#define MP_TASK_INFO_SIZE 0x18

#define MP_TASK_INIT  1
#define MP_TASK_READY 2
#define MP_TASK_RUN   4
#define MP_TASK_DONE  8

#define MP_TASKQ_INIT     1
#define MP_TASKQ_RUN      2
#define MP_TASKQ_STOPPING 4
#define MP_TASKQ_STOP     8
#define MP_TASKQ_DONE     16

/* a core count past any (a task not run) */
#define MP_NO_CORE 3

/* locked */
void mpq_task_init(uint8_t *base, uint32_t task, uint32_t func, uint32_t data, uint32_t size);
/* the task, about to run its function on a core; and its end */
void mpq_task_start(uint8_t *base, uint32_t task, uint32_t core);
void mpq_task_finish(uint8_t *base, uint32_t task, uint32_t result, int64_t runtime);
uint32_t mpq_task_state(uint8_t *base, uint32_t task);
uint32_t mpq_task_queue(uint8_t *base, uint32_t task);
/* the task info record (0x18): state, core and runtime, at 0x10 as the
 * console aligns it (the result is not given) */
void mpq_task_info(uint8_t *base, uint32_t task, uint8_t *info);

/* locked */
void mpq_init(uint8_t *base, uint32_t q, uint32_t tasks, uint32_t count);
bool mpq_enqueue(uint8_t *base, uint32_t q, uint32_t task);
bool mpq_start(uint8_t *base, uint32_t q);
bool mpq_stop(uint8_t *base, uint32_t q);
bool mpq_reset(uint8_t *base, uint32_t q);
/* to stop it: a running queue is stopped, its running tasks still to end */
void mpq_term(uint8_t *base, uint32_t q);
void mpq_info(uint8_t *base, uint32_t q, uint8_t *info);
/* a task of the queue, READY, counted running (false if it may not run) */
bool mpq_run_begin(uint8_t *base, uint32_t task);
/* n tasks of q ended */
void mpq_run_end(uint8_t *base, uint32_t q, uint32_t n);
/* up to granularity tasks from the next, counted running: the first index
 * and how many (false: none left) */
bool mpq_take(uint8_t *base, uint32_t q, int32_t granularity, uint32_t *first, uint32_t *n);
/* the next task (0 if none or not running) */
uint32_t mpq_deque(uint8_t *base, uint32_t q);
/* up to max tasks into tasks (big-endian guest addresses) */
uint32_t mpq_deque_tasks(uint8_t *base, uint32_t q, uint8_t *tasks, int32_t max);

/* not locked */
uint32_t mpq_state(uint8_t *base, uint32_t q);
uint32_t mpq_running(uint8_t *base, uint32_t q);
uint32_t mpq_task_at(uint8_t *base, uint32_t q, uint32_t index);
/* whether a wait for wait_state (RUN, STOP, DONE) ends at the state */
bool mpq_wait_met(uint32_t state, uint32_t wait_state);

RETRO_END_DECLS

#endif
