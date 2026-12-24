/* The frontend's NFC reader to the title's NFC library (nfc_bridge.h) */

#include <string.h>

#include "nfc_bridge.h"

/* The serial of the tag on the reader once the title has had it, or it
 * turned out to be none the title can use: such a tag is not touched
 * again until it leaves the reader and comes back. */
static uint32_t nfc_bridge_handled;

unsigned nfc_bridge_run(const struct retro_nfc_interface *nfc,
      const nfc_bridge_title_t *title)
{
   struct retro_nfc_tag tag;
   uint8_t written[NFC_BRIDGE_TAG_SIZE];
   uint32_t serial = 0;
   unsigned events = 0;
   bool present;

   if (!nfc || !nfc->get_tag || !nfc->commit)
      return 0;

   tag.data   = NULL;
   tag.size   = 0;
   tag.serial = 0;
   tag.type   = RETRO_NFC_TAG_UNKNOWN;
   present    = nfc->get_tag(&tag) && tag.data;

   /* The title's threads cannot reach the tag's memory, lent for this
    * call alone: what one wrote waits in the library and is copied in
    * here */
   if (title->take_written(written, &serial))
   {
      if (     present
            && tag.serial == serial
            && tag.size >= NFC_BRIDGE_TAG_SIZE)
      {
         memcpy(tag.data, written, NFC_BRIDGE_TAG_SIZE);
         events |= nfc->commit(serial, 0, NFC_BRIDGE_TAG_SIZE)
               ? NFC_BRIDGE_STORED : NFC_BRIDGE_LOST;
      }
      else
         events |= NFC_BRIDGE_LOST;
   }

   if (!present)
   {
      nfc_bridge_handled = 0;
      return events;
   }
   if (tag.serial == nfc_bridge_handled)
      return events;

   if (tag.type != RETRO_NFC_TAG_TYPE2 || tag.size < NFC_BRIDGE_TAG_SIZE)
   {
      nfc_bridge_handled = tag.serial;
      return events | NFC_BRIDGE_REFUSED;
   }
   /* On the reader before the title looks: it waits there */
   if (!title->wants_tag())
      return events;

   switch (title->touch(tag.data, tag.size, tag.serial))
   {
      case 1:
         nfc_bridge_handled = tag.serial;
         events            |= NFC_BRIDGE_TOUCHED;
         break;
      case 0:
         break;
      default:
         nfc_bridge_handled = tag.serial;
         events            |= NFC_BRIDGE_REFUSED;
         break;
   }
   return events;
}

void nfc_bridge_reset(void)
{
   nfc_bridge_handled = 0;
}
