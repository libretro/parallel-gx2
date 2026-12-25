#ifndef NSYSHID_PORTAL_INFINITY_H
#define NSYSHID_PORTAL_INFINITY_H

/* The emulated Disney Infinity base. Commands run one at a time on
 * whichever transfer worker hid_portal hands them to, so its state is the
 * runner's alone; each answer is queued for an interrupt read, which waits
 * for one. No figure is placed on it in this core. C89. */

#include <stdint.h>

#include <boolean.h>
#include <retro_common_api.h>

#include "hid_portal.h"

RETRO_BEGIN_DECLS

#define PORTAL_INF_FIGURES 9
#define PORTAL_INF_FIGURE_SIZE (0x14 * 0x10)
#define PORTAL_INF_REPLY 32

typedef struct portal_inf_figure
{
   unsigned char data[PORTAL_INF_FIGURE_SIZE];
   bool present;
   unsigned char order; /* the order it was placed in, 255 for none */
} portal_inf_figure_t;

typedef struct portal_inf_state
{
   portal_inf_figure_t figures[PORTAL_INF_FIGURES];
   uint32_t rng[4];
} portal_inf_state_t;

/* no figures and the generator unseeded */
void portal_inf_reset(portal_inf_state_t *s);
/* a command of up to len bytes (the rest read as zero) and its answer */
void portal_inf_command(portal_inf_state_t *s, const unsigned char *cmd,
      unsigned len, unsigned char reply[PORTAL_INF_REPLY]);

/* for each title, before its transfers start */
void portal_inf_start(void);
/* wakes the reads still waiting, before the transfer workers stop */
void portal_inf_close(void);
/* once they have */
void portal_inf_stop(void);
void portal_inf_submit(const unsigned char *buf, unsigned len);
/* waits for an answer; false once closed */
bool portal_inf_read(unsigned char out[PORTAL_INF_REPLY]);

RETRO_END_DECLS

#endif
