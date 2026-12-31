/* A GX2 fetch shader built (gx2_fetch.h). C89. */

#include <string.h>

#include <retro_endianness.h>

#include "gx2_fetch.h"

#define FS_RESOURCES 0x04
#define FS_SIZE      0x08
#define FS_PTR       0x0C
#define FS_ATTRIBS   0x10
#define FS_DIVISORS  0x14
#define FS_DIVISOR   0x18

#define A_LOCATION   0x00
#define A_BUFFER     0x04
#define A_OFFSET     0x08
#define A_FORMAT     0x0C
#define A_INDEX_TYPE 0x10
#define A_DIVISOR    0x14
#define A_DEST_SEL   0x18
#define A_ENDIAN     0x1C

#define CF_VTX_TC 0x03
#define CF_RETURN 0x14

static uint32_t rd(const uint8_t *s, uint32_t at)
{
   return retro_get_unaligned_32be((void*)(s + at));
}

static void wr(uint8_t *s, uint32_t at, uint32_t v)
{
   retro_set_unaligned_32be(s + at, v);
}

/* a word as the host reads it */
static void put(uint8_t *p, uint32_t v)
{
   memcpy(p, &v, 4);
}

static uint32_t field(uint32_t reg, uint32_t at, uint32_t bits, uint32_t v)
{
   reg &= ~((((uint32_t)1 << bits) - 1) << at);
   return reg | (v << at);
}

/* control flow, a clause per 16 and the return, padded to 16 bytes */
static uint32_t cf_size(uint32_t attribs)
{
   uint32_t n = (attribs + 15) / 16 + 1;
   return (n * 8 + 0xF) & ~0xFu;
}

uint32_t gx2fs_size(uint32_t attribs)
{
   return cf_size(attribs) + attribs * 16;
}

/* the endian swap a format takes by default */
static uint32_t default_swap(uint32_t format)
{
   switch (format)
   {
      case 2: case 3: case 7: case 8: case 14: case 15:
         return 1; /* 16-bit */
      case 5: case 6: case 9: case 11: case 12: case 13:
      case 16: case 17: case 18: case 19:
         return 2; /* 32-bit */
      default:
         return 0;
   }
}

/* the fetch format of each attribute format; past them none */
static const uint8_t fetch_format[20] = {
   1, 2, 5, 6, 7, 0xD, 0xE, 0xF, 0x10, 0x16,
   0x1A, 0x19, 0x1D, 0x1E, 0x1F, 0x20, 0x2F, 0x30, 0x22, 0x23
};

/* where an attribute's index comes from: 0 the vertex's, 1 and 2 the alu
 * divisors, 3 the instance's; a new divisor goes to the table */
static uint32_t index_source(uint8_t *fs, uint32_t type, uint32_t divisor)
{
   uint32_t n;
   uint32_t i;
   if (type != 1)
      return 0;
   if (divisor == 1)
      return 3;
   n = rd(fs, FS_DIVISORS);
   for (i = 0; i < n; i++)
      if (rd(fs, FS_DIVISOR + i * 4) == divisor)
         return i != 0 ? 2 : 1;
   if (n >= 2)
      return 0; /* no room for a third */
   wr(fs, FS_DIVISOR + n * 4, divisor);
   wr(fs, FS_DIVISORS, n + 1);
   return n != 0 ? 2 : 1;
}

void gx2fs_init(uint8_t *fs, uint8_t *program, uint32_t program_addr,
      uint32_t attribs, const uint8_t *desc)
{
   uint32_t cf = cf_size(attribs);
   uint32_t at = 0;
   uint8_t *out;
   uint32_t i;

   memset(fs, 0, GX2FS_SIZE);
   wr(fs, FS_ATTRIBS, attribs);
   wr(fs, FS_PTR, program_addr);

   /* the control flow */
   out = program;
   while (at < attribs)
   {
      uint32_t count = attribs - at < 16 ? attribs - at : 16;
      uint32_t w1    = field(0, 23, 4, CF_VTX_TC);
      count--;
      w1 &= ~((7u << 10) | (1u << 19));
      w1 |= (count & 7) << 10;
      w1 |= (count << 16) & (1u << 19);
      put(out, (cf + at * 16) >> 3);
      put(out + 4, w1);
      at  += 16;
      out += 8;
   }
   put(out, 0);
   put(out + 4, field(0, 23, 4, CF_RETURN) | (1u << 31)); /* and a barrier */

   /* a fetch per attribute */
   out = program + cf;
   for (i = 0; i < attribs; i++)
   {
      const uint8_t *a = desc + i * GX2FS_ATTRIB_SIZE;
      uint32_t format  = rd(a, A_FORMAT);
      uint32_t sel     = rd(a, A_DEST_SEL);
      uint32_t type    = rd(a, A_INDEX_TYPE);
      uint32_t swap    = rd(a, A_ENDIAN);
      uint32_t src     = index_source(fs, type, rd(a, A_DIVISOR));
      uint32_t hw      = format & 0x3F;
      uint32_t w0;
      uint32_t w1;
      uint32_t w2;
      if (swap == 3)
         swap = default_swap(hw);

      w0 = field(0, 0, 5, 1); /* a semantic fetch */
      w0 = field(w0, 8, 8, rd(a, A_BUFFER) + 0xA0);
      w0 = field(w0, 5, 2, type);
      w0 = field(w0, 24, 2, src);

      w1 = field(0, 0, 8, rd(a, A_LOCATION) & 0xFF);
      w1 = field(w1, 22, 6, hw < 20 ? fetch_format[hw] & 0x3F : 0);
      w1 = field(w1, 28, 2, (format & 0x800) ? 2 : (format & 0x100) ? 1 : 0);
      if (format & 0x200)
         w1 = field(w1, 30, 1, 1); /* signed */
      w1 = field(w1, 9, 3, (sel >> 24) & 7);
      w1 = field(w1, 12, 3, (sel >> 16) & 7);
      w1 = field(w1, 15, 3, (sel >> 8) & 7);
      w1 = field(w1, 18, 3, sel & 7);

      w2 = field(0, 0, 16, rd(a, A_OFFSET));
      w2 = field(w2, 16, 2, swap);

      put(out, w0);
      put(out + 4, w1);
      put(out + 8, w2);
      put(out + 12, 0);
      out += 16;
   }

   wr(fs, FS_SIZE, (uint32_t)(out - program));
   wr(fs, FS_RESOURCES, 2); /* two registers */
}

uint32_t gx2fs_ps_stack_entries(uint32_t resources_be)
{
   return (resources_be >> 8) & 0xFF;
}
