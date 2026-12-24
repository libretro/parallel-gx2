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
   uint8_t written[NFC_BRIDGE_TAG_MAX];
   uint32_t size   = 0;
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
   if (title->take_written(written, &size, &serial))
   {
      if (     present
            && tag.serial == serial
            && size
            && size <= NFC_BRIDGE_TAG_MAX
            && tag.size >= size)
      {
         memcpy(tag.data, written, size);
         events |= nfc->commit(serial, 0, size)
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

   /* On the reader before the title looks: it waits there */
   if (!title->wants_tag())
      return events;

   switch (title->touch(&tag))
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
