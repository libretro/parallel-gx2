#ifndef COREINIT_GUEST_SPINLOCK_H
#define COREINIT_GUEST_SPINLOCK_H

/* The guest's OSSpinLock, its record (0x10 bytes, big-endian) at a host
 * address: the owner (a guest thread's address, 0 when free) taken and
 * given back with a compare-and-swap, a count of the owner's takes past
 * the first, kept by the owner alone. The waits, the boost and the
 * interrupt mask at 0x0C are the caller's. C89. */

#include <stdint.h>
#include <boolean.h>
#include <retro_common_api.h>

RETRO_BEGIN_DECLS

#define GSPIN_SIZE 0x10

enum
{
   GSPIN_TAKEN = 0, /* taken now */
   GSPIN_AGAIN,     /* the owner's already: counted */
   GSPIN_BUSY       /* another's */
};

enum
{
   GSPIN_INNER = 0, /* a take past the first given back */
   GSPIN_LAST,      /* the owner's last: give it with gspin_give */
   GSPIN_NOT_OWNER  /* not the caller's: nothing done */
};

/* addr: the lock's guest address, kept as its user data */
void gspin_init(uint8_t *lock, uint32_t addr);
int gspin_try(uint8_t *lock, uint32_t me);
uint32_t gspin_owner(uint8_t *lock);
int gspin_release(uint8_t *lock, uint32_t me);
/* the owner's last release, after gspin_release said so */
void gspin_give(uint8_t *lock, uint32_t me);

RETRO_END_DECLS

#endif
