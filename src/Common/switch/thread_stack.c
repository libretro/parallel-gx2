/* The stacks of the threads the core starts, on the Switch. C89.
 *
 * libnx gives a thread that asks for nothing 128 KB. Every thread of the
 * core asks for nothing - std::thread cannot, and libretro-common's do not -
 * and counts on the megabytes the other systems give: the GPU thread
 * decompiles shaders on its own, the service threads run TLS. The core's
 * calls are linked to these (-Wl,--wrap, Makefile): pthread_create, and
 * libstdc++'s std::thread::_M_start_thread, which has its own call in a
 * library the core does not hold. */

#include <pthread.h>
#include <stddef.h>

#define THREAD_STACK (2u * 1024u * 1024u)

typedef void *(*thread_entry_t)(void *arg);

int __real_pthread_create(pthread_t *thread, const pthread_attr_t *attr,
      thread_entry_t entry, void *arg);
int __wrap_pthread_create(pthread_t *thread, const pthread_attr_t *attr,
      thread_entry_t entry, void *arg);
/* std::thread::_M_start_thread(std::unique_ptr<_State>, void (*)()): this,
 * the pointer by reference, as one with a destructor is */
void __wrap__ZNSt6thread15_M_start_threadESt10unique_ptrINS_6_StateESt14default_deleteIS1_EEPFvvE(
      pthread_t *self, void **state, void (*depend)(void));
/* std::__throw_system_error(int) */
void _ZSt20__throw_system_errori(int err) __attribute__((noreturn));

int __wrap_pthread_create(pthread_t *thread, const pthread_attr_t *attr,
      thread_entry_t entry, void *arg)
{
   pthread_attr_t own;
   int err;
   if (attr)
      return __real_pthread_create(thread, attr, entry, arg);
   if ((err = pthread_attr_init(&own)) != 0)
      return err;
   pthread_attr_setstacksize(&own, THREAD_STACK);
   err = __real_pthread_create(thread, &own, entry, arg);
   pthread_attr_destroy(&own);
   return err;
}

/* std::thread::_State: ~_State(), the one that frees too, _M_run() */
typedef struct thread_state
{
   void (**vtable)(struct thread_state *state);
} thread_state_t;

static void *thread_run(void *arg)
{
   thread_state_t *state = (thread_state_t*)arg;
   state->vtable[2](state);
   state->vtable[1](state);
   return NULL;
}

void __wrap__ZNSt6thread15_M_start_threadESt10unique_ptrINS_6_StateESt14default_deleteIS1_EEPFvvE(
      pthread_t *self, void **state, void (*depend)(void))
{
   int err = __wrap_pthread_create(self, NULL, thread_run, *state);
   (void)depend;
   if (err)
      _ZSt20__throw_system_errori(err);
   /* the thread's own from here */
   *state = NULL;
}
