/* AX frame work in C89 (ax_frame.h) */

#include <string.h>
#include <retro_inline.h>
#include <retro_endianness.h>
#if defined(__SSE__) || defined(_M_X64) || (defined(_M_IX86_FP) && _M_IX86_FP >= 1)
#include <xmmintrin.h>
#define AXF_SSE 1
#endif

#include "ax_frame.h"

/* AXVPB */
#define P_STATE 0x04
#define P_SYNC  0x28

#define SYNC_SRCFILTER  0x1u
#define SYNC_MIXMASK    0x2u
#define SYNC_STATE      0x4u
#define SYNC_TYPE       0x8u
#define SYNC_MIX        0x10u
#define SYNC_ITD40      0x40u
#define SYNC_VE         0x100u
#define SYNC_VEDELTA    0x200u
#define SYNC_OFFSETS    0x400u
#define SYNC_LOOPFLAG   0x800u
#define SYNC_LOOPOFFSET 0x1000u
#define SYNC_ENDOFFSET  0x2000u
#define SYNC_CUROFFSET  0x4000u
#define SYNC_ADPCM      0x8000u
#define SYNC_SRCDATA    0x10000u
#define SYNC_SRCRATIO   0x20000u
#define SYNC_ADPCMLOOP  0x40000u
#define SYNC_LPFDATA    0x80000u
#define SYNC_LPFCOEF    0x100000u
#define SYNC_BQDATA     0x200000u
#define SYNC_BQCOEF     0x400000u
#define SYNC_RMTON      0x800000u

static INLINE uint32_t rd16(const uint8_t *p)
{
   uint16_t x;
   memcpy(&x, p, 2);
   return retro_be_to_cpu16(x);
}

static INLINE uint32_t rd32(const uint8_t *p)
{
   uint32_t x;
   memcpy(&x, p, 4);
   return retro_be_to_cpu32(x);
}

static INLINE void wr32(uint8_t *p, uint32_t v)
{
   uint32_t x = retro_cpu_to_be32(v);
   memcpy(p, &x, 4);
}

static INLINE int32_t ld_s(const uint32_t *p)
{
   return (int32_t)retro_be_to_cpu32(*p);
}

static INLINE void st_s(uint32_t *p, int32_t v)
{
   *p = retro_cpu_to_be32((uint32_t)v);
}

/* as x86 truncates a float: past 32 bits or not a number is INT32_MIN */
static INLINE int32_t f2i(float x)
{
#ifdef AXF_SSE
   return _mm_cvtt_ss2si(_mm_set_ss(x));
#else
   if (x >= -2147483648.0f && x < 2147483648.0f)
      return (int32_t)x;
   return -2147483647 - 1;
#endif
}

/* the shadow's field from the voice, or the voice's from the shadow */
#define TAKE(to, from, at, n) memcpy((to) + (at), (from) + (at), (n))

void axf_sync_voice(uint8_t *vpb, uint8_t *in, uint8_t *sh,
      int protected_voice)
{
   uint32_t sync = rd32(vpb + P_SYNC);

   /* the next voice, mixer select and state the mixer keeps */
   TAKE(sh, in, 0x000, 4);
   TAKE(sh, in, 0x00C, 2);
   TAKE(sh, in, 0x2A2, 2);
   TAKE(sh, in, 0x296, 10);
   /* what the mixer moved on, where the game has set none since */
   if (!(sync & SYNC_STATE))
   {
      wr32(vpb + P_STATE, rd16(sh + 0x16A));
      TAKE(in, sh, 0x16A, 2);
   }
   if (!(sync & (SYNC_CUROFFSET | SYNC_OFFSETS)))
      TAKE(in, sh, 0x18C, 4);
   if (!(sync & SYNC_VE))
      TAKE(in, sh, 0x17A, 2);
   if (!(sync & SYNC_ADPCM))
      TAKE(in, sh, 0x190, 0x28);
   if (!(sync & SYNC_SRCDATA))
      TAKE(in, sh, 0x1BC, 10);
   if (protected_voice)
      return;

   /* what the game set */
   if (sync & SYNC_SRCFILTER)
      TAKE(sh, in, 0x008, 4);
   if (sync & SYNC_MIXMASK)
   {
      TAKE(sh, in, 0x010, 8);
      TAKE(sh, in, 0x018, 0x10);
      TAKE(sh, in, 0x14A, 0x20);
   }
   if (sync & SYNC_MIX)
   {
      TAKE(sh, in, 0x028, 0x60);
      TAKE(sh, in, 0x088, 0x80);
      TAKE(sh, in, 0x108, 0x40);
   }
   if (sync & SYNC_STATE)
      TAKE(sh, in, 0x16A, 2);
   if (sync & SYNC_TYPE)
      TAKE(sh, in, 0x00E, 2);
   if (sync & SYNC_ITD40)
      TAKE(sh, in, 0x176, 4);
   /* the delta flag takes the delta alone, as the PPC code has it */
   if (sync & SYNC_VEDELTA)
      TAKE(sh, in, 0x17C, 2);
   else if (sync & SYNC_VE)
      TAKE(sh, in, 0x17A, 4);
   if (sync & SYNC_OFFSETS)
      TAKE(sh, in, 0x17E, 0x12);
   else
   {
      if (sync & SYNC_LOOPFLAG)
         TAKE(sh, in, 0x17E, 2);
      if (sync & SYNC_LOOPOFFSET)
         TAKE(sh, in, 0x184, 4);
      if (sync & SYNC_ENDOFFSET)
         TAKE(sh, in, 0x188, 4);
      if (sync & SYNC_CUROFFSET)
         TAKE(sh, in, 0x18C, 4);
   }
   if (sync & SYNC_ADPCM)
      TAKE(sh, in, 0x190, 0x24);
   if (sync & SYNC_SRCDATA)
      TAKE(sh, in, 0x1B8, 14);
   else if (sync & SYNC_SRCRATIO)
      TAKE(sh, in, 0x1B8, 4);
   if (sync & SYNC_ADPCMLOOP)
      TAKE(sh, in, 0x1C6, 6);
   if (sync & SYNC_LPFCOEF)
      TAKE(sh, in, 0x1D0, 4);
   else if (sync & SYNC_LPFDATA)
      TAKE(sh, in, 0x1CC, 8);
   if (sync & SYNC_BQCOEF)
      TAKE(sh, in, 0x1DE, 10);
   else if (sync & SYNC_BQDATA)
      TAKE(sh, in, 0x1D4, 0x14);
   if (sync & SYNC_RMTON)
      TAKE(sh, in, 0x148, 2);
}

