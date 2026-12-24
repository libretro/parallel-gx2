/* NFC version 0 tags (nfc_tag_v0.c): tags with random blocks locked - the
 * UID, the reserved and the lock byte blocks kept as they are, the locked
 * blocks' data apart, the rest the capability container and the TLVs - read,
 * and written the same byte for byte where the same is written; a write
 * that fits read back with the TLVs around the NDEF one kept, one that does
 * not refused with the tag untouched; NDEF messages a title's data is and is
 * not found in; and what is no version 0 tag refused. C89. */
#include <stdio.h>
#include <string.h>

#include "Cafe/OS/libs/nfc/nfc_tag_v0.h"

static int s_failures;
#define CHECK(cond) do { if (!(cond)) { if (s_failures < 20) printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); s_failures++; } } while (0)

static unsigned long s_seed = 17;
static unsigned rnd(void)
{
   s_seed = s_seed * 1103515245UL + 12345UL;
   return (unsigned)((s_seed >> 16) & 0x7fff);
}

#define RESERVED(b) ((b) == 0 || (b) == 0xd || (b) == 0xe || (b) == 0xf)

/* A tag of random bytes with @locks' blocks locked (a bit each, the reserved
 * blocks' own set as a tag has them) and @area its data area: the area's
 * size */
static unsigned make_tag(uint8_t *tag, const uint8_t *locks, const uint8_t *area)
{
   unsigned b, i;
   unsigned n = 0;
   for (i = 0; i < 512; i++)
      tag[i] = (uint8_t)rnd();
   tag[0xe * 8]     = locks[0] | 0x01;
   tag[0xe * 8 + 1] = locks[1] | 0xe0;
   for (i = 2; i < 8; i++)
      tag[0xf * 8 + i] = locks[i];
   for (b = 0; b < 64; b++)
   {
      if (RESERVED(b) || ((locks[b / 8] >> (b % 8)) & 1))
         continue;
      if (area)
         memcpy(tag + b * 8, area + n, 8);
      n += 8;
   }
   return n;
}

/* The capability container and an NDEF TLV of one record of unknown type
 * holding @size bytes of @payload: what a title's write comes to. Its size. */
static unsigned make_area(uint8_t *area, const uint8_t *payload, unsigned size)
{
   unsigned n    = 0;
   unsigned head = size < 0xff ? 3 : 6;
   area[n++] = 0xe1;
   area[n++] = 0x10;
   area[n++] = 0x3f;
   area[n++] = 0x00;
   area[n++] = 0x03;
   if (head + size >= 0xff)
   {
      area[n++] = 0xff;
      area[n++] = (uint8_t)((head + size) >> 8);
   }
   area[n++] = (uint8_t)(head + size);
   area[n++] = (uint8_t)(0xc5 | (size < 0xff ? 0x10 : 0));
   area[n++] = 0;
   if (size >= 0xff)
   {
      area[n++] = 0;
      area[n++] = 0;
      area[n++] = (uint8_t)(size >> 8);
   }
   area[n++] = (uint8_t)size;
   memcpy(area + n, payload, size);
   return n + size;
}

