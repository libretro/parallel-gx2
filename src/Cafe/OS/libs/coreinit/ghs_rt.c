/* What coreinit keeps for the GHS C runtime (ghs_rt.h) */

#include <string.h>
#include <retro_endianness.h>

#include "ghs_rt.h"

#define IOB_IN  0x1
#define IOB_OUT 0x2
#define IOB_CHANNEL(c) ((uint32_t)(c) << 18)
#define IOB_FLAGS 0xC

#define TLS_BLOCK 8

void ghs_iob_init(uint8_t *b, uint32_t iob_table)
{
   retro_set_unaligned_32be(b + iob_table + 0 * GHS_IOB_SIZE + IOB_FLAGS, IOB_IN | IOB_CHANNEL(0));
   retro_set_unaligned_32be(b + iob_table + 1 * GHS_IOB_SIZE + IOB_FLAGS, IOB_OUT | IOB_CHANNEL(1));
   retro_set_unaligned_32be(b + iob_table + 2 * GHS_IOB_SIZE + IOB_FLAGS, IOB_OUT | IOB_CHANNEL(2));
}

uint32_t ghs_flock_slot(uint32_t iob_table, uint32_t lock_table, uint32_t iob)
{
   return lock_table + (uint32_t)((int32_t)(iob - iob_table) / GHS_IOB_SIZE) * 4;
}

uint32_t ghs_tls_get_addr(uint8_t *b, uint8_t *count, uint8_t *table, uint32_t module,
      uint32_t offset, const ghs_tls_env_t *env)
{
   uint32_t have = retro_get_unaligned_16be(count);
   uint32_t blocks = retro_get_unaligned_32be(table);
   uint32_t addr;
   const uint8_t *data;
   uint32_t size;
   if (module == 0 || module > env->max_module)
      return 0;
   /* a table for every module loaded, the blocks made so far kept */
   if (module >= have)
   {
      const uint32_t n = env->max_module + 1;
      const uint32_t grown = env->alloc(env->user, n * TLS_BLOCK, 4);
      if (!grown)
         return 0;
      memset(b + grown, 0, n * TLS_BLOCK);
      if (have)
         memcpy(b + grown, b + blocks, have * TLS_BLOCK);
      blocks = grown;
      have = n;
      retro_set_unaligned_32be(table, blocks);
      retro_set_unaligned_16be(count, (uint16_t)have);
   }
   addr = retro_get_unaligned_32be(b + blocks + module * TLS_BLOCK);
   if (addr)
      return addr + offset;
   if (!env->section(env->user, module, &data, &size) || size == 0)
      return 0;
   addr = env->alloc(env->user, size, 32);
   if (!addr)
      return 0;
   memcpy(b + addr, data, size);
   retro_set_unaligned_32be(b + blocks + module * TLS_BLOCK, addr);
   return addr + offset;
}
