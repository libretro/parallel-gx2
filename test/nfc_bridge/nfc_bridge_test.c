/* nfc_bridge.c between a scripted frontend reader and a scripted title:
 * a tag is touched to the title once, and only when it looks for one; a
 * tag the title cannot use is left alone until it comes back; what the
 * title writes reaches the tag it wrote and no other, in the size it
 * wrote. */

#include <stdio.h>
#include <string.h>

#include "nfc_bridge.h"

static unsigned failures;

#define CHECK(cond, what) \
   do { \
      if (!(cond)) \
      { \
         fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, what); \
         failures++; \
      } \
   } while (0)

/* The frontend's reader */
static uint8_t reader_mem[924];
static uint32_t reader_size;
static uint32_t reader_serial;
static enum retro_nfc_tag_type reader_type;
static bool reader_present;
static bool reader_refuses;
static unsigned reader_commits;
static uint32_t commit_serial, commit_offset, commit_len;

static bool RETRO_CALLCONV reader_get_tag(struct retro_nfc_tag *tag)
{
   if (!reader_present)
      return false;
   tag->data   = reader_mem;
   tag->size   = reader_size;
   tag->serial = reader_serial;
   tag->type   = reader_type;
   return true;
}

static bool RETRO_CALLCONV reader_commit(uint32_t serial, uint32_t offset,
      uint32_t len)
{
   reader_commits++;
   commit_serial = serial;
   commit_offset = offset;
   commit_len    = len;
   return !reader_refuses;
}

static void reader_place(uint32_t serial, uint32_t size,
      enum retro_nfc_tag_type type, uint8_t fill)
{
   memset(reader_mem, fill, sizeof(reader_mem));
   reader_serial  = serial;
   reader_size    = size;
   reader_type    = type;
   reader_present = true;
}

/* The title */
static bool title_wants;
static int title_answer;
static unsigned title_touches;
static uint32_t title_serial;
static uint8_t title_first;
static bool title_wrote;
static uint32_t title_wrote_serial;
static uint32_t title_wrote_size = 532;

static bool title_wants_tag(void) { return title_wants; }

static int title_touch(const struct retro_nfc_tag *tag)
{
   title_touches++;
   title_serial = tag->serial;
   title_first  = tag->data[0];
   return title_answer;
}

static bool title_take_written(uint8_t *data, uint32_t *size,
      uint32_t *serial)
{
   if (!title_wrote)
      return false;
   title_wrote = false;
   memset(data, 0xEE, title_wrote_size <= NFC_BRIDGE_TAG_MAX
         ? title_wrote_size : NFC_BRIDGE_TAG_MAX);
   *size       = title_wrote_size;
   *serial     = title_wrote_serial;
   return true;
}

static const nfc_bridge_title_t title = {
   title_wants_tag, title_touch, title_take_written
};

