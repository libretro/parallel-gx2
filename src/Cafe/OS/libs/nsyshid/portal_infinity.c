#include <string.h>

#include "portal_infinity.h"

#define INF_ROTL(x, n) (((x) << (n)) | ((x) >> (32 - (n))))

static const char inf_name[] = "Infinity base";

static uint32_t inf_next(portal_inf_state_t *s)
{
   uint32_t a = s->rng[0];
   uint32_t b = s->rng[1];
   uint32_t c = s->rng[2];
   uint32_t ret = INF_ROTL(s->rng[1], 27);
   const uint32_t temp = a - ret;
   b ^= INF_ROTL(c, 17);
   a = s->rng[3];
   c += a;
   ret = b + temp;
   a += temp;
   s->rng[2] = a;
   s->rng[0] = b;
   s->rng[1] = c;
   s->rng[3] = ret;
   return ret;
}

/* the bits of the 64 the mask picks, from the low end up */
#define INF_MASK_HI 0x8E55AA1Bu
#define INF_MASK_LO 0x3999E8AAu

static uint32_t inf_descramble(uint64_t num)
{
   uint64_t mask = ((uint64_t)INF_MASK_HI << 32) | INF_MASK_LO;
   uint32_t ret = 0;
   int i;
   for (i = 0; i < 64; i++)
   {
      if (mask >> 63)
         ret = (ret << 1) | (uint32_t)(num & 1);
      num >>= 1;
      mask <<= 1;
   }
   return ret;
}

static uint64_t inf_scramble(uint32_t num, uint32_t garbage)
{
   uint64_t mask = ((uint64_t)INF_MASK_HI << 32) | INF_MASK_LO;
   uint64_t ret = 0;
   int i;
   for (i = 0; i < 64; i++)
   {
      ret <<= 1;
      if (mask & 1)
      {
         ret |= num & 1;
         num >>= 1;
      }
      else
      {
         ret |= garbage & 1;
         garbage >>= 1;
      }
      mask >>= 1;
   }
   return ret;
}

static void inf_seed(portal_inf_state_t *s, uint32_t seed)
{
   int i;
   s->rng[0] = 0xF1EA5EEDu;
   s->rng[1] = seed;
   s->rng[2] = seed;
   s->rng[3] = seed;
   for (i = 0; i < 23; i++)
      inf_next(s);
}

static void inf_blank(unsigned char *reply, unsigned char seq)
{
   reply[0] = 0xaa;
   reply[1] = 0x01;
   reply[2] = seq;
   reply[3] = hid_portal_checksum(reply, 3);
}

static portal_inf_figure_t *inf_by_order(portal_inf_state_t *s,
      unsigned char order)
{
   unsigned i;
   for (i = 0; i < PORTAL_INF_FIGURES; i++)
      if (s->figures[i].order == order)
         return &s->figures[i];
   return &s->figures[0];
}

void portal_inf_reset(portal_inf_state_t *s)
{
   unsigned i;
   memset(s, 0, sizeof(*s));
   for (i = 0; i < PORTAL_INF_FIGURES; i++)
      s->figures[i].order = 255;
}

