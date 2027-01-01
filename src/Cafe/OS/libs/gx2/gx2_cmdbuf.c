/* GX2's command buffers (gx2_cmdbuf.h). C89. */

#include <retro_endianness.h>

#include "Cafe/HW/Latte/Core/LattePM4.h"
#include "gx2_shdr.h"
#include "gx2_cmdbuf.h"

/* LattePM4.h's type 3 header, in C types */
#define PM4_T3(it, words) (0xC0000000u | ((uint32_t)(it) << 8) \
      | ((uint32_t)((words) - 1) << 16))

uint32_t gx2cb_need(uint32_t words)
{
   /* padded on submission to 32 bytes: the size too, so the padding stays
    * within it; held to the most so the rounding does not wrap */
   if (words > GX2CB_MAX_WORDS)
      words = GX2CB_MAX_WORDS;
   words = (words + 7) & ~7u;
   return words < GX2CB_MIN_WORDS ? GX2CB_MIN_WORDS : words;
}

uint32_t gx2cb_pool_words(uint32_t bytes)
{
   uint32_t words = (bytes ? bytes : GX2CB_POOL_BYTES) / 4;
   /* a pool that cannot hold two of the least buffers would wait for room
    * for ever */
   return words > GX2CB_MIN_WORDS * 2 ? words : 0;
}

/* the words free up to an index, one kept back so write never reaches
 * read */
static uint32_t room(uint32_t words)
{
   return words ? words - 1 : 0;
}

uint32_t gx2cb_take(uint32_t read, uint32_t write, uint32_t pool,
      uint32_t need, uint32_t *start)
{
   uint32_t size = need < GX2CB_MAX_WORDS ? need : GX2CB_MAX_WORDS;
   if (write < read)
   {
      /* the write index has wrapped around */
      if (room(read - write) >= need)
      {
         *start = write;
         return size;
      }
      return 0;
   }
   if (room(pool - write) >= need)
   {
      *start = write;
      return size;
   }
   /* not enough at the end: from the start up to the read index */
   if (room(read) >= need)
   {
      *start = 0;
      return size;
   }
   return 0;
}

uint32_t gx2cb_pad(uint32_t written)
{
   return (8 - (written & 7)) & 7;
}

uint32_t gx2cb_read_ahead(uint32_t written, uint32_t size, uint32_t first)
{
   uint32_t step = written > first ? written : first;
   uint32_t left = size - written;
   return step < left ? step : left;
}

uint32_t gx2cb_submit_words(uint32_t *out, uint32_t phys, uint32_t words,
      uint32_t complete_phys, uint32_t end_addr)
{
   out[0] = PM4_T3(IT_INDIRECT_BUFFER_PRIV, 3);
   out[1] = phys;
   out[2] = 0; /* address high bits */
   out[3] = words;
   if (!complete_phys)
      return 4;
   out[4] = PM4_T3(IT_MEM_WRITE, 4);
   out[5] = complete_phys | 2;
   out[6] = 0x40000;
   out[7] = end_addr;
   out[8] = 0;
   return 9;
}

uint32_t gx2cb_call_words(uint32_t *out, uint32_t phys, uint32_t bytes)
{
   out[0] = PM4_T3(IT_INDIRECT_BUFFER_PRIV, 3);
   out[1] = phys;
   out[2] = 0;
   out[3] = bytes / 4;
   return GX2CB_CALL_WORDS;
}

int gx2cb_patch_program(uint32_t type, const uint8_t *shader, uint32_t *addr)
{
   uint32_t size;
   if (!shader)
      return 0;
   switch (type)
   {
      case 1:
         *addr = retro_get_unaligned_32be((void*)(shader + 0x0C));
         return 1;
      case 2:
         *addr = gx2sh_vs_program(shader, &size);
         return 1;
      case 3:
         *addr = gx2sh_gs_copy_program(shader, &size);
         return 1;
      case 4:
         *addr = gx2sh_gs_program(shader, &size);
         return 1;
      case 5:
         *addr = gx2sh_ps_program(shader, &size);
         return 1;
      default:
         break;
   }
   return 0;
}
