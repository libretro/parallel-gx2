#include <stdlib.h>

#include <retro_atomic.h>

#include "thread_end.h"

#ifdef _WIN32
#include <windows.h>
#else
#include <pthread.h>
#endif

typedef struct thread_end_entry
{
   void (*fn)(void *arg);
   void *arg;
   void **slot;
} thread_end_entry_t;

typedef struct thread_end_list
{
   unsigned count;
   thread_end_entry_t entries[THREAD_END_MAX];
} thread_end_list_t;

/* read by any thread registering; set once the key is made, cleared at the
 * core's end, when s_gone is set until the core starts again */
static retro_atomic_int_t s_key_made;
static retro_atomic_int_t s_gone;

/* a thread's list run as it ends */
static void thread_end_list_run(void *p)
{
   thread_end_list_t *list = (thread_end_list_t*)p;
   while (list->count)
   {
      thread_end_entry_t *e = &list->entries[--list->count];
      e->fn(e->arg);
   }
   free(list);
}

#ifdef _WIN32
/* Windows: a TLS index, the lists run by a TLS callback of the module's own
 * as each thread detaches - not a winpthreads key, whose deletion waits on
 * a lock its thread exits take (the core's end hung in it), and before
 * winpthreads' and emutls' callbacks, while the thread's storage is still
 * there. The index plus one, 0 for none. */
static retro_atomic_int_t s_tls;

static void *key_get(void)
{
   return TlsGetValue((DWORD)(retro_atomic_load_acquire_int(&s_tls) - 1));
}

static bool key_set(void *v)
{
   return TlsSetValue((DWORD)(retro_atomic_load_acquire_int(&s_tls) - 1), v) != 0;
}

/* made, or made first by another thread (whose index stays) */
static bool key_make(void)
{
   DWORD i = TlsAlloc();
   if (i == TLS_OUT_OF_INDEXES)
      return false;
   if (!retro_atomic_cas_int(&s_tls, 0, (int)i + 1))
      TlsFree(i);
   retro_atomic_store_release_int(&s_key_made, 1);
   return true;
}

static void key_free(void)
{
   const int i = retro_atomic_exchange_int(&s_tls, 0);
   if (i)
      TlsFree((DWORD)(i - 1));
}

static void NTAPI thread_end_tls_callback(PVOID module, DWORD reason, PVOID reserved)
{
   void *list;
   (void)module;
   (void)reserved;
   if (reason != DLL_THREAD_DETACH || !retro_atomic_load_acquire_int(&s_key_made))
      return;
   list = key_get();
   if (!list)
      return;
   key_set(NULL);
   thread_end_list_run(list);
}

/* after the CRT's own (.CRT$XLC), before winpthreads' (.CRT$XLF) */
#ifdef _MSC_VER
#pragma section(".CRT$XLD", long, read)
#ifdef _WIN64
#pragma comment(linker, "/INCLUDE:_tls_used")
#pragma comment(linker, "/INCLUDE:thread_end_tls_hook")
#else
#pragma comment(linker, "/INCLUDE:__tls_used")
#pragma comment(linker, "/INCLUDE:_thread_end_tls_hook")
#endif
__declspec(allocate(".CRT$XLD")) extern const PIMAGE_TLS_CALLBACK thread_end_tls_hook;
__declspec(allocate(".CRT$XLD")) const PIMAGE_TLS_CALLBACK thread_end_tls_hook = thread_end_tls_callback;
#else
const PIMAGE_TLS_CALLBACK thread_end_tls_hook __attribute__((section(".CRT$XLD"), used)) = thread_end_tls_callback;
#endif
#else
static pthread_key_t s_key;
static pthread_once_t s_once = PTHREAD_ONCE_INIT;

static void *key_get(void)
{
   return pthread_getspecific(s_key);
}

static bool key_set(void *v)
{
   return pthread_setspecific(s_key, v) == 0;
}

static void thread_end_make_key(void)
{
   if (pthread_key_create(&s_key, thread_end_list_run) == 0)
      retro_atomic_store_release_int(&s_key_made, 1);
}

/* the key again, after the core's end: no thread of the core runs yet */
static bool key_make(void)
{
   if (pthread_key_create(&s_key, thread_end_list_run) != 0)
      return false;
   retro_atomic_store_release_int(&s_key_made, 1);
   return true;
}

static void key_free(void)
{
   pthread_key_delete(s_key);
}
#endif

/* the key, made at the first registration if the core's start has not */
static bool thread_end_have_key(void)
{
   if (retro_atomic_load_acquire_int(&s_key_made))
      return true;
   if (retro_atomic_load_acquire_int(&s_gone))
      return false;
#ifdef _WIN32
   key_make();
#else
   pthread_once(&s_once, thread_end_make_key);
#endif
   return retro_atomic_load_acquire_int(&s_key_made) != 0;
}

bool thread_end_init(void)
{
   if (retro_atomic_load_acquire_int(&s_key_made))
      return true;
   if (retro_atomic_load_acquire_int(&s_gone))
   {
      /* started again after its end: no thread of the core runs yet */
      if (!key_make())
         return false;
      retro_atomic_store_release_int(&s_gone, 0);
      return true;
   }
   return thread_end_have_key();
}

void thread_end_deinit(void)
{
   if (!retro_atomic_load_acquire_int(&s_key_made))
      return;
   thread_end_run();
   retro_atomic_store_release_int(&s_gone, 1);
   retro_atomic_store_release_int(&s_key_made, 0);
   key_free();
}

bool thread_end_register(void (*fn)(void *arg), void *arg, void **slot)
{
   thread_end_list_t *list;
   thread_end_entry_t *e;
   if (!thread_end_have_key())
      return false;
   list = (thread_end_list_t*)key_get();
   if (!list)
   {
      list = (thread_end_list_t*)calloc(1, sizeof(*list));
      if (!list)
         return false;
      if (!key_set(list))
      {
         free(list);
         return false;
      }
   }
   if (list->count == THREAD_END_MAX)
      return false;
   e = &list->entries[list->count++];
   e->fn = fn;
   e->arg = arg;
   e->slot = slot;
   return true;
}

void thread_end_run(void)
{
   thread_end_list_t *list;
   if (!retro_atomic_load_acquire_int(&s_key_made))
      return;
   list = (thread_end_list_t*)key_get();
   if (!list)
      return;
   key_set(NULL);
   while (list->count)
   {
      thread_end_entry_t *e = &list->entries[--list->count];
      if (e->slot)
         *e->slot = NULL;
      e->fn(e->arg);
   }
   free(list);
}

unsigned thread_end_count(void)
{
   thread_end_list_t *list;
   if (!retro_atomic_load_acquire_int(&s_key_made))
      return 0;
   list = (thread_end_list_t*)key_get();
   return list ? list->count : 0;
}
