#ifndef NSYSHID_PORTAL_DIMENSIONS_H
#define NSYSHID_PORTAL_DIMENSIONS_H

/* The emulated LEGO Dimensions toy pad, run as the Infinity base is
 * (portal_infinity.h): one command at a time, each answer queued for an
 * interrupt read. Its payloads are TEA-enciphered with the pad's key. No
 * figure is placed on it in this core. C89. */

#include <stdint.h>

#include <boolean.h>
#include <retro_common_api.h>

#include "hid_portal.h"

RETRO_BEGIN_DECLS

#define PORTAL_DIM_FIGURES 7
#define PORTAL_DIM_PAGES 0x2D
#define PORTAL_DIM_REPLY 32

typedef struct portal_dim_figure
{
   unsigned char data[PORTAL_DIM_PAGES * 4];
   uint32_t id;
   unsigned char index; /* 255 for none */
   unsigned char pad;
} portal_dim_figure_t;

typedef struct portal_dim_state
{
   portal_dim_figure_t figures[PORTAL_DIM_FIGURES];
   uint32_t rng[4];
} portal_dim_state_t;

void portal_dim_reset(portal_dim_state_t *s);
/* a command of up to len bytes (the rest read as zero) and its answer */
void portal_dim_command(portal_dim_state_t *s, const unsigned char *cmd,
      unsigned len, unsigned char reply[PORTAL_DIM_REPLY]);

void portal_dim_start(void);
void portal_dim_close(void);
void portal_dim_stop(void);
void portal_dim_submit(const unsigned char *buf, unsigned len);
/* waits for an answer; false once closed */
bool portal_dim_read(unsigned char out[PORTAL_DIM_REPLY]);

RETRO_END_DECLS

#endif
