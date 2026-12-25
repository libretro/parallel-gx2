#include <string.h>

#include "portal_dimensions.h"

#define DIM_ROTL(x, n) (((x) << (n)) | ((x) >> (32 - (n))))
#define DIM_DELTA 0x9E3779B9u
#define DIM_SUM 0xC6EF3720u /* 32 deltas */

static const char dim_name[] = "Dimensions toypad";

/* the pad's command key as four little-endian words */
static const uint32_t dim_key[4] = {
   0xB0F6FE55u, 0x410BBF62u, 0xB47CB3C9u, 0x7B293E97u };

static uint32_t dim_le32(const unsigned char *p)
{
   return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16)
      | ((uint32_t)p[3] << 24);
}

static void dim_put_le32(unsigned char *p, uint32_t v)
{
   p[0] = (unsigned char)v;
   p[1] = (unsigned char)(v >> 8);
   p[2] = (unsigned char)(v >> 16);
   p[3] = (unsigned char)(v >> 24);
}

static void dim_decrypt(const unsigned char in[8], unsigned char out[8])
{
   uint32_t one = dim_le32(in);
   uint32_t two = dim_le32(in + 4);
   uint32_t sum = DIM_SUM;
   int i;
   for (i = 0; i < 32; i++)
   {
      two -= ((one << 4) + dim_key[2]) ^ (one + sum) ^ ((one >> 5) + dim_key[3]);
      one -= ((two << 4) + dim_key[0]) ^ (two + sum) ^ ((two >> 5) + dim_key[1]);
      sum -= DIM_DELTA;
   }
   dim_put_le32(out, one);
   dim_put_le32(out + 4, two);
}

static void dim_encrypt(const unsigned char in[8], unsigned char out[8])
{
   uint32_t one = dim_le32(in);
   uint32_t two = dim_le32(in + 4);
   uint32_t sum = 0;
   int i;
   for (i = 0; i < 32; i++)
   {
      sum += DIM_DELTA;
      one += ((two << 4) + dim_key[0]) ^ (two + sum) ^ ((two >> 5) + dim_key[1]);
      two += ((one << 4) + dim_key[2]) ^ (one + sum) ^ ((one >> 5) + dim_key[3]);
   }
   dim_put_le32(out, one);
   dim_put_le32(out + 4, two);
}

static uint32_t dim_next(portal_dim_state_t *s)
{
   const uint32_t e = s->rng[0] - DIM_ROTL(s->rng[1], 21);
   s->rng[0] = s->rng[1] ^ DIM_ROTL(s->rng[2], 19);
   s->rng[1] = s->rng[2] + DIM_ROTL(s->rng[3], 6);
   s->rng[2] = s->rng[3] + e;
   s->rng[3] = e + s->rng[0];
   return s->rng[3];
}

/* an enciphered 8-byte answer after the header, and its checksum */
static void dim_answer(unsigned char *reply, unsigned char len,
      unsigned char seq, unsigned at, const unsigned char plain[8])
{
   reply[0] = 0x55;
   reply[1] = len;
   reply[2] = seq;
   dim_encrypt(plain, reply + at);
   reply[at + 8] = hid_portal_checksum(reply, at + 8);
}

void portal_dim_reset(portal_dim_state_t *s)
{
   unsigned i;
   memset(s, 0, sizeof(*s));
   for (i = 0; i < PORTAL_DIM_FIGURES; i++)
   {
      s->figures[i].index = 255;
      s->figures[i].pad = 255;
   }
}

