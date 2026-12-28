/* A vertex attribute format's size and alignment, and the hash of a fetch
 * shader's program (fetch_fmt.h). C89. */

#include <string.h>

#include "fetch_fmt.h"

/* size in the low byte, alignment above; 0 for a format not taken */
static const uint16_t fmt_info[0x40] = {
   0,
   0x0101, /* 8 */
   0, 0, 0,
   0x0202, /* 16 */
   0x0202, /* 16 float */
   0x0102, /* 8_8 */
   0, 0, 0, 0, 0,
   0x0404, /* 32 */
   0x0404, /* 32 float */
   0x0204, /* 16_16 */
   0x0204, /* 16_16 float */
   0, 0, 0, 0, 0, 0, 0, 0,
   0x0404, /* 2_10_10_10 */
   0x0104, /* 8_8_8_8 */
   0, 0,
   0x0408, /* 32_32 */
   0x0408, /* 32_32 float */
   0x0208, /* 16_16_16_16 */
   0x0208, /* 16_16_16_16 float */
   0,
   0x0410, /* 32_32_32_32 */
   0x0410, /* 32_32_32_32 float */
   0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
   0x040C, /* 32_32_32 */
   0x040C  /* 32_32_32 float */
};

uint32_t fs_attrib_size(uint32_t format)
{
   return format < 0x40 ? (uint32_t)(fmt_info[format] & 0xFF) : 0;
}

uint32_t fs_attrib_alignment(uint32_t format)
{
   uint32_t a = format < 0x40 ? (uint32_t)(fmt_info[format] >> 8) : 0;
   return a ? a : 4;
}

uint64_t fs_program_hash(const void *program, uint32_t size)
{
   const uint8_t *p = (const uint8_t*)program;
   uint64_t h1      = 0;
   uint64_t h2      = 0;
   uint32_t n       = size / 4;
   uint32_t i;
   for (i = 0; i < n; i++)
   {
      uint32_t w;
      memcpy(&w, p + i * 4, 4);
      h1 += (uint64_t)w;
      h2 ^= (uint64_t)w;
      h1  = (h1 << 3) | (h1 >> 61);
      h2  = (h2 >> 7) | (h2 << 57);
   }
   return h1 + h2;
}
