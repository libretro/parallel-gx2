/* NFC version 0 tags (nfc_tag_v0.h). C89. */

#include <string.h>

#include "nfc_tag_v0.h"

#define V0_BLOCK        8
#define V0_BLOCKS       64
/* Blocks 0, 0xd, 0xe and 0xf */
#define V0_RESERVED     ((uint64_t)0xE001)
#define V0_CC_SIZE      4
#define V0_NDEF_MAGIC   0xE1

#define TLV_NULL        0x00
#define TLV_NDEF        0x03
#define TLV_TERMINATOR  0xFE

#define NDEF_IL         0x08
#define NDEF_SR         0x10
#define NDEF_ME         0x40
#define NDEF_MB         0x80
#define NDEF_TNF_MASK   0x07
#define NDEF_TNF_UNKNOWN 5

/* The lock bytes: block 0xe's first two for blocks 0 to 15, block 0xf's
 * last six for the rest */
static uint64_t v0_locks(const uint8_t *image)
{
   const uint8_t *e = image + 0xe * V0_BLOCK;
   const uint8_t *f = image + 0xf * V0_BLOCK;
   return (uint64_t)e[0]
        | (uint64_t)e[1] << 8
        | (uint64_t)f[2] << 16
        | (uint64_t)f[3] << 24
        | (uint64_t)f[4] << 32
        | (uint64_t)f[5] << 40
        | (uint64_t)f[6] << 48
        | (uint64_t)f[7] << 56;
}

/* The blocks with their bit set in @blocks, in order, into @out: the size */
static unsigned v0_gather(const uint8_t *image, uint64_t blocks, uint8_t *out)
{
   unsigned b;
   unsigned n = 0;
   for (b = 0; b < V0_BLOCKS; b++)
   {
      if (!((blocks >> b) & 1))
         continue;
      memcpy(out + n, image + b * V0_BLOCK, V0_BLOCK);
      n += V0_BLOCK;
   }
   return n;
}

/* A TLV's length at @pos, past its tag: 0 to 0xffff and @pos past it, or
 * -1 where the area ends first */
static long v0_tlv_length(const uint8_t *area, unsigned size, unsigned *pos)
{
   unsigned p = *pos;
   long len;
   if (p >= size)
      return -1;
   len = area[p++];
   if (len == 0xff)
   {
      if (size - p < 2)
         return -1;
      len  = (long)area[p] << 8 | area[p + 1];
      p   += 2;
   }
   if ((unsigned long)len > size - p)
      return -1;
   *pos = p;
   return len;
}

/* The data area of @image into @area, NFC_TAG_V0_AREA_MAX bytes, and what
 * nfc_tag_v0_t holds of it */
static bool v0_scan(const uint8_t *image, uint64_t *locked,
      unsigned *area_size, unsigned *ndef_offset, unsigned *ndef_size,
      uint8_t *area)
{
   uint64_t locks = v0_locks(image);
   unsigned size  = v0_gather(image, ~(locks | V0_RESERVED), area);
   unsigned pos   = V0_CC_SIZE;
   bool found     = false;

   /* The capability container: the NDEF magic number, version 1.x and a
    * tag memory size of all 512 bytes */
   if (     size < V0_CC_SIZE
         || area[0] != V0_NDEF_MAGIC
         || (area[1] >> 4) != 1
         || 8u * (area[2] + 1u) < NFC_TAG_V0_SIZE)
      return false;

   while (pos < size)
   {
      long len;
      unsigned tag = area[pos++];
      if (tag == TLV_NULL)
         continue;
      if (tag == TLV_TERMINATOR)
         break;
      if ((len = v0_tlv_length(area, size, &pos)) < 0)
         return false;
      if (tag == TLV_NDEF && !found)
      {
         found        = true;
         *ndef_offset = pos;
         *ndef_size   = (unsigned)len;
      }
      pos += (unsigned)len;
   }

   *locked    = locks & ~V0_RESERVED;
   *area_size = size;
   return found;
}

bool nfc_tag_v0_valid(const uint8_t *image)
{
   uint8_t area[NFC_TAG_V0_AREA_MAX];
   uint64_t locked;
   unsigned area_size, ndef_offset, ndef_size;
   return v0_scan(image, &locked, &area_size, &ndef_offset, &ndef_size, area);
}

bool nfc_tag_v0_parse(nfc_tag_v0_t *tag, const uint8_t *image)
{
   uint8_t area[NFC_TAG_V0_AREA_MAX];
   uint64_t locked;
   unsigned area_size, ndef_offset, ndef_size;
   if (!v0_scan(image, &locked, &area_size, &ndef_offset, &ndef_size, area))
      return false;
   tag->locked      = locked;
   tag->area_size   = (uint16_t)area_size;
   tag->ndef_offset = (uint16_t)ndef_offset;
   tag->ndef_size   = (uint16_t)ndef_size;
   memcpy(tag->image, image, NFC_TAG_V0_SIZE);
   return true;
}

unsigned nfc_tag_v0_locked_area(const nfc_tag_v0_t *tag, uint8_t *out)
{
   return v0_gather(tag->image, tag->locked, out);
}

