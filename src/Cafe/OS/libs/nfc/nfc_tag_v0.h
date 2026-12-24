#ifndef NFC_TAG_V0_H
#define NFC_TAG_V0_H

/* NFC version 0 tags: a 512-byte Type 1 tag, 64 blocks of 8 bytes. Block 0
 * is the UID, 0xd is reserved and 0xe and 0xf hold the lock bytes, a bit
 * for each block. The locked blocks, in order, are the locked area; the
 * rest, in order, are the data area: a capability container of 4 bytes and
 * TLVs after it, the NDEF one holding the message whose record of unknown
 * type is what a title reads and writes.
 *
 * The tag is kept as its 512 bytes and read and written in place: nothing
 * here allocates. C89. */

#include <stdint.h>
#include <boolean.h>
#include <retro_common_api.h>

RETRO_BEGIN_DECLS

#define NFC_TAG_V0_SIZE     512
/* The most the locked area or the data area comes to: every block but the
 * UID, the reserved one and the lock bytes' two */
#define NFC_TAG_V0_AREA_MAX 480

typedef struct nfc_tag_v0
{
   /* A bit for each locked block, the four above left out */
   uint64_t locked;
   /* The data area's size, and where in it the NDEF TLV's value is */
   uint16_t area_size;
   uint16_t ndef_offset;
   uint16_t ndef_size;
   uint8_t image[NFC_TAG_V0_SIZE];
} nfc_tag_v0_t;

/* Whether @image, NFC_TAG_V0_SIZE bytes, is a version 0 tag: a capability
 * container that says so, TLVs that end within the data area and an NDEF
 * one among them */
bool nfc_tag_v0_valid(const uint8_t *image);

/* The same, and @tag set to it: @image is copied. False leaves @tag as it
 * was. */
bool nfc_tag_v0_parse(nfc_tag_v0_t *tag, const uint8_t *image);

/* The locked area into @out, NFC_TAG_V0_AREA_MAX bytes: its size */
unsigned nfc_tag_v0_locked_area(const nfc_tag_v0_t *tag, uint8_t *out);

/* The payload of the NDEF message's first record of unknown type into
 * @out, NFC_TAG_V0_AREA_MAX bytes: its size, 0 where there is none or the
 * message does not end in a record marked its last */
unsigned nfc_tag_v0_payload(const nfc_tag_v0_t *tag, uint8_t *out);

/* The NDEF message replaced with one record of unknown type holding
 * @payload, the TLVs around it kept and the area after them zeroed.
 * False, and the tag as it was, where it does not fit the data area. */
bool nfc_tag_v0_set_payload(nfc_tag_v0_t *tag, const uint8_t *payload,
      unsigned size);

RETRO_END_DECLS

#endif