void portal_inf_command(portal_inf_state_t *s, const unsigned char *cmd,
      unsigned len, unsigned char reply[PORTAL_INF_REPLY])
{
   static const unsigned char wake[] = {
      0xaa, 0x15, 0x00, 0x00, 0x0f, 0x01, 0x00, 0x03,
      0x02, 0x09, 0x09, 0x43, 0x20, 0x32, 0x62, 0x36,
      0x36, 0x4b, 0x34, 0x99, 0x67, 0x31, 0x93, 0x8c };
   unsigned char buf[HID_PORTAL_REPORT];
   unsigned char seq;
   portal_inf_figure_t *fig;
   unsigned block;
   unsigned i;

   memset(buf, 0, sizeof(buf));
   memcpy(buf, cmd, len < sizeof(buf) ? len : sizeof(buf));
   memset(reply, 0, PORTAL_INF_REPLY);
   seq = buf[3];

   switch (buf[2])
   {
      case 0x80:
         memcpy(reply, wake, sizeof(wake));
         break;
      case 0x81: /* the challenge: seeds the generator */
         {
            uint64_t v = 0;
            for (i = 4; i < 12; i++)
               v = (v << 8) | buf[i];
            inf_seed(s, inf_descramble(v));
            inf_blank(reply, seq);
         }
         break;
      case 0x83: /* the challenge's answer */
         {
            const uint64_t v = inf_scramble(inf_next(s), 0);
            reply[0] = 0xAA;
            reply[1] = 0x09;
            reply[2] = seq;
            for (i = 0; i < 8; i++)
               reply[3 + i] = (unsigned char)(v >> (56 - 8 * i));
            reply[11] = hid_portal_checksum(reply, 11);
         }
         break;
      case 0x90: /* colours */
      case 0x92:
      case 0x93:
      case 0x95:
      case 0x96:
      case 0xB5: /* status */
         inf_blank(reply, seq);
         break;
      case 0xA1: /* the figures present */
         {
            unsigned x = 3;
            for (i = 0; i < PORTAL_INF_FIGURES; i++)
            {
               const unsigned slot = i == 0 ? 0x10 : i < 4 ? 0x20 : 0x30;
               if (s->figures[i].present)
               {
                  reply[x] = (unsigned char)(slot + s->figures[i].order);
                  reply[x + 1] = 0x09;
                  x += 2;
               }
            }
            reply[0] = 0xaa;
            reply[1] = (unsigned char)(x - 2);
            reply[2] = seq;
            reply[x] = hid_portal_checksum(reply, x);
         }
         break;
      case 0xA2: /* a block read */
         fig = inf_by_order(s, buf[4]);
         block = buf[5] == 0 ? 1 : (unsigned char)(buf[5] * 4u);
         reply[0] = 0xaa;
         reply[1] = 0x12;
         reply[2] = seq;
         if (fig->present && block < 20)
            memcpy(reply + 4, fig->data + 16 * block, 16);
         reply[20] = hid_portal_checksum(reply, 20);
         break;
      case 0xA3: /* a block written */
         fig = inf_by_order(s, buf[4]);
         block = buf[5] == 0 ? 1 : (unsigned char)(buf[5] * 4u);
         reply[0] = 0xaa;
         reply[1] = 0x02;
         reply[2] = seq;
         if (fig->present && block < 20)
            memcpy(fig->data + 16 * block, buf + 7, 16);
         reply[4] = hid_portal_checksum(reply, 4);
         break;
      case 0xB4: /* a figure's id */
         fig = inf_by_order(s, buf[4]);
         reply[0] = 0xaa;
         reply[1] = 0x09;
         reply[2] = seq;
         if (fig->present)
            memcpy(reply + 4, fig->data, 7);
         reply[11] = hid_portal_checksum(reply, 11);
         break;
      default:
         hid_portal_log(inf_name, "unknown command", buf[2]);
         break;
   }
}

static struct
{
   hid_portal_t portal;
   portal_inf_state_t state;
   bool started;
} inf_base;

static void inf_run(void *ctx, const unsigned char *cmd, unsigned len)
{
   unsigned char report[HID_PORTAL_REPORT];
   (void)ctx;
   memset(report, 0, sizeof(report));
   portal_inf_command(&inf_base.state, cmd, len, report);
   hid_portal_report(&inf_base.portal, report);
}

void portal_inf_start(void)
{
   /* a title loaded again without its unload in between */
   portal_inf_stop();
   portal_inf_reset(&inf_base.state);
   inf_base.started = hid_portal_init(&inf_base.portal, inf_run, NULL);
}

void portal_inf_close(void)
{
   if (inf_base.started)
      hid_portal_close(&inf_base.portal);
}

void portal_inf_stop(void)
{
   if (inf_base.started)
      hid_portal_free(&inf_base.portal);
   inf_base.started = false;
}

void portal_inf_submit(const unsigned char *buf, unsigned len)
{
   if (inf_base.started && !hid_portal_submit(&inf_base.portal, buf, len))
      hid_portal_log(inf_name, "command dropped, queue full", HID_PORTAL_SLOTS);
}

/* the base answers an interrupt read only once it has something to say */
bool portal_inf_read(unsigned char out[PORTAL_INF_REPLY])
{
   unsigned char report[HID_PORTAL_REPORT];
   if (!inf_base.started || !hid_portal_read(&inf_base.portal, report))
      return false;
   memcpy(out, report, PORTAL_INF_REPLY);
   return true;
}
