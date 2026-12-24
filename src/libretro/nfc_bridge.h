#ifndef LIBRETRO_NFC_BRIDGE_H
#define LIBRETRO_NFC_BRIDGE_H

/* Between the frontend's NFC reader (RETRO_ENVIRONMENT_GET_NFC_INTERFACE)
 * and the title's NFC library: a tag put on the reader is touched to the
 * title once, when it looks for one, and what the title writes to it goes
 * back to the frontend. Called on the thread that calls retro_run, within
 * it, which is the only place the frontend's calls may be made and the
 * only time a tag's lent memory is there. C89. */

#include <boolean.h>
#include <retro_common_api.h>

#include <libretro.h>

RETRO_BEGIN_DECLS

/* What the title's library keeps of a figure's NTAG215: all 540 octets
 * but the two password pages at its end, which no reader gets to read */
#define NFC_BRIDGE_TAG_SIZE 532

/* The title's side. Each may be called while the title's threads run. */
typedef struct nfc_bridge_title
{
   /* The title looks for a tag and has none */
   bool (*wants_tag)(void);
   /* Hands the title a tag: 1 taken (its bytes copied), 0 not now, -1 not
    * a tag the title can use */
   int (*touch)(const uint8_t *data, uint32_t size, uint32_t serial);
   /* What the title wrote since the last call, and the serial of the tag
    * it wrote: NFC_BRIDGE_TAG_SIZE bytes into @data */
   bool (*take_written)(uint8_t *data, uint32_t *serial);
} nfc_bridge_title_t;

#define NFC_BRIDGE_TOUCHED  (1 << 0) /* the title took the tag on the reader */
#define NFC_BRIDGE_REFUSED  (1 << 1) /* the tag on the reader is none it can use */
#define NFC_BRIDGE_STORED   (1 << 2) /* what the title wrote went to the frontend */
#define NFC_BRIDGE_LOST     (1 << 3) /* the tag it wrote was off the reader */

/* Once each retro_run. Returns NFC_BRIDGE_* for what happened. */
unsigned nfc_bridge_run(const struct retro_nfc_interface *nfc,
      const nfc_bridge_title_t *title);

/* Content unloaded: the next tag is new to the next title */
void nfc_bridge_reset(void);

RETRO_END_DECLS

#endif
