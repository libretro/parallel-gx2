/* The account library's slot numbers and bounded strings (act_util.h). C89. */

#include "act_util.h"

uint32_t act_slot_index(uint32_t slot)
{
   if (slot == ACT_SLOT_THIS || slot == 0xFF)
      return 0;
   if (slot == 0 || slot > ACT_MAX_ACCOUNTS)
      return ACT_MAX_ACCOUNTS;
   return slot - 1;
}

size_t act_copy_str(char *dst, size_t size, const char *src, size_t src_max)
{
   size_t n = 0;
   if (size == 0)
      return 0;
   if (src)
   {
      size_t limit = size - 1 < src_max ? size - 1 : src_max;
      while (n < limit && src[n] != '\0')
      {
         dst[n] = src[n];
         n++;
      }
   }
   dst[n] = '\0';
   return n;
}

uint32_t act_mii_name(uint8_t *dst, const uint8_t *src, uint32_t max)
{
   uint32_t n = 0;
   while (n < max && (src[n * 2] | src[n * 2 + 1]) != 0)
   {
      dst[n * 2]     = src[n * 2 + 1];
      dst[n * 2 + 1] = src[n * 2];
      n++;
   }
   dst[n * 2]     = 0;
   dst[n * 2 + 1] = 0;
   return n;
}
