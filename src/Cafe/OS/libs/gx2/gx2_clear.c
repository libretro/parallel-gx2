/* GX2's clears, occlusion queries and stream out (gx2_clear.h). C89. */

#include <string.h>

#include <retro_endianness.h>

#include "gx2_clear.h"

/* a buffer's surface, then its view */
#define S_WIDTH      0x04
#define S_HEIGHT     0x08
#define S_FORMAT     0x14
#define S_IMAGE_PTR  0x24
#define S_TILE_MODE  0x30
#define S_PITCH      0x3C
#define V_FIRST      0x78
#define V_SLICES     0x7C

static uint32_t rd(const uint8_t *s, uint32_t at)
{
   return retro_get_unaligned_32be((void*)(s + at));
}

static uint32_t bits_of(float f)
{
   uint32_t v;
   memcpy(&v, &f, 4);
   return v;
}

uint32_t gx2c_255ths(float c)
{
   float f = c * 255.0f;
   if (!(f > 0.0f))
      return 0;
   if (f >= 4294967296.0f)
      return 0xFFFFFFFFu;
   return (uint32_t)f;
}

static void buffer_words(uint32_t *out, const uint8_t *b)
{
   uint32_t i;
   if (!b)
   {
      for (i = 0; i < 8; i++)
         out[i] = 0;
      return;
   }
   out[0] = rd(b, S_IMAGE_PTR);
   out[1] = rd(b, S_FORMAT);
   out[2] = rd(b, S_TILE_MODE);
   out[3] = rd(b, S_WIDTH);
   out[4] = rd(b, S_HEIGHT);
   out[5] = rd(b, S_PITCH);
   out[6] = rd(b, V_FIRST);
   out[7] = rd(b, V_SLICES);
}

void gx2c_clear_words(uint32_t out[GX2C_CLEAR_WORDS], const uint8_t *color,
      const float rgba[4], const uint8_t *depth, float depth_value,
      uint32_t stencil, uint32_t clear)
{
   out[0] = clear;
   buffer_words(out + 1, color);
   buffer_words(out + 9, depth);
   out[17] = gx2c_255ths(rgba[0]);
   out[18] = gx2c_255ths(rgba[1]);
   out[19] = gx2c_255ths(rgba[2]);
   out[20] = gx2c_255ths(rgba[3]);
   out[21] = bits_of(depth_value);
   out[22] = stencil & 0xFF;
}

uint32_t gx2c_stencil_reg(uint32_t stencil)
{
   return stencil & 0xFF;
}

uint32_t gx2c_depth_reg(float depth)
{
   return bits_of(depth);
}

/* the mark of a CPU query not yet ended: 0, then 'OCPU', in words 8 and 9 */
static const uint8_t cpu_mark[8] = { 0, 0, 0, 0, 'O', 'C', 'P', 'U' };

void gx2q_begin_cpu(uint8_t *q)
{
   memset(q, 0, 0x10);
   memcpy(q + 32, cpu_mark, 8);
}

uint32_t gx2q_gpu_write_value(uint32_t i)
{
   /* past the two render backends' begin and end: not written yet */
   return i >= 4 ? 0x80000000u : 0;
}

bool gx2q_result(const uint8_t *q, uint64_t *passed)
{
   uint64_t begin;
   uint64_t end;
   if (memcmp(q + 32, cpu_mark, 8) == 0)
      return false; /* a CPU query not ended */
   /* the results as the GPU writes them, as the host reads them */
   memcpy(&begin, q, 8);
   memcpy(&end, q + 8, 8);
   if ((begin | end) >> 63)
      return false;
   *passed = end - begin;
   return true;
}

uint32_t gx2q_predication_flags(uint32_t type, uint32_t dont_wait,
      uint32_t must_pass)
{
   uint32_t f = 0;
   if (must_pass)
      f |= 1u << 31;
   f |= (type == 2 ? 1u : 2u) << 13; /* the GPU's query, or the CPU's */
   f |= (uint32_t)(dont_wait != 0) << 19;
   return f;
}

void gx2so_buffer(const uint8_t *so, uint32_t *addr, uint32_t *size)
{
   uint32_t data = rd(so, 0x04);
   if (data == 0)
   {
      /* the GX2R buffer: its pointer and its elements' bytes */
      *addr = rd(so, 0x0C + 0x0C);
      *size = rd(so, 0x0C + 0x04) * rd(so, 0x0C + 0x08);
   }
   else
   {
      *addr = data;
      *size = rd(so, 0x00);
   }
}

uint32_t gx2so_update_control(uint32_t mode, uint32_t index)
{
   switch (mode)
   {
      case 0: return (2u << 1) | (index << 8);
      case 1: return (0u << 1) | (index << 8);
      case 2: return 1u | (3u << 1) | (index << 8);
      default: return 0xFFFFFFFFu;
   }
}
