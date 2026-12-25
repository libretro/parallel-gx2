/* The fibers guest threads run on (host_fiber.h) */

#if defined(__APPLE__)
/* ucontext is only declared there with this */
#ifndef _XOPEN_SOURCE
#define _XOPEN_SOURCE 600
#endif
#elif !defined(_WIN32) && !defined(_POSIX_C_SOURCE) && !defined(_XOPEN_SOURCE)
#define _XOPEN_SOURCE 600
#endif

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#if (defined(__ANDROID__) || defined(__SWITCH__)) && !defined(HOST_FIBER_LIBCO)
#define HOST_FIBER_LIBCO
#endif

#if defined(_WIN32) && !defined(HOST_FIBER_LIBCO)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#define HOST_FIBER_WIN
#elif defined(HOST_FIBER_LIBCO)
#include <libco.h>
#else
#include <ucontext.h>
#define HOST_FIBER_UCONTEXT
#endif

#include <retro_atomic.h>

#include "Cemu/Logging/log_sink.h"
#include "host_fiber.h"

#if defined(_MSC_VER)
#define HOST_FIBER_TLS __declspec(thread)
#else
#define HOST_FIBER_TLS __thread
#endif

struct host_fiber
{
   void *priv;
   void (*entry)(void *arg);
   void *arg;
#if defined(HOST_FIBER_WIN)
   LPVOID handle;
   int converted;      /* a thread turned into a fiber, not one of ours */
#elif defined(HOST_FIBER_LIBCO)
   cothread_t thread;
   int owns;           /* made by co_create, so co_delete'd */
   int running;
   char name[48];
#else
   ucontext_t ctx;
   void *stack;
#endif
};

static HOST_FIBER_TLS host_fiber_t *t_current;

void *host_fiber_private(void)
{
   return t_current ? t_current->priv : NULL;
}

static host_fiber_t *fiber_alloc(void (*entry)(void *arg), void *arg, void *priv)
{
   host_fiber_t *f = (host_fiber_t*)calloc(1, sizeof(*f));
   if (!f)
      return NULL;
   f->priv  = priv;
   f->entry = entry;
   f->arg   = arg;
   return f;
}

#if defined(HOST_FIBER_WIN)

static void WINAPI fiber_start(LPVOID param)
{
   host_fiber_t *f = (host_fiber_t*)param;
   f->entry(f->arg);
}

host_fiber_t *host_fiber_create(void (*entry)(void *arg), void *arg, void *priv)
{
   host_fiber_t *f = fiber_alloc(entry, arg, priv);
   if (f && !(f->handle = CreateFiber(HOST_FIBER_STACK, fiber_start, f)))
   {
      free(f);
      f = NULL;
   }
   return f;
}

host_fiber_t *host_fiber_prepare_thread(void *priv)
{
   host_fiber_t *f = fiber_alloc(NULL, NULL, priv);
   if (!f)
      return NULL;
   f->handle    = ConvertThreadToFiber(NULL);
   f->converted = 1;
   t_current    = f;
   return f;
}

void host_fiber_destroy(host_fiber_t *f)
{
   if (!f)
      return;
   /* a thread's own fiber is not deleted: that would end the thread */
   if (!f->converted && f->handle)
      DeleteFiber(f->handle);
   free(f);
}

void host_fiber_switch(host_fiber_t *target)
{
   t_current = target;
   SwitchToFiber(target->handle);
}

int host_fiber_restart(host_fiber_t *f, void (*entry)(void *arg), void *arg)
{
   /* a Windows fiber cannot be entered afresh: a new one, its stack
    * reserved by the system */
   DeleteFiber(f->handle);
   f->entry  = entry;
   f->arg    = arg;
   f->handle = CreateFiber(HOST_FIBER_STACK, fiber_start, f);
   return f->handle != NULL;
}

void host_fiber_set_name(host_fiber_t *f, const char *name)
{
   (void)f;
   (void)name;
}

#elif defined(HOST_FIBER_LIBCO)

/* bionic ships no ucontext functions, so the stack switching goes through
 * libco, which keeps the registers in the cothread it switches away from */

static void fiber_fatal(const char *what, const host_fiber_t *a, const host_fiber_t *b)
{
   char line[200];
   size_t n = 0;
   const char *parts[5];
   int i;
   parts[0] = "[Fiber] ";
   parts[1] = what;
   parts[2] = a && a->name[0] ? a->name : "unnamed";
   parts[3] = " leaving ";
   parts[4] = b && b->name[0] ? b->name : "unnamed";
   for (i = 0; i < 5; i++)
   {
      size_t m = strlen(parts[i]);
      if (m > sizeof(line) - 1 - n)
         m = sizeof(line) - 1 - n;
      memcpy(line + n, parts[i], m);
      n += m;
   }
   line[n] = '\0';
   log_sink_line(line, n, true, true);
   /* there is no way on: the caller is about to run on nothing */
   abort();
}