void portal_dim_command(portal_dim_state_t *s, const unsigned char *cmd,
      unsigned len, unsigned char reply[PORTAL_DIM_REPLY])
{
   static const unsigned char wake[] = {
      0x55, 0x0e, 0x01, 0x28, 0x63, 0x29, 0x20, 0x4c, 0x45, 0x47,
      0x4f, 0x20, 0x32, 0x30, 0x31, 0x34, 0x46 };
   unsigned char buf[PORTAL_DIM_REPLY];
   unsigned char value[8];
   unsigned char plain[8];
   unsigned char seq;
   unsigned char fi;
   unsigned i;

   memset(buf, 0, sizeof(buf));
   memcpy(buf, cmd, len < sizeof(buf) ? len : sizeof(buf));
   memset(reply, 0, PORTAL_DIM_REPLY);
   seq = buf[3];

   switch (buf[2])
   {
      case 0xB0: /* wake */
         memcpy(reply, wake, sizeof(wake));
         break;
      case 0xB1: /* seed: the generator's, and a confirmation sent back */
         dim_decrypt(buf + 4, value);
         {
            const uint32_t seed = dim_le32(value);
            s->rng[0] = 0xF1EA5EEDu;
            s->rng[1] = seed;
            s->rng[2] = seed;
            s->rng[3] = seed;
            for (i = 0; i < 42; i++)
               dim_next(s);
         }
         memcpy(plain, value + 4, 4);
         memset(plain + 4, 0, 4);
         dim_answer(reply, 0x09, seq, 3, plain);
         break;
      case 0xB3: /* challenge: the generator's next, and the confirmation */
         dim_decrypt(buf + 4, value);
         dim_put_le32(plain, dim_next(s));
         memcpy(plain + 4, value, 4);
         dim_answer(reply, 0x09, seq, 3, plain);
         break;
      case 0xC0: /* colour, the pad's colour, fade, flash, fade random, */
      case 0xC1: /* fade all, flash all and colour all: acknowledged */
      case 0xC2:
      case 0xC3:
      case 0xC4:
      case 0xC6:
      case 0xC7:
      case 0xC8:
         reply[0] = 0x55;
         reply[1] = 0x01;
         reply[2] = seq;
         reply[3] = hid_portal_checksum(reply, 3);
         break;
      case 0xD2: /* four pages read from the figure at buf[4], from 1 */
         reply[0] = 0x55;
         reply[1] = 0x12;
         reply[2] = seq;
         fi = (unsigned char)(buf[4] - 1);
         if (fi < PORTAL_DIM_FIGURES && s->figures[fi].index != 255
               && 4u * buf[5] < PORTAL_DIM_PAGES * 4 - 16)
            memcpy(reply + 4, s->figures[fi].data + 4 * buf[5], 16);
         reply[20] = hid_portal_checksum(reply, 20);
         break;
      case 0xD3: /* a page written; page 36 holds the figure's id */
         reply[0] = 0x55;
         reply[1] = 0x02;
         reply[2] = seq;
         fi = (unsigned char)(buf[4] - 1);
         if (fi < PORTAL_DIM_FIGURES && s->figures[fi].index != 255
               && buf[5] < PORTAL_DIM_PAGES)
         {
            if (buf[5] == 36)
               s->figures[fi].id = dim_le32(buf + 6);
            memcpy(s->figures[fi].data + 4 * buf[5], buf + 6, 4);
         }
         reply[4] = hid_portal_checksum(reply, 4);
         break;
      case 0xD4: /* a figure's model: its id, and the confirmation */
         dim_decrypt(buf + 4, value);
         memset(plain, 0, sizeof(plain));
         fi = (unsigned char)(value[0] - 1);
         if (fi < PORTAL_DIM_FIGURES)
         {
            dim_put_le32(plain, s->figures[fi].id);
            memcpy(plain + 4, value + 4, 4);
         }
         reply[3] = 0x00;
         dim_answer(reply, 0x0a, seq, 4, plain);
         break;
      case 0xD0: /* tag list, password, active, LED query */
      case 0xE1:
      case 0xE5:
      case 0xFF:
         hid_portal_log(dim_name, "unimplemented command", buf[2]);
         break;
      default:
         hid_portal_log(dim_name, "unknown command", buf[2]);
         break;
   }
}

static struct
{
   hid_portal_t portal;
   portal_dim_state_t state;
   bool started;
} dim_pad;

static void dim_run(void *ctx, const unsigned char *cmd, unsigned len)
{
   unsigned char report[HID_PORTAL_REPORT];
   (void)ctx;
   memset(report, 0, sizeof(report));
   portal_dim_command(&dim_pad.state, cmd, len, report);
   hid_portal_report(&dim_pad.portal, report);
}

void portal_dim_start(void)
{
   portal_dim_stop();
   portal_dim_reset(&dim_pad.state);
   dim_pad.started = hid_portal_init(&dim_pad.portal, dim_run, NULL);
}

void portal_dim_close(void)
{
   if (dim_pad.started)
      hid_portal_close(&dim_pad.portal);
}

void portal_dim_stop(void)
{
   if (dim_pad.started)
      hid_portal_free(&dim_pad.portal);
   dim_pad.started = false;
}

void portal_dim_submit(const unsigned char *buf, unsigned len)
{
   if (dim_pad.started && !hid_portal_submit(&dim_pad.portal, buf, len))
      hid_portal_log(dim_name, "command dropped, queue full", HID_PORTAL_SLOTS);
}

/* the pad answers an interrupt read only once it has something to say */
bool portal_dim_read(unsigned char out[PORTAL_DIM_REPLY])
{
   unsigned char report[HID_PORTAL_REPORT];
   if (!dim_pad.started || !hid_portal_read(&dim_pad.portal, report))
      return false;
   memcpy(out, report, PORTAL_DIM_REPLY);
   return true;
}