unsigned nfc_tag_v0_payload(const nfc_tag_v0_t *tag, uint8_t *out)
{
   uint8_t area[NFC_TAG_V0_AREA_MAX];
   const uint8_t *msg;
   const uint8_t *found = NULL;
   unsigned found_size  = 0;
   unsigned size        = tag->ndef_size;
   unsigned pos         = 0;

   v0_gather(tag->image, ~(tag->locked | V0_RESERVED), area);
   msg = area + tag->ndef_offset;

   /* Records to the one marked the message's last */
   for (;;)
   {
      unsigned header, type_size;
      unsigned id_size = 0;
      unsigned long payload_size;

      if (size - pos < 2)
         return 0;
      header    = msg[pos++];
      type_size = msg[pos++];
      if (header & NDEF_SR)
      {
         if (size - pos < 1)
            return 0;
         payload_size = msg[pos++];
      }
      else
      {
         if (size - pos < 4)
            return 0;
         payload_size = (unsigned long)msg[pos] << 24
                      | (unsigned long)msg[pos + 1] << 16
                      | (unsigned long)msg[pos + 2] << 8
                      | (unsigned long)msg[pos + 3];
         pos += 4;
      }
      if (header & NDEF_IL)
      {
         if (size - pos < 1)
            return 0;
         id_size = msg[pos++];
      }
      if (     type_size + id_size > size - pos
            || payload_size > size - pos - type_size - id_size)
         return 0;
      pos += type_size + id_size;
      if (!found && (header & NDEF_TNF_MASK) == NDEF_TNF_UNKNOWN)
      {
         found      = msg + pos;
         found_size = (unsigned)payload_size;
      }
      pos += (unsigned)payload_size;
      if (header & NDEF_ME)
         break;
   }

   if (found_size)
      memcpy(out, found, found_size);
   return found_size;
}

/* A TLV's tag and length to @out at @pos, @size bytes: the position past
 * them, 0 where they and @len bytes of value do not fit */
static unsigned v0_put_tlv(uint8_t *out, unsigned size, unsigned pos,
      unsigned tag, unsigned len)
{
   unsigned head = len >= 0xff ? 4 : 2;
   if (size - pos < head || size - pos - head < len)
      return 0;
   out[pos++] = (uint8_t)tag;
   if (len >= 0xff)
   {
      out[pos++] = 0xff;
      out[pos++] = (uint8_t)(len >> 8);
      out[pos++] = (uint8_t)len;
   }
   else
      out[pos++] = (uint8_t)len;
   return pos;
}

bool nfc_tag_v0_set_payload(nfc_tag_v0_t *tag, const uint8_t *payload,
      unsigned size)
{
   uint8_t area[NFC_TAG_V0_AREA_MAX];
   uint8_t out[NFC_TAG_V0_AREA_MAX];
   uint64_t data_blocks = ~(tag->locked | V0_RESERVED);
   unsigned area_size   = tag->area_size;
   unsigned pos         = V0_CC_SIZE;
   unsigned out_pos     = V0_CC_SIZE;
   unsigned ndef_offset = 0;
   unsigned ndef_size   = 0;
   unsigned b, n;
   bool written         = false;

   if (size > NFC_TAG_V0_AREA_MAX)
      return false;

   v0_gather(tag->image, data_blocks, area);
   memcpy(out, area, V0_CC_SIZE);

   /* The TLVs as they are, the first NDEF one's value the new message */
   while (pos < area_size)
   {
      long len;
      unsigned tlv = area[pos++];
      if (tlv == TLV_NULL)
         continue;
      if (tlv == TLV_TERMINATOR)
      {
         if (out_pos >= area_size)
            return false;
         out[out_pos++] = TLV_TERMINATOR;
         break;
      }
      /* as parsed: they end within the area */
      len = v0_tlv_length(area, area_size, &pos);
      if (tlv == TLV_NDEF && !written)
      {
         /* one record, the message's first and last, of unknown type and
          * no type or ID: its length in a byte where it is under 0xff */
         unsigned head = size < 0xff ? 3 : 6;
         if (!(out_pos = v0_put_tlv(out, area_size, out_pos, tlv, head + size)))
            return false;
         ndef_offset    = out_pos;
         ndef_size      = head + size;
         out[out_pos++] = (uint8_t)(NDEF_MB | NDEF_ME | NDEF_TNF_UNKNOWN
               | (size < 0xff ? NDEF_SR : 0));
         out[out_pos++] = 0;
         if (size >= 0xff)
         {
            out[out_pos++] = 0;
            out[out_pos++] = 0;
            out[out_pos++] = (uint8_t)(size >> 8);
         }
         out[out_pos++] = (uint8_t)size;
         memcpy(out + out_pos, payload, size);
         out_pos       += size;
         written        = true;
      }
      else
      {
         if (!(out_pos = v0_put_tlv(out, area_size, out_pos, tlv, (unsigned)len)))
            return false;
         memcpy(out + out_pos, area + pos, (size_t)len);
         out_pos += (unsigned)len;
      }
      pos += (unsigned)len;
   }
   memset(out + out_pos, 0, area_size - out_pos);

   /* Back to the blocks it came from */
   for (b = 0, n = 0; b < V0_BLOCKS; b++)
   {
      if (!((data_blocks >> b) & 1))
         continue;
      memcpy(tag->image + b * V0_BLOCK, out + n, V0_BLOCK);
      n += V0_BLOCK;
   }
   tag->ndef_offset = (uint16_t)ndef_offset;
   tag->ndef_size   = (uint16_t)ndef_size;
   return true;
}