/* runs on the fiber's own stack the first time it is entered */
static void fiber_trampoline(void)
{
   host_fiber_t *self = t_current;
   self->entry(self->arg);
   /* entry points do not return: there is no context to go back to */
   fiber_fatal("an entry point returned: ", self, NULL);
}

host_fiber_t *host_fiber_create(void (*entry)(void *arg), void *arg, void *priv)
{
   host_fiber_t *f = fiber_alloc(entry, arg, priv);
   if (!f)
      return NULL;
   if (!(f->thread = co_create(HOST_FIBER_STACK, fiber_trampoline)))
   {
      free(f);
      return NULL;
   }
   f->owns = 1;
   return f;
}

host_fiber_t *host_fiber_prepare_thread(void *priv)
{
   host_fiber_t *f = fiber_alloc(NULL, NULL, priv);
   if (!f)
      return NULL;
   /* the thread's own stack */
   f->thread  = co_active();
   f->running = 1;
   t_current  = f;
   return f;
}

void host_fiber_destroy(host_fiber_t *f)
{
   if (!f)
      return;
   if (f->owns)
      co_delete(f->thread);
   free(f);
}

void host_fiber_switch(host_fiber_t *target)
{
   host_fiber_t *leaving = t_current;
   /* The scheduler does switch a thread to itself, when a timeslice ends
    * and it is still the best on its core: swapcontext absorbs that, and
    * so does returning here. */
   if (target == leaving)
      return;
   if (target->running)
      fiber_fatal("refusing to switch to one running on another host thread: ",
            target, leaving);
   t_current        = target;
   leaving->running = 0;
   target->running  = 1;
   retro_atomic_thread_fence_seq_cst();
   co_switch(target->thread);
   retro_atomic_thread_fence_seq_cst();
}

int host_fiber_restart(host_fiber_t *f, void (*entry)(void *arg), void *arg)
{
   /* libco cannot enter a cothread afresh: a new one */
   if (f->owns)
      co_delete(f->thread);
   f->entry   = entry;
   f->arg     = arg;
   f->running = 0;
   f->thread  = co_create(HOST_FIBER_STACK, fiber_trampoline);
   f->owns    = f->thread != NULL;
   return f->owns;
}

void host_fiber_set_name(host_fiber_t *f, const char *name)
{
   size_t n = name ? strlen(name) : 0;
   if (n >= sizeof(f->name))
      n = sizeof(f->name) - 1;
   memcpy(f->name, name ? name : "", n);
   f->name[n] = '\0';
}

#else /* ucontext */

static void fiber_enter(host_fiber_t *f)
{
   getcontext(&f->ctx);
   f->ctx.uc_stack.ss_sp   = f->stack;
   f->ctx.uc_stack.ss_size = HOST_FIBER_STACK;
   f->ctx.uc_link          = &f->ctx;
#if defined(__APPLE__) && defined(__arm64__)
   /* https://www.man7.org/linux/man-pages/man3/makecontext.3.html#NOTES */
   makecontext(&f->ctx, (void (*)(void))f->entry, 2,
         (unsigned long long)(uintptr_t)f->arg >> 32, f->arg);
#else
   makecontext(&f->ctx, (void (*)(void))f->entry, 1, f->arg);
#endif
}

host_fiber_t *host_fiber_create(void (*entry)(void *arg), void *arg, void *priv)
{
   host_fiber_t *f = fiber_alloc(entry, arg, priv);
   if (!f)
      return NULL;
   if (!(f->stack = malloc(HOST_FIBER_STACK)))
   {
      free(f);
      return NULL;
   }
   fiber_enter(f);
   return f;
}

host_fiber_t *host_fiber_prepare_thread(void *priv)
{
   host_fiber_t *f = fiber_alloc(NULL, NULL, priv);
   if (!f)
      return NULL;
   getcontext(&f->ctx);
   t_current = f;
   return f;
}

void host_fiber_destroy(host_fiber_t *f)
{
   if (!f)
      return;
   free(f->stack);
   free(f);
}

void host_fiber_switch(host_fiber_t *target)
{
   host_fiber_t *leaving = t_current;
   t_current = target;
   retro_atomic_thread_fence_seq_cst();
   swapcontext(&leaving->ctx, &target->ctx);
   retro_atomic_thread_fence_seq_cst();
}

int host_fiber_restart(host_fiber_t *f, void (*entry)(void *arg), void *arg)
{
   /* the same stack and context, entered afresh */
   f->entry = entry;
   f->arg   = arg;
   fiber_enter(f);
   return 1;
}

void host_fiber_set_name(host_fiber_t *f, const char *name)
{
   (void)f;
   (void)name;
}

#endif
