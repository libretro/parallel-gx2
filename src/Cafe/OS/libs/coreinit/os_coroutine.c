/* The guest's coroutines (os_coroutine.h). C89. */

#include <retro_endianness.h>

#include "os_coroutine.h"

#define CO_LR   0x00
#define CO_CR   0x04
#define CO_GQR1 0x08
#define CO_R1   0x0C
#define CO_R2   0x10
#define CO_R13  0x14
#define CO_GPR  0x18
#define CO_FPR  0x60
#define CO_PSR  0xF0

bool os_coroutine_valid(uint32_t co)
{
   return co && (uint64_t)co + OS_COROUTINE_SIZE <= ((uint64_t)1 << 32);
}

bool os_coroutine_init(uint8_t *base, uint32_t co, uint32_t lr, uint32_t sp)
{
   uint8_t *p;
   if (!os_coroutine_valid(co))
      return false;
   p = base + co;
   retro_set_unaligned_32be(p + CO_LR, lr);
   retro_set_unaligned_32be(p + CO_R1, sp);
   return true;
}

bool os_coroutine_save(uint8_t *base, uint32_t co, uint32_t lr, uint32_t cr,
      uint32_t gqr1, const uint32_t *gpr, const uint64_t *fpr)
{
   uint8_t *p;
   int i;
   if (!os_coroutine_valid(co))
      return false;
   p = base + co;
   retro_set_unaligned_32be(p + CO_LR, lr);
   retro_set_unaligned_32be(p + CO_CR, cr);
   retro_set_unaligned_32be(p + CO_GQR1, gqr1);
   retro_set_unaligned_32be(p + CO_R1, gpr[1]);
   retro_set_unaligned_32be(p + CO_R2, gpr[2]);
   retro_set_unaligned_32be(p + CO_R13, gpr[13]);
   for (i = 14; i < 32; i++)
      retro_set_unaligned_32be(p + CO_GPR + 4 * (i - 14), gpr[i]);
   for (i = 14; i < 32; i++)
   {
      retro_set_unaligned_64be(p + CO_FPR + 8 * (i - 14), fpr[2 * i]);
      retro_set_unaligned_64be(p + CO_PSR + 8 * (i - 14), fpr[2 * i + 1]);
   }
   return true;
}

bool os_coroutine_load(uint8_t *base, uint32_t co, uint32_t *lr,
      uint32_t *cr, uint32_t *gqr1, uint32_t *gpr, uint64_t *fpr)
{
   uint8_t *p;
   int i;
   if (!os_coroutine_valid(co))
      return false;
   p     = base + co;
   *lr   = retro_get_unaligned_32be(p + CO_LR);
   *cr   = retro_get_unaligned_32be(p + CO_CR);
   *gqr1 = retro_get_unaligned_32be(p + CO_GQR1);
   gpr[1]  = retro_get_unaligned_32be(p + CO_R1);
   gpr[2]  = retro_get_unaligned_32be(p + CO_R2);
   gpr[13] = retro_get_unaligned_32be(p + CO_R13);
   for (i = 14; i < 32; i++)
      gpr[i] = retro_get_unaligned_32be(p + CO_GPR + 4 * (i - 14));
   for (i = 14; i < 32; i++)
   {
      fpr[2 * i]     = retro_get_unaligned_64be(p + CO_FPR + 8 * (i - 14));
      fpr[2 * i + 1] = retro_get_unaligned_64be(p + CO_PSR + 8 * (i - 14));
   }
   return true;
}
