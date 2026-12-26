/* The guest's OSSpinLock (guest_spinlock.h) */

#include <retro_endianness.h>

#include "guest_spinlock.h"
#include "guest_atomic.h"

#define L_OWNER 0x0
#define L_USER  0x4
#define L_COUNT 0x8
#define L_MASK  0xC

void gspin_init(uint8_t *lock, uint32_t addr)
{
   retro_set_unaligned_32be(lock + L_USER, addr);
   gatomic_swap32(lock + L_OWNER, 0);
   retro_set_unaligned_32be(lock + L_COUNT, 0);
   retro_set_unaligned_32be(lock + L_MASK, 1);
}

uint32_t gspin_owner(uint8_t *lock)
{
   return gatomic_load32(lock + L_OWNER);
}

int gspin_try(uint8_t *lock, uint32_t me)
{
   uint32_t owner = 0;
   if (gatomic_cas32(lock + L_OWNER, 0, me, &owner))
      return GSPIN_TAKEN;
   if (owner != me)
      return GSPIN_BUSY;
   retro_set_unaligned_32be(lock + L_COUNT, retro_get_unaligned_32be(lock + L_COUNT) + 1);
   return GSPIN_AGAIN;
}

int gspin_release(uint8_t *lock, uint32_t me)
{
   const uint32_t count = retro_get_unaligned_32be(lock + L_COUNT);
   if (gspin_owner(lock) != me)
      return GSPIN_NOT_OWNER;
   if (count != 0)
   {
      retro_set_unaligned_32be(lock + L_COUNT, count - 1);
      return GSPIN_INNER;
   }
   return GSPIN_LAST;
}

void gspin_give(uint8_t *lock, uint32_t me)
{
   gatomic_cas32(lock + L_OWNER, me, 0, NULL);
}