int main(void)
{
   struct retro_nfc_interface nfc;
   unsigned i;

   memset(&nfc, 0, sizeof(nfc));
   title_answer = 1;

   /* No reader from the frontend */
   title_wrote = true;
   CHECK(nfc_bridge_run(NULL, &title) == 0
         && nfc_bridge_run(&nfc, &title) == 0 && title_wrote,
         "ran without a reader");
   title_wrote = false;
   nfc.interface_version = 1;
   nfc.get_tag           = reader_get_tag;
   nfc.commit            = reader_commit;

   CHECK(nfc_bridge_run(&nfc, &title) == 0 && !title_touches,
         "a touch from an empty reader");

   /* On the reader before the title looks: it waits, then goes once */
   reader_place(7, 540, RETRO_NFC_TAG_TYPE2, 0x11);
   CHECK(nfc_bridge_run(&nfc, &title) == 0
         && nfc_bridge_run(&nfc, &title) == 0 && !title_touches,
         "touched a title that does not look");
   title_wants = true;
   CHECK(nfc_bridge_run(&nfc, &title) == NFC_BRIDGE_TOUCHED
         && title_touches == 1 && title_serial == 7 && title_first == 0x11,
         "no touch once the title looks");
   for (i = 0; i < 5; i++)
      nfc_bridge_run(&nfc, &title);
   CHECK(title_touches == 1, "a tag that stayed touched again");

   /* The title is busy: asked again the next run */
   reader_place(8, 540, RETRO_NFC_TAG_TYPE2, 0x22);
   title_answer = 0;
   CHECK(nfc_bridge_run(&nfc, &title) == 0 && title_touches == 2,
         "a busy title not asked");
   title_answer = 1;
   CHECK(nfc_bridge_run(&nfc, &title) == NFC_BRIDGE_TOUCHED
         && title_touches == 3 && title_serial == 8,
         "a busy title not asked again");

   /* The same tag taken off and put back is a new touch */
   reader_present = false;
   CHECK(nfc_bridge_run(&nfc, &title) == 0, "an event for a tag that left");
   reader_place(9, 540, RETRO_NFC_TAG_TYPE2, 0x22);
   CHECK(nfc_bridge_run(&nfc, &title) == NFC_BRIDGE_TOUCHED
         && title_touches == 4, "a tag put back not touched");

   /* A tag the title cannot use: said once, not offered again */
   reader_place(12, 1024, RETRO_NFC_TAG_MIFARE_CLASSIC, 0x55);
   title_answer = -1;
   CHECK(nfc_bridge_run(&nfc, &title) == NFC_BRIDGE_REFUSED
         && nfc_bridge_run(&nfc, &title) == 0 && title_touches == 5,
         "a tag the title refused offered again");
   title_answer = 1;

   /* What the title wrote goes to the tag it wrote: its octets in the
    * lent memory, the password pages after them left alone, one commit */
   reader_place(13, 540, RETRO_NFC_TAG_TYPE2, 0x66);
   nfc_bridge_run(&nfc, &title);
   title_wrote        = true;
   title_wrote_serial = 13;
   CHECK(nfc_bridge_run(&nfc, &title) == NFC_BRIDGE_STORED
         && reader_commits == 1 && commit_serial == 13
         && commit_offset == 0 && commit_len == 532,
         "a write not committed");
   CHECK(reader_mem[0] == 0xEE && reader_mem[531] == 0xEE
         && reader_mem[532] == 0x66 && reader_mem[539] == 0x66,
         "a write not in the tag's memory, or past it");
   CHECK(nfc_bridge_run(&nfc, &title) == 0 && reader_commits == 1,
         "a write committed twice");

   /* Written to a tag that has left, or been replaced: nothing stored */
   title_wrote        = true;
   title_wrote_serial = 13;
   reader_place(14, 540, RETRO_NFC_TAG_TYPE2, 0x77);
   title_wants = false;
   CHECK(nfc_bridge_run(&nfc, &title) == NFC_BRIDGE_LOST
         && reader_commits == 1 && reader_mem[0] == 0x77,
         "a write to another tag");
   title_wrote    = true;
   reader_present = false;
   CHECK(nfc_bridge_run(&nfc, &title) == NFC_BRIDGE_LOST
         && reader_commits == 1, "a write to no tag");

   /* A Type 1 tag written whole; a write longer than the tag on the
    * reader, or than any tag, is none */
   reader_place(16, 512, RETRO_NFC_TAG_TYPE1, 0x99);
   title_wrote        = true;
   title_wrote_serial = 16;
   title_wrote_size   = 512;
   CHECK(nfc_bridge_run(&nfc, &title) == NFC_BRIDGE_STORED
         && reader_commits == 2 && commit_len == 512
         && reader_mem[511] == 0xEE && reader_mem[512] == 0x99,
         "a Type 1 tag not written");
   title_wrote        = true;
   title_wrote_size   = 532;
   CHECK(nfc_bridge_run(&nfc, &title) == NFC_BRIDGE_LOST
         && reader_commits == 2, "a write longer than its tag");
   reader_place(17, 924, RETRO_NFC_TAG_TYPE2, 0x99);
   title_wrote        = true;
   title_wrote_serial = 17;
   title_wrote_size   = 541;
   CHECK(nfc_bridge_run(&nfc, &title) == NFC_BRIDGE_LOST
         && reader_commits == 2 && reader_mem[0] == 0x99,
         "a write longer than any tag");
   title_wrote_size   = 532;

   /* The frontend cannot store it */
   reader_place(15, 540, RETRO_NFC_TAG_TYPE2, 0x88);
   title_wrote        = true;
   title_wrote_serial = 15;
   reader_refuses     = true;
   CHECK(nfc_bridge_run(&nfc, &title) == NFC_BRIDGE_LOST
         && reader_commits == 3, "a refused commit taken for stored");
   reader_refuses = false;

   /* A new content: the tag still on the reader is new to it */
   title_wants = true;
   nfc_bridge_run(&nfc, &title);
   i = title_touches;
   nfc_bridge_reset();
   CHECK(nfc_bridge_run(&nfc, &title) == NFC_BRIDGE_TOUCHED
         && title_touches == i + 1, "no touch after a reset");

   if (failures)
   {
      fprintf(stderr, "%u failure(s)\n", failures);
      return 1;
   }
   printf("nfc_bridge_test: ok\n");
   return 0;
}
