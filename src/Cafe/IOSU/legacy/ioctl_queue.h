#ifndef CAFE_IOSU_LEGACY_IOCTL_QUEUE_H
#define CAFE_IOSU_LEGACY_IOCTL_QUEUE_H

/* The requests the deprecated IOSU devices (act, acp, mcp, boss, nim, fpd)
 * take from the emulated threads, and how their workers are stopped. C89.
 *
 * A queue per device that any thread pushes to and the device's one worker
 * takes from, with no lock and nothing allocated: a bounded ring (lf_ring.h)
 * the worker sleeps on through an eventcount. A shutdown is a latch and a
 * wake, never an item pushed, so it cannot find a queue full and leaves
 * nothing behind for the next run. Workers count themselves in and out,
 * and the last one out wakes whoever waits for them to be gone. */

#include <boolean.h>
#include <retro_common_api.h>

RETRO_BEGIN_DECLS

#define IOCTL_QUEUE_DEVICES 10
#define IOCTL_QUEUE_SLOTS   1024

/* once, before anything else here; never freed, as the workers are
 * detached and may still be leaving as the process does */
bool ioctl_queue_init(void);

/* false when the device's queue is full (or there is no such device) */
bool ioctl_queue_push(unsigned device, void *entry);
/* the worker's side: the oldest request, asleep until there is one; NULL
 * once a shutdown was asked for */
void *ioctl_queue_wait(unsigned device);
/* empties every queue: only while no worker is in ioctl_queue_wait */
void ioctl_queue_clear(void);

/* every worker out of its wait, and kept out until it is cleared */
void ioctl_queue_shutdown(void);
void ioctl_queue_clear_shutdown(void);

void ioctl_queue_worker_enter(void);
void ioctl_queue_worker_leave(void);
unsigned ioctl_queue_workers(void);
/* until every worker has left, or timeout_ms; whether they have */
bool ioctl_queue_wait_workers(int timeout_ms);

RETRO_END_DECLS

#endif
