/* coreinit's register interfaces (hw_regs.h). C89. */

#include "hw_regs.h"

static uint32_t at(uint32_t base, uint32_t offset)
{
   if (!base || (uint64_t)base + offset > 0xFFFFFFFFu)
      return 0;
   return base + offset;
}

uint32_t hw_regs_user(uint32_t iface, uint32_t offset)
{
   /* 0: VI */
   return at(iface == 0 ? 0x0C1E0000u : 0, offset);
}

uint32_t hw_regs_sys(uint32_t iface, uint32_t reg)
{
   uint32_t base = 0;
   if (reg >= HW_REGS_SYS_COUNT)
      return 0;
   if (iface == 3)
      base = 0x0D00021Cu; /* ACR VI */
   else if (iface == 6)
      base = 0x0D006400u; /* SI */
   return at(base, reg * 4);
}
