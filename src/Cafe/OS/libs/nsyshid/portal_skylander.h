#ifndef NSYSHID_PORTAL_SKYLANDER_H
#define NSYSHID_PORTAL_SKYLANDER_H

/* The emulated Skylanders portal. Its commands come as SET_REPORTs and run
 * one at a time (hid_portal); an answer is queued for the next interrupt
 * read, and a read with none queued reports the figures' status at once,
 * from a word the command runner publishes. No figure is placed on it in
 * this core. C89. */

#include <stdint.h>

#include <boolean.h>
#include <retro_common_api.h>

#include "hid_portal.h"

RETRO_BEGIN_DECLS

#define PORTAL_SKY_FIGURES 16
#define PORTAL_SKY_BLOCKS 0x40
#define PORTAL_SKY_REPLY 64

/* a figure's status */
enum
{
   PORTAL_SKY_REMOVED = 0,
   PORTAL_SKY_READY = 1,
   PORTAL_SKY_REMOVING = 2,
   PORTAL_SKY_ADDED = 3
};

typedef struct portal_sky_figure
{
   unsigned char data[PORTAL_SKY_BLOCKS * 16];
   unsigned char status;
} portal_sky_figure_t;

typedef struct portal_sky_state
{
   portal_sky_figure_t figures[PORTAL_SKY_FIGURES];
   unsigned char leds[3][3]; /* right, left, trap: red, green, blue */
   bool activated;
} portal_sky_state_t;

void portal_sky_reset(portal_sky_state_t *s);
/* a command of up to len bytes (the rest read as zero); true with an
 * answer to queue */
bool portal_sky_command(portal_sky_state_t *s, const unsigned char *cmd,
      unsigned len, unsigned char reply[PORTAL_SKY_REPLY]);
/* the figures' status, two bits each from the first */
uint32_t portal_sky_status(const portal_sky_state_t *s);

void portal_sky_start(void);
void portal_sky_close(void);
void portal_sky_stop(void);
void portal_sky_submit(const unsigned char *buf, unsigned len);
/* an answer queued, or the status: never waits */
void portal_sky_read(unsigned char out[PORTAL_SKY_REPLY]);

RETRO_END_DECLS

#endif