static void random_tags(void)
{
   int round;
   int tested = 0;
   for (round = 0; round < 3000; round++)
   {
      uint8_t tag[512], area[480 + 8], payload[480], out[NFC_TAG_V0_AREA_MAX], locked[480];
      uint8_t locks[8];
      nfc_tag_v0_t parsed, before;
      unsigned b, i, cap, size, used, nlocked = 0;

      memset(locks, 0, sizeof(locks));
      for (b = 0x10; b < 64; b++)
         if (rnd() % 4 == 0)
            locks[b / 8] |= (uint8_t)(1 << (b % 8));
      if (round % 5 == 0)
         locks[0] |= 0x1e; /* blocks 1 to 4 too, below the reserved ones */
      cap = make_tag(tag, locks, NULL);
      if (cap < 24)
         continue;
      /* a payload that fills the area to the byte, or leaves some */
      size = cap - 4 - 2 - 3;
      if (size >= 0xff - 3)
         size = cap - 4 - 4 - (cap - 4 - 4 - 6 >= 0xff ? 6 : 3);
      if (round % 3 == 0)
         size = rnd() % (size + 1);
      for (i = 0; i < size; i++)
         payload[i] = (uint8_t)rnd();
      memset(area, 0, sizeof(area));
      used = make_area(area, payload, size);
      if (used > cap)
         continue;
      make_tag(tag, locks, area);
      for (b = 0; b < 64; b++)
         if (!RESERVED(b) && ((locks[b / 8] >> (b % 8)) & 1))
         {
            memcpy(locked + nlocked, tag + b * 8, 8);
            nlocked += 8;
         }

      CHECK(nfc_tag_v0_valid(tag));
      CHECK(nfc_tag_v0_parse(&parsed, tag));
      CHECK(!memcmp(parsed.image, tag, 512));
      CHECK(parsed.area_size == cap);
      CHECK(nfc_tag_v0_locked_area(&parsed, out) == nlocked && !memcmp(out, locked, nlocked));
      if (size)
         CHECK(nfc_tag_v0_payload(&parsed, out) == size && !memcmp(out, payload, size));
      else
         CHECK(nfc_tag_v0_payload(&parsed, out) == 0);
      /* the same written: the same tag */
      CHECK(nfc_tag_v0_set_payload(&parsed, payload, size));
      CHECK(!memcmp(parsed.image, tag, 512));
      /* another that fits: read back, and nothing but the data area's
       * blocks changed */
      size = rnd() % (size + 1);
      for (i = 0; i < size; i++)
         payload[i] = (uint8_t)rnd();
      CHECK(nfc_tag_v0_set_payload(&parsed, payload, size));
      if (size)
         CHECK(nfc_tag_v0_payload(&parsed, out) == size && !memcmp(out, payload, size));
      CHECK(nfc_tag_v0_locked_area(&parsed, out) == nlocked && !memcmp(out, locked, nlocked));
      for (b = 0; b < 64; b++)
         if (RESERVED(b))
            CHECK(!memcmp(parsed.image + b * 8, tag + b * 8, 8));
      CHECK(nfc_tag_v0_valid(parsed.image));
      /* more than the area holds: refused, the tag as it was */
      before = parsed;
      CHECK(!nfc_tag_v0_set_payload(&parsed, payload, cap - 4 - 2 - 2));
      CHECK(!nfc_tag_v0_set_payload(&parsed, payload, 481));
      CHECK(!memcmp(&before, &parsed, sizeof(parsed)));
      tested++;
   }
   printf("nfc_tag: %d tags read and written\n", tested);
   CHECK(tested > 2500);
}

/* A tag with @area the start of its data area: blocks 1 to 12, 96 bytes,
 * with the blocks from 16 on locked, or every block there is for more */
static void tag_of(uint8_t *tag, const uint8_t *area, unsigned size)
{
   uint8_t locks[8];
   uint8_t full[480];
   memset(locks, size <= 96 ? 0xff : 0, sizeof(locks));
   locks[0] = locks[1] = 0;
   memset(full, 0, sizeof(full));
   memcpy(full, area, size);
   make_tag(tag, locks, full);
}

static void refused_tags(void)
{
   uint8_t tag[512];
   uint8_t locks[8];
   static const uint8_t no_ndef[]   = { 0xe1, 0x10, 0x3f, 0, 0x01, 0x03, 1, 2, 3, 0xfe };
   static const uint8_t good[]      = { 0xe1, 0x10, 0x3f, 0, 0x03, 0x04, 0xd5, 0, 1, 7, 0xfe };
   static const uint8_t magic[]     = { 0xe0, 0x10, 0x3f, 0, 0x03, 0x04, 0xd5, 0, 1, 7, 0xfe };
   static const uint8_t version[]   = { 0xe1, 0x20, 0x3f, 0, 0x03, 0x04, 0xd5, 0, 1, 7, 0xfe };
   static const uint8_t memory[]    = { 0xe1, 0x10, 0x3e, 0, 0x03, 0x04, 0xd5, 0, 1, 7, 0xfe };
   static const uint8_t after_end[] = { 0xe1, 0x10, 0x3f, 0, 0xfe, 0, 0x03, 0x04, 0xd5, 0, 1, 7 };
   uint8_t past[480];

   tag_of(tag, good, sizeof(good));
   CHECK(nfc_tag_v0_valid(tag));
   tag_of(tag, no_ndef, sizeof(no_ndef));
   CHECK(!nfc_tag_v0_valid(tag));
   tag_of(tag, magic, sizeof(magic));
   CHECK(!nfc_tag_v0_valid(tag));
   tag_of(tag, version, sizeof(version));
   CHECK(!nfc_tag_v0_valid(tag));
   tag_of(tag, memory, sizeof(memory));
   CHECK(!nfc_tag_v0_valid(tag));
   /* an NDEF TLV past the terminator is none */
   tag_of(tag, after_end, sizeof(after_end));
   CHECK(!nfc_tag_v0_valid(tag));
   /* a TLV that runs past the area's end, by its length and by a length
    * cut short */
   memset(past, 0, sizeof(past));
   memcpy(past, good, 4);
   past[478] = 0x03;
   past[479] = 0x01;
   tag_of(tag, past, sizeof(past));
   CHECK(!nfc_tag_v0_valid(tag));
   past[478] = 0;
   past[479] = 0x03;
   tag_of(tag, past, sizeof(past));
   CHECK(!nfc_tag_v0_valid(tag));
   past[477] = 0x03;
   past[478] = 0xff;
   past[479] = 0x00;
   tag_of(tag, past, sizeof(past));
   CHECK(!nfc_tag_v0_valid(tag));
   /* every block locked: no data area */
   memset(locks, 0xff, sizeof(locks));
   make_tag(tag, locks, NULL);
   CHECK(!nfc_tag_v0_valid(tag));
}

