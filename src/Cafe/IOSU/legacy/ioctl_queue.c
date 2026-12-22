/* The deprecated IOSU devices' request queues, with no lock
 * (ioctl_queue.h) */

#include <retro_atomic.h>
#include <features/features_cpu.h>
#include <rthreads/retro_eventcount.h>

#include "util/helpers/lf_ring.h"
#include "ioctl_queue.h"

typedef struct ioctl_device
{
   lf_ring_t ring;
   retro_eventcount_t wake;
   /* pointers, each with its sequence */
   unsigned char cells[IOCTL_QUEUE_SLOTS * LF_RING_STRIDE(sizeof(void*))];
} ioctl_device_t;

static ioctl_device_t s_devices[IOCTL_QUEUE_DEVICES];
static retro_atomic_int_t s_shutdown;
static retro_atomic_int_t s_workers;
static retro_eventcount_t s_workers_gone;

bool ioctl_queue_init(void)
{
   unsigned i;
   for (i = 0; i < IOCTL_QUEUE_DEVICES; i++)
   {
      lf_ring_init(&s_devices[i].ring, s_devices[i].cells,
            IOCTL_QUEUE_SLOTS, (unsigned)sizeof(void*));
      if (!retro_eventcount_init(&s_devices[i].wake))
         return false;
   }
   retro_atomic_int_init(&s_shutdown, 0);
   retro_atomic_int_init(&s_workers, 0);
   return retro_eventcount_init(&s_workers_gone);
}

bool ioctl_queue_push(unsigned device, void *entry)
{
   if (device >= IOCTL_QUEUE_DEVICES
         || !lf_ring_push(&s_devices[device].ring, &entry))
      return false;
   retro_eventcount_notify(&s_devices[device].wake);
   return true;
}

void *ioctl_queue_wait(unsigned device)
{
   ioctl_device_t *d = &s_devices[device];
   void *entry       = NULL;
   for (;;)
   {
      int key;
      if (retro_atomic_load_acquire_int(&s_shutdown))
         return NULL;
      if (lf_ring_pop(&d->ring, &entry))
         return entry;
      key = retro_eventcount_prepare_wait(&d->wake);
      if (retro_atomic_load_acquire_int(&s_shutdown))
      {
         retro_eventcount_cancel_wait(&d->wake);
         return NULL;
      }
      if (lf_ring_pop(&d->ring, &entry))
      {
         retro_eventcount_cancel_wait(&d->wake);
         return entry;
      }
      retro_eventcount_commit_wait(&d->wake, key);
   }
}

void ioctl_queue_clear(void)
{
   unsigned i;
   for (i = 0; i < IOCTL_QUEUE_DEVICES; i++)
   {
      void *entry;
      while (lf_ring_pop(&s_devices[i].ring, &entry))
         ;
   }
}

void ioctl_queue_shutdown(void)
{
   unsigned i;
   retro_atomic_store_release_int(&s_shutdown, 1);
   for (i = 0; i < IOCTL_QUEUE_DEVICES; i++)
      retro_eventcount_notify(&s_devices[i].wake);
}

void ioctl_queue_clear_shutdown(void)
{
   retro_atomic_store_release_int(&s_shutdown, 0);
}

void ioctl_queue_worker_enter(void)
{
   retro_atomic_inc_int(&s_workers);
}

void ioctl_queue_worker_leave(void)
{
   if (retro_atomic_fetch_sub_int(&s_workers, 1) == 1)
      retro_eventcount_notify(&s_workers_gone);
}

unsigned ioctl_queue_workers(void)
{
   return (unsigned)retro_atomic_load_acquire_int(&s_workers);
}

bool ioctl_queue_wait_workers(int timeout_ms)
{
   const retro_time_t deadline = cpu_features_get_time_usec()
      + (retro_time_t)timeout_ms * 1000;
   for (;;)
   {
      int key;
      retro_time_t left;
      if (!retro_atomic_load_acquire_int(&s_workers))
         return true;
      left = deadline - cpu_features_get_time_usec();
      if (left <= 0)
         return false;
      key = retro_eventcount_prepare_wait(&s_workers_gone);
      if (!retro_atomic_load_acquire_int(&s_workers))
      {
         retro_eventcount_cancel_wait(&s_workers_gone);
         return true;
      }
      retro_eventcount_commit_wait_timeout(&s_workers_gone, key, left);
   }
}
