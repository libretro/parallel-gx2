#ifndef UTIL_FIBER_HOST_FIBER_H
#define UTIL_FIBER_HOST_FIBER_H

/* The fibers the emulated cores run guest threads on, one backend per
 * host: Windows' own fibers, libretro-common's libco on Android (bionic has
 * no ucontext; HOST_FIBER_LIBCO picks it elsewhere, for the tests) and
 * ucontext everywhere else. C89.
 *
 * Each host thread knows the fiber it is running; a fiber carries a
 * pointer of its owner's (its private data). */

#include <retro_common_api.h>

RETRO_BEGIN_DECLS

typedef struct host_fiber host_fiber_t;

#define HOST_FIBER_STACK (2 * 1024 * 1024)

/* a fiber that starts at entry(arg) when first switched to; NULL for no
 * memory */
host_fiber_t *host_fiber_create(void (*entry)(void *arg), void *arg, void *priv);
/* the calling thread as a fiber, to switch away from and back to: once per
 * thread */
host_fiber_t *host_fiber_prepare_thread(void *priv);
void host_fiber_destroy(host_fiber_t *f);

/* to target, from the calling thread's current fiber */
void host_fiber_switch(host_fiber_t *target);
/* started over at entry(arg) next time it is switched to: one made with an
 * entry, not running, not to be returned to where it stopped */
int host_fiber_restart(host_fiber_t *f, void (*entry)(void *arg), void *arg);
/* named in a report of a switch to a fiber already running (libco) */
void host_fiber_set_name(host_fiber_t *f, const char *name);

/* the current fiber's private data; NULL on a thread none was prepared on */
void *host_fiber_private(void);

RETRO_END_DECLS

#endif
