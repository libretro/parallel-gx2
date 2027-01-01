/* GX2's draw and GX2R buffer computations (gx2_drawbuf.h). C89. */

#include <string.h>

#include "gx2_drawbuf.h"

#define IDX_U16_LE 0
#define IDX_U32_LE 1
#define IDX_U16_BE 4
#define IDX_U32_BE 9

uint32_t gx2d_immediate_words(uint32_t type, uint32_t count)
{
   uint32_t words;
   if (type == IDX_U16_LE || type == IDX_U16_BE)
      words = count / 2 + (count & 1); /* not wrapping at the last */
   else if (type == IDX_U32_LE || type == IDX_U32_BE)
      words = count;
   else
      return GX2D_IMMEDIATE_REFUSED;
   return words <= GX2D_IMMEDIATE_MAX ? words : GX2D_IMMEDIATE_REFUSED;
}

void gx2d_immediate_pack(uint32_t *out, const uint8_t *indices,
      uint32_t first, uint32_t n, uint32_t type)
{
   uint32_t i;
   const uint8_t *p = indices + (size_t)first * 4;
   if (type == IDX_U32_LE || type == IDX_U32_BE)
   {
      memcpy(out, p, (size_t)n * 4);
      return;
   }
   for (i = 0; i < n; i++)
   {
      uint32_t w;
      memcpy(&w, p + (size_t)i * 4, 4);
      out[i] = (w >> 16) | (w << 16);
   }
}

void gx2d_attrib_words(uint32_t out[7], uint32_t phys, uint32_t size,
      uint32_t stride)
{
   out[0] = phys;
   out[1] = size - 1; /* none is a field the renderers take as none */
   out[2] = (stride & 0xFFFF) << 11;
   out[3] = 0;
   out[4] = 0;
   out[5] = 0;
   out[6] = 0xC0000000u;
}

uint32_t gx2r_allocation_size(uint32_t element_size, uint32_t element_count)
{
   uint64_t s = (uint64_t)element_size * element_count;
   if (s > 0xFFFFFFC0u)
      return 0xFFFFFFC0u; /* more than there is: the allocator fails it */
   return ((uint32_t)s + 0x3F) & ~0x3Fu;
}

uint32_t gx2r_alignment(uint32_t f)
{
   /* stream out, uniform block, shader program, GS ring buffer */
   if (f & ((1u << 8) | (1u << 6) | (1u << 7) | (1u << 10)))
      return 0x100;
   /* vertex, index buffer, display list */
   if (f & ((1u << 4) | (1u << 5) | (1u << 9)))
      return 0x40;
   return 0x100;
}

uint32_t gx2r_attrib_size(uint32_t size, uint32_t offset)
{
   return offset < size ? size - offset : 0;
}