void axf_transfer(const uint32_t *in_be, uint32_t *out_be, int32_t count,
      int shift)
{
   int32_t i;
   if (!shift)
   {
      memmove(out_be, in_be, (size_t)count * sizeof(*out_be));
      return;
   }
   for (i = 0; i < count; i++)
      st_s(out_be + i, ld_s(in_be + i) >> 8);
}

int32_t axf_upsample(const uint32_t *in_be, uint32_t *out_be,
      int32_t *history, int32_t count, int shift, int channels)
{
   int sh = shift ? 8 : 0;
   int c;
   for (c = 0; c < channels; c++)
   {
      float prev = (float)history[c];
      int32_t i;
      for (i = 0; i < count; i += 2)
      {
         float s0 = (float)ld_s(in_be);
         float s1 = (float)ld_s(in_be + 1);
         in_be += 2;
         st_s(out_be,     f2i(prev * 0.66666669f + s0 * 0.33333331f) >> sh);
         st_s(out_be + 1, f2i(s0) >> sh);
         st_s(out_be + 2, f2i(s1 * 0.66666669f + s0 * 0.33333331f) >> sh);
         out_be += 3;
         prev    = s1;
      }
      history[c] = f2i(prev);
   }
   return (count / 2) * 3;
}

/* the table: entries of TV, DRC and remote, each channels in, out, matrix */
#define ENTRY(t, i, dev) ((t) + (i) * 36 + (dev) * 12)

static int32_t remix_valid(int32_t device, uint32_t in, uint32_t out)
{
   /* Watch Dogs asks for 4 TV channels out */
   if (device == 0)
   {
      if (in > 6)
         return -7;
      if (out != 1 && out != 2 && out != 6)
         return -8;
      return 0;
   }
   if (device == 1)
   {
      if (in > 4)
         return -7;
      if (out != 1 && out != 2 && out != 4)
         return -8;
      return 0;
   }
   return -1;
}

int32_t axf_remix_set(uint8_t *table, int32_t device, uint32_t in,
      uint32_t out, uint32_t matrix)
{
   int i;
   int32_t r = remix_valid(device, in, out);
   if (r)
      return r;
   /* the entry for the channels, else the first free one */
   for (i = 0; i < AXF_REMIX_ENTRIES; i++)
   {
      uint8_t *e = ENTRY(table, i, device);
      if (rd32(e) == in && rd32(e + 4) == out)
      {
         wr32(e + 8, matrix);
         return 0;
      }
   }
   for (i = 0; i < AXF_REMIX_ENTRIES; i++)
   {
      uint8_t *e = ENTRY(table, i, device);
      if (rd32(e) == 0 && rd32(e + 4) == 0)
      {
         wr32(e, in);
         wr32(e + 4, out);
         wr32(e + 8, matrix);
         return 0;
      }
   }
   return -9;
}

int32_t axf_remix_get(const uint8_t *table, int32_t device, uint32_t in,
      uint32_t out, uint32_t *matrix)
{
   int i;
   int32_t r = remix_valid(device, in, out);
   if (r)
      return r;
   for (i = 0; i < AXF_REMIX_ENTRIES; i++)
   {
      const uint8_t *e = ENTRY(table, i, device);
      if (rd32(e) == in && rd32(e + 4) == out)
      {
         *matrix = rd32(e + 8);
         return 0;
      }
   }
   return -10;
}

uint32_t axf_remix_find(const uint8_t *table, int32_t device, uint32_t in,
      uint32_t out)
{
   int i;
   if (device < 0 || device > 2)
      return 0;
   for (i = 0; i < AXF_REMIX_ENTRIES; i++)
   {
      const uint8_t *e = ENTRY(table, i, device);
      if (rd32(e) == in && rd32(e + 4) == out && rd32(e + 8) != 0)
         return rd32(e + 8);
   }
   return 0;
}

void axf_remix(uint32_t *samples_be, const uint32_t *matrix_be, int32_t in,
      int32_t out, int32_t count)
{
   float mtx[36];
   int32_t i, j, k;
   /* six channels at most either way */
   if (in < 0 || in > 6 || out < 0 || out > 6)
      return;
   for (j = 0; j < in * out; j++)
   {
      uint32_t b = retro_be_to_cpu32(matrix_be[j]);
      memcpy(&mtx[j], &b, 4);
   }
   for (i = 0; i < count; i++)
   {
      float x[6];
      uint32_t y[6];
      for (k = 0; k < in; k++)
         x[k] = (float)ld_s(samples_be + k * count + i);
      for (j = 0; j < out; j++)
      {
         /* the sum wraps */
         uint32_t s = 0;
         for (k = 0; k < in; k++)
            s += (uint32_t)f2i(x[k] * mtx[j * in + k]);
         y[j] = s;
      }
      for (j = 0; j < out; j++)
         samples_be[j * count + i] = retro_cpu_to_be32(y[j]);
   }
}