static void messages(void)
{
   uint8_t tag[512], out[NFC_TAG_V0_AREA_MAX];
   nfc_tag_v0_t parsed;
   /* a well-known record with a type and an ID, then the unknown one in the
    * long form, the message's last */
   static const uint8_t second[] = { 0xe1, 0x10, 0x3f, 0,
      0x03, 18, 0x99, 1, 2, 1, 'T', 'i', 9, 9, 0x45, 0, 0, 0, 0, 3, 5, 6, 7, 0xaa, 0xfe };
   /* no record marked the last */
   static const uint8_t no_end[] = { 0xe1, 0x10, 0x3f, 0, 0x03, 0x04, 0x95, 0, 1, 7, 0xfe };
   /* the record's payload runs past the message */
   static const uint8_t cut[]    = { 0xe1, 0x10, 0x3f, 0, 0x03, 0x04, 0xd5, 0, 2, 7, 0xfe };
   /* no record of unknown type */
   static const uint8_t other[]  = { 0xe1, 0x10, 0x3f, 0, 0x03, 0x04, 0xd2, 0, 1, 7, 0xfe };
   /* a lock control TLV and NULLs before the NDEF one, a proprietary one and
    * the terminator after: kept by a write, the NULLs dropped */
   static const uint8_t around[] = { 0xe1, 0x10, 0x3f, 0,
      0x01, 0x03, 0xf2, 0x30, 0x33, 0, 0, 0x03, 0x04, 0xd5, 0, 1, 7, 0xfd, 0x02, 0xb, 0xc, 0xfe };
   static const uint8_t wrote[]  = { 0xe1, 0x10, 0x3f, 0,
      0x01, 0x03, 0xf2, 0x30, 0x33, 0x03, 0x06, 0xd5, 0, 3, 4, 5, 6, 0xfd, 0x02, 0xb, 0xc, 0xfe };
   static const uint8_t payload[] = { 4, 5, 6 };
   uint8_t expect[512];
   uint8_t big[100];

   tag_of(tag, second, sizeof(second));
   CHECK(nfc_tag_v0_parse(&parsed, tag));
   CHECK(nfc_tag_v0_payload(&parsed, out) == 3 && out[0] == 5 && out[1] == 6 && out[2] == 7);
   tag_of(tag, no_end, sizeof(no_end));
   CHECK(nfc_tag_v0_parse(&parsed, tag));
   CHECK(nfc_tag_v0_payload(&parsed, out) == 0);
   tag_of(tag, cut, sizeof(cut));
   CHECK(nfc_tag_v0_parse(&parsed, tag));
   CHECK(nfc_tag_v0_payload(&parsed, out) == 0);
   tag_of(tag, other, sizeof(other));
   CHECK(nfc_tag_v0_parse(&parsed, tag));
   CHECK(nfc_tag_v0_payload(&parsed, out) == 0);

   tag_of(tag, around, sizeof(around));
   CHECK(nfc_tag_v0_parse(&parsed, tag));
   CHECK(nfc_tag_v0_payload(&parsed, out) == 1 && out[0] == 7);
   CHECK(nfc_tag_v0_set_payload(&parsed, payload, sizeof(payload)));
   memcpy(expect, tag, 512);
   memset(expect + 8, 0, 96);
   memcpy(expect + 8, wrote, sizeof(wrote));
   CHECK(!memcmp(parsed.image, expect, 512));
   CHECK(nfc_tag_v0_payload(&parsed, out) == 3 && !memcmp(out, payload, 3));
   /* 96 bytes of area hold the TLVs around it and 77 of payload */
   memset(big, 0x5a, sizeof(big));
   CHECK(nfc_tag_v0_set_payload(&parsed, big, 77));
   CHECK(nfc_tag_v0_payload(&parsed, out) == 77 && !memcmp(out, big, 77));
   CHECK(!nfc_tag_v0_set_payload(&parsed, big, 78));
   CHECK(nfc_tag_v0_payload(&parsed, out) == 77);
}

int main(void)
{
   random_tags();
   refused_tags();
   messages();
   if (s_failures)
   {
      printf("nfc_tag_test: %d failed\n", s_failures);
      return 1;
   }
   printf("nfc_tag_test: all passed\n");
   return 0;
}
