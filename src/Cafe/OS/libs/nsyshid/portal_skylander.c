#include <string.h>

#include <retro_atomic.h>

#include "portal_skylander.h"

static const char sky_name[] = "Skylander portal";

static void sky_leds(portal_sky_state_t *s, unsigned side,
      const unsigned char rgb[3])
{
   switch (side)
   {
      case 0x00:
         memcpy(s->leds[0], rgb, 3);
         break;
      case 0x01:
         memcpy(s->leds[0], rgb, 3);
         memcpy(s->leds[1], rgb, 3);
         break;
      case 0x02:
         memcpy(s->leds[1], rgb, 3);
         break;
      case 0x03:
         memcpy(s->leds[2], rgb, 3);
         break;
      default:
         break;
   }
}

void portal_sky_reset(portal_sky_state_t *s)
{
   memset(s, 0, sizeof(*s));
   s->activated = true;
}

uint32_t portal_sky_status(const portal_sky_state_t *s)
{
   uint32_t status = 0;
   int i;
   for (i = PORTAL_SKY_FIGURES - 1; i >= 0; i--)
      status = (status << 2) | (s->figures[i].status & 3u);
   return status;
}

bool portal_sky_command(portal_sky_state_t *s, const unsigned char *cmd,
      unsigned len, unsigned char reply[PORTAL_SKY_REPLY])
{
   unsigned char buf[HID_PORTAL_REPORT];
   portal_sky_figure_t *fig;
   unsigned num;

   memset(buf, 0, sizeof(buf));
   memcpy(buf, cmd, len < sizeof(buf) ? len : sizeof(buf));
   memset(reply, 0, PORTAL_SKY_REPLY);

   switch (buf[0])
   {
      case 'A': /* activate */
         reply[0] = buf[0];
         reply[1] = buf[1];
         reply[2] = 0xFF;
         reply[3] = 0x77;
         s->activated = true;
         break;
      case 'C': /* colour of both sides */
         sky_leds(s, 0x01, buf + 1);
         break;
      case 'J':
         sky_leds(s, buf[1], buf + 2);
         reply[0] = buf[0];
         break;
      case 'L': /* side 2 is the trap's */
         sky_leds(s, buf[1] == 0x02 ? 0x04 : buf[1], buf + 2);
         break;
      case 'M':
         reply[0] = buf[0];
         reply[1] = buf[1];
         reply[3] = 0x19;
         break;
      case 'Q': /* a block read */
      case 'W': /* a block written */
         num = buf[1] & 0xFu;
         fig = &s->figures[num];
         reply[0] = buf[0];
         reply[2] = buf[2];
         if ((fig->status & 1) && buf[2] < PORTAL_SKY_BLOCKS)
         {
            reply[1] = (unsigned char)(0x10 | num);
            if (buf[0] == 'Q')
               memcpy(reply + 3, fig->data + 16 * buf[2], 16);
            else
               memcpy(fig->data + 16 * buf[2], buf + 3, 16);
         }
         else
            reply[1] = (unsigned char)num;
         break;
      case 'R':
         reply[0] = buf[0];
         reply[1] = 0x02;
         reply[2] = 0x1b;
         break;
      case 'S': /* no answer */
      case 'V':
         break;
      default:
         hid_portal_log(sky_name, "unknown command", buf[0]);
         break;
   }
   return reply[0] != 0;
}

static struct
{
   hid_portal_t portal;
   portal_sky_state_t state;
   /* read by any transfer */
   retro_atomic_int_t status;
   retro_atomic_int_t active;
   retro_atomic_int_t counter;
   bool started;
} sky_portal;

static void sky_run(void *ctx, const unsigned char *cmd, unsigned len)
{
   unsigned char report[HID_PORTAL_REPORT];
   (void)ctx;
   if (portal_sky_command(&sky_portal.state, cmd, len, report))
      hid_portal_report(&sky_portal.portal, report);
   retro_atomic_store_release_int(&sky_portal.status,
         (int)portal_sky_status(&sky_portal.state));
   retro_atomic_store_release_int(&sky_portal.active,
         sky_portal.state.activated ? 1 : 0);
}

void portal_sky_start(void)
{
   portal_sky_stop();
   portal_sky_reset(&sky_portal.state);
   retro_atomic_int_init(&sky_portal.status, 0);
   retro_atomic_int_init(&sky_portal.active, 1);
   retro_atomic_int_init(&sky_portal.counter, 0);
   sky_portal.started = hid_portal_init(&sky_portal.portal, sky_run, NULL);
}

void portal_sky_close(void)
{
   if (sky_portal.started)
      hid_portal_close(&sky_portal.portal);
}

void portal_sky_stop(void)
{
   if (sky_portal.started)
      hid_portal_free(&sky_portal.portal);
   sky_portal.started = false;
}

void portal_sky_submit(const unsigned char *buf, unsigned len)
{
   if (sky_portal.started && !hid_portal_submit(&sky_portal.portal, buf, len))
      hid_portal_log(sky_name, "command dropped, queue full", HID_PORTAL_SLOTS);
}

void portal_sky_read(unsigned char out[PORTAL_SKY_REPLY])
{
   uint32_t status;
   memset(out, 0, PORTAL_SKY_REPLY);
   if (sky_portal.started && hid_portal_try_read(&sky_portal.portal, out))
      return;
   status = (uint32_t)retro_atomic_load_acquire_int(&sky_portal.status);
   out[0] = 0x53;
   out[1] = (unsigned char)status;
   out[2] = (unsigned char)(status >> 8);
   out[3] = (unsigned char)(status >> 16);
   out[4] = (unsigned char)(status >> 24);
   out[5] = (unsigned char)retro_atomic_fetch_add_int(&sky_portal.counter, 1);
   out[6] = retro_atomic_load_acquire_int(&sky_portal.active) ? 0x01 : 0x00;
}
