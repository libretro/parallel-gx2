/* AX voice mixing in C89 (ax_dsp.h) */

#include <string.h>
#include <retro_inline.h>
#include <retro_endianness.h>
#if defined(__SSE__) || defined(_M_X64) || (defined(_M_IX86_FP) && _M_IX86_FP >= 1)
#include <xmmintrin.h>
#define AXD_SSE 1
#endif

#include "ax_dsp.h"

/* AXVPBInternal_t */
#define V_SRC_MODE    0x008
#define V_MASK_TV     0x010
#define V_MASK_DRC    0x018
#define V_MIX_TV      0x028
#define V_MIX_DRC     0x088
#define V_STATE       0x16A
#define V_VE_VOLUME   0x17A
#define V_VE_DELTA    0x17C
#define V_LOOP_FLAG   0x17E
#define V_FORMAT      0x180
#define V_PTR_EXT     0x182
#define V_LOOP_OFF    0x184
#define V_END_OFF     0x188
#define V_CUR_OFF     0x18C
#define V_COEF        0x190
#define V_SCALE       0x1B2
#define V_YN1         0x1B4
#define V_YN2         0x1B6
#define V_RATIO       0x1B8
#define V_FRAC        0x1BC
#define V_HIST        0x1BE
#define V_LOOP_SCALE  0x1C6
#define V_LPF         0x1CC
#define V_BQ          0x1D4
#define V_MIX_VOL     0x1E8
/* AXVPB */
#define P_LOOP_OFF    0x38
#define P_END_OFF     0x3C
#define P_SAMPLES     0x44

#define FMT_ADPCM 0x00
#define FMT_PCM16 0x0A
#define FMT_PCM8  0x19

#define MODE_TAP    0
#define MODE_LINEAR 1
#define MODE_NONE   2

/* ADPCM samples the sample rate converter decodes ahead, at most */
#define ADPCM_AHEAD 4096

/* big-endian fields, at any alignment */
static INLINE uint32_t rd16(const uint8_t *p)
{
   uint16_t x;
   memcpy(&x, p, 2);
   return retro_be_to_cpu16(x);
}

static INLINE int32_t rds16(const uint8_t *p)
{
   return (int16_t)rd16(p);
}

static INLINE uint32_t rd32(const uint8_t *p)
{
   uint32_t x;
   memcpy(&x, p, 4);
   return retro_be_to_cpu32(x);
}

static INLINE void wr16(uint8_t *p, uint32_t v)
{
   uint16_t x = retro_cpu_to_be16((uint16_t)v);
   memcpy(p, &x, 2);
}

static INLINE void wr32(uint8_t *p, uint32_t v)
{
   uint32_t x = retro_cpu_to_be32(v);
   memcpy(p, &x, 4);
}

/* a big-endian word of the host's memory */
static INLINE uint32_t ld_be(const uint32_t *p)
{
   return rd32((const uint8_t*)p);
}

static INLINE void st_be(uint32_t *p, uint32_t v)
{
   wr32((uint8_t*)p, v);
}

/* as x86 truncates a float: past 32 bits or not a number is INT32_MIN */
static INLINE int32_t f2i(float x)
{
#ifdef AXD_SSE
   return _mm_cvtt_ss2si(_mm_set_ss(x));
#else
   if (x >= -2147483648.0f && x < 2147483648.0f)
      return (int32_t)x;
   return -2147483647 - 1;
#endif
}

static INLINE int32_t s8(uint32_t v)
{
   return (int8_t)v;
}

/* a 32-bit sum that wraps */
static INLINE int32_t wrap(uint32_t v)
{
   return (v & 0x80000000u) ? -(int32_t)(~v) - 1 : (int32_t)v;
}

/* >> 1 of the nibble offset taken as signed */
static INLINE uint32_t half(uint32_t pos)
{
   return (pos >> 1) | (pos & 0x80000000u);
}

/* one ADPCM sample of a nibble (its byte's high bits); scale is the block's
 * 1 << shift, << 7 */
static INLINE int32_t adpcm_step(int32_t nib, uint32_t scale, int32_t a,
      int32_t b, int32_t *h0, int32_t *h1)
{
   /* the newest sample last, off the rest's path */
   int32_t v = wrap((uint32_t)nib * scale + (uint32_t)*h1 * (uint32_t)b
         + 0x400u + (uint32_t)*h0 * (uint32_t)a) >> 11;
   v   = v > 32767 ? 32767 : v;
   v   = v < -32768 ? -32768 : v;
   *h1 = *h0;
   *h0 = v;
   return v;
}

static INLINE int32_t nib_at(const uint8_t *base, uint32_t samples,
      uint32_t pos)
{
   uint32_t b = base[(uint32_t)(samples + half(pos))];
   return s8((b << ((pos & 1) * 4)) & 0xF0u);
}

/* How to Survive ends on nibble 0x40000, a header nibble the decoder never
 * reaches; a header nibble ends on the first sample after it */
static INLINE uint32_t fix_end(uint32_t off)
{
   return ((off & 0xF) <= 1) ? off + 2 : off;
}

#define ADPCM_COEFS(sc) \
   delta = 128u << ((sc) & 0xF); \
   ci    = ((sc) >> 4) & 7; \
   ca    = rds16(v + V_COEF + ci * 4); \
   cb    = rds16(v + V_COEF + ci * 4 + 2)

/* at the end: back to the loop, else the voice stops and the rest is 0 */
#define ADPCM_END() \
   if (rd16(v + V_LOOP_FLAG) != 0) \
   { \
      scale = (int32_t)rd16(v + V_LOOP_SCALE); \
      ADPCM_COEFS(scale); \
      pos = loop_off; \
   } \
   else \
   { \
      wr16(v + V_STATE, 0); \
      memset(w, 0, (size_t)(count - 1) * sizeof(*w)); \
      break; \
   }

/* the ADPCM decoder, T a sample as CONV makes it of the 16 bits */
#define ADPCM_READ(name, T, CONV) \
static void name(uint8_t *v, const uint8_t *vpb, const uint8_t *base,        \
      T *out, int32_t count)                                                 \
{                                                                            \
   uint32_t samples, loop_off, end_off, cur, pos, start;                     \
   int32_t scale, ci, ca, cb, h0, h1;                                        \
   uint32_t delta;                                                           \
   T *w = out;                                                               \
                                                                             \
   if (rd16(v + V_STATE) == 0)                                               \
   {                                                                         \
      memset(out, 0, (size_t)count * sizeof(*out));                          \
      return;                                                                \
   }                                                                         \
   samples  = rd32(vpb + P_SAMPLES);                                         \
   loop_off = rd32(vpb + P_LOOP_OFF);                                        \
   end_off  = fix_end(rd32(vpb + P_END_OFF));                                \
   cur      = rd32(v + V_CUR_OFF);                                           \
   scale    = (int32_t)rd16(v + V_SCALE);                                    \
   ADPCM_COEFS(scale);                                                       \
   h0       = rds16(v + V_YN1);                                              \
   h1       = rds16(v + V_YN2);                                              \
   pos      = loop_off + (cur - rd32(v + V_LOOP_OFF));                       \
   start    = pos;                                                           \
                                                                             \
   /* the rest of the block it is in */                                      \
   while (count && (pos & 0xF))                                              \
   {                                                                         \
      *w++ = CONV(adpcm_step(nib_at(base, samples, pos), delta, ca, cb,      \
            &h0, &h1));                                                      \
      if (pos == end_off)                                                    \
      {                                                                      \
         ADPCM_END();                                                        \
      }                                                                      \
      else                                                                   \
         pos++;                                                              \
      count--;                                                               \
   }                                                                         \
   /* whole blocks, where the end is not among them */                       \
   if (!(pos <= end_off && (uint64_t)pos + (uint64_t)(count * 16 / 14)       \
            >= (uint64_t)end_off))                                           \
   {                                                                         \
      while (count >= 14)                                                    \
      {                                                                      \
         const uint8_t *in = base + (uint32_t)(samples + half(pos));         \
         int i;                                                              \
         scale = in[0];                                                      \
         ADPCM_COEFS(scale);                                                 \
         for (i = 1; i < 8; i++)                                             \
         {                                                                   \
            uint32_t b = in[i];                                              \
            w[0] = CONV(adpcm_step(s8(b & 0xF0u), delta, ca, cb,             \
                  &h0, &h1));                                                \
            w[1] = CONV(adpcm_step(s8((b << 4) & 0xF0u), delta, ca, cb,      \
                  &h0, &h1));                                                \
            w += 2;                                                          \
         }                                                                   \
         pos   += 16;                                                        \
         count -= 14;                                                        \
      }                                                                      \
   }                                                                         \
   while (count)                                                             \
   {                                                                         \
      if ((pos & 0xF) == 0)                                                  \
      {                                                                      \
         scale = base[(uint32_t)(samples + half(pos))];                      \
         ADPCM_COEFS(scale);                                                 \
         pos += 2;                                                           \
      }                                                                      \
      *w++ = CONV(adpcm_step(nib_at(base, samples, pos), delta, ca, cb,      \
            &h0, &h1));                                                      \
      if (pos == end_off)                                                    \
      {                                                                      \
         ADPCM_END();                                                        \
      }                                                                      \
      else                                                                   \
         pos++;                                                              \
      count--;                                                               \
   }                                                                         \
                                                                             \
   wr16(v + V_SCALE, (uint32_t)scale);                                       \
   wr16(v + V_YN1, (uint32_t)h0);                                            \
   wr16(v + V_YN2, (uint32_t)h1);                                            \
   wr32(v + V_CUR_OFF, cur + (pos - start));                                 \
}

#define TO_S16(x) ((int16_t)(x))
#define TO_FLOAT(x) ((float)((x) * 256))
ADPCM_READ(adpcm_read, int16_t, TO_S16)
ADPCM_READ(adpcm_read_float, float, TO_FLOAT)

/* the converter's history: the newest at hist[idx] */
static INLINE void hist_load(const uint8_t *v, int32_t *hist)
{
   hist[0] = rds16(v + V_HIST);
   hist[1] = rds16(v + V_HIST + 2);
   hist[2] = rds16(v + V_HIST + 4);
   hist[3] = rds16(v + V_HIST + 6);
}

static INLINE void hist_store(uint8_t *v, const int32_t *hist, int idx,
      uint32_t frac)
{
   wr16(v + V_FRAC, frac);
   wr16(v + V_HIST,     (uint32_t)hist[idx]);
   wr16(v + V_HIST + 2, (uint32_t)hist[(idx + 1) & 3]);
   wr16(v + V_HIST + 4, (uint32_t)hist[(idx + 2) & 3]);
   wr16(v + V_HIST + 6, (uint32_t)hist[(idx + 3) & 3]);
}

static INLINE float lerp(int32_t a, int32_t b, uint32_t frac)
{
   int32_t p0 = (a * (int32_t)(0x10000 - frac)) >> 7;
   int32_t p1 = (b * (int32_t)frac) >> 7;
   return (float)((p0 + p1) >> 1);
}

static int adpcm_linear(uint8_t *v, const uint8_t *vpb, const uint8_t *base,
      float *out, int32_t count)
{
   /* the history, oldest first, then the samples decoded ahead */
   int16_t buf[4 + ADPCM_AHEAD];
   uint32_t frac  = rd16(v + V_FRAC);
   uint32_t ratio = rd32(v + V_RATIO);
   uint64_t n     = ((uint64_t)frac + (uint64_t)ratio * (uint32_t)count) >> 16;
   int32_t i;
   uint32_t r     = 0;

   if (n >= ADPCM_AHEAD)
   {
      memset(out, 0, (size_t)count * sizeof(*out));
      return 1;
   }
   buf[0] = (int16_t)rds16(v + V_HIST + 2);
   buf[1] = (int16_t)rds16(v + V_HIST + 4);
   buf[2] = (int16_t)rds16(v + V_HIST + 6);
   buf[3] = (int16_t)rds16(v + V_HIST);
   adpcm_read(v, vpb, base, buf + 4, (int32_t)n);
   if (ratio == 0x10000 && frac == 0)
   {
      for (i = 0; i < count; i++)
         out[i] = (float)(buf[3 + i] * 256);
      r = (uint32_t)count;
   }
   else
   {
      /* ratio is below 2^28 here: frac + ratio never wraps */
      for (i = 0; i < count; i++)
      {
         frac  += ratio;
         r     += frac >> 16;
         frac  &= 0xFFFF;
         out[i] = lerp(buf[2 + r], buf[3 + r], frac);
      }
   }
   /* newest, then oldest on */
   wr16(v + V_FRAC, frac);
   wr16(v + V_HIST,     (uint32_t)buf[3 + r]);
   wr16(v + V_HIST + 2, (uint32_t)buf[r]);
   wr16(v + V_HIST + 4, (uint32_t)buf[1 + r]);
   wr16(v + V_HIST + 6, (uint32_t)buf[2 + r]);
   return 0;
}

/* a PCM voice's addresses: its offsets | the high extension's 512 MB */
#define PCM_ADDR(off, sh) (((off) << (sh)) | (ext << 29))

static void pcm8_linear(uint8_t *v, const uint8_t *base, float *out,
      int32_t count)
{
   int32_t hist[4];
   uint32_t frac  = rd16(v + V_FRAC);
   uint32_t ratio = rd32(v + V_RATIO);
   uint32_t ext   = rd16(v + V_PTR_EXT);
   uint32_t end   = PCM_ADDR(rd32(v + V_END_OFF), 0);
   uint32_t cur   = PCM_ADDR(rd32(v + V_CUR_OFF), 0);
   uint32_t loop  = PCM_ADDR(rd32(v + V_LOOP_OFF), 0);
   int32_t i;
   int idx        = 0;
   int playing    = rd16(v + V_STATE) != 0;

   hist_load(v, hist);
   for (i = 0; i < count; i++)
   {
      frac += ratio;
      while (frac >= 0x10000)
      {
         idx = (idx + 1) & 3;
         if (playing)
         {
            hist[idx] = s8(base[cur]) * 256;
            if (cur == end)
            {
               if (rd16(v + V_LOOP_FLAG))
                  cur = loop;
               else
               {
                  wr16(v + V_STATE, 0);
                  playing = 0;
               }
            }
            else
               cur++;
         }
         else
            hist[idx] = 0;
         frac -= 0x10000;
      }
      out[i] = lerp(hist[(idx + 3) & 3], hist[idx], frac);
   }
   hist_store(v, hist, idx, frac);
   wr32(v + V_CUR_OFF, cur & 0x1FFFFFFFu);
}

static void pcm8_none(uint8_t *v, const uint8_t *base, float *out,
      int32_t count)
{
   uint32_t ext  = rd16(v + V_PTR_EXT);
   uint32_t end  = PCM_ADDR(rd32(v + V_END_OFF), 0);
   uint32_t cur  = PCM_ADDR(rd32(v + V_CUR_OFF), 0);
   uint32_t loop = PCM_ADDR(rd32(v + V_LOOP_OFF), 0);
   int32_t i     = 0;

   if (rd16(v + V_STATE) == 0)
   {
      memset(out, 0, (size_t)count * sizeof(*out));
      return;
   }
   /* runs to the end, or to the frame's end */
   while (i < count)
   {
      int32_t k, run = count - i;
      int at_end     = 0;
      if (end >= cur && ((end - cur) >> 0) < (uint32_t)run)
      {
         run    = (int32_t)((end - cur) >> 0) + 1;
         at_end = 1;
      }
      for (k = 0; k < run; k++)
         out[i + k] = (float)(s8(base[cur + (uint32_t)k]) * 65536);
      i += run;
      if (!at_end)
      {
         cur += (uint32_t)run << 0;
         break;
      }
      if (rd16(v + V_LOOP_FLAG))
         cur = loop;
      else
      {
         /* the end sample too */
         cur = end;
         wr16(v + V_STATE, 0);
         memset(out + i - 1, 0, (size_t)(count - i + 1) * sizeof(*out));
         break;
      }
   }
   wr32(v + V_CUR_OFF, cur & 0x1FFFFFFFu);
}

static void pcm16_linear(uint8_t *v, const uint8_t *base, float *out,
      int32_t count)
{
   int32_t hist[4];
   uint32_t frac  = rd16(v + V_FRAC);
   uint32_t ratio = rd32(v + V_RATIO);
   uint32_t ext   = rd16(v + V_PTR_EXT);
   uint32_t end   = PCM_ADDR(rd32(v + V_END_OFF), 1);
   uint32_t cur   = PCM_ADDR(rd32(v + V_CUR_OFF), 1);
   uint32_t loop  = PCM_ADDR(rd32(v + V_LOOP_OFF), 1);
   int32_t i, s   = 0;
   int idx        = 0;
   int playing    = rd16(v + V_STATE) != 0;

   hist_load(v, hist);
   for (i = 0; i < count; i++)
   {
      frac += ratio;
      while (frac >= 0x10000)
      {
         /* the sample goes in the slot before the one it moves to */
         int prev = idx;
         idx      = (idx + 1) & 3;
         if (playing)
         {
            s = rds16(base + cur);
            if (cur == end)
            {
               if (rd16(v + V_LOOP_FLAG))
                  cur = loop;
               else
               {
                  wr16(v + V_STATE, 0);
                  playing = 0;
               }
            }
            else
               cur += 2;
         }
         hist[prev] = s;
         frac      -= 0x10000;
      }
      out[i] = lerp(hist[idx], hist[(idx + 1) & 3], frac);
   }
   hist_store(v, hist, idx, frac);
   wr32(v + V_CUR_OFF, (cur & 0x1FFFFFFFu) >> 1);
}

static void pcm16_none(uint8_t *v, const uint8_t *base, float *out,
      int32_t count)
{
   uint32_t ext  = rd16(v + V_PTR_EXT);
   uint32_t end  = PCM_ADDR(rd32(v + V_END_OFF), 1);
   uint32_t cur  = PCM_ADDR(rd32(v + V_CUR_OFF), 1);
   uint32_t loop = PCM_ADDR(rd32(v + V_LOOP_OFF), 1);
   int32_t i     = 0;

   if (rd16(v + V_STATE) == 0)
   {
      memset(out, 0, (size_t)count * sizeof(*out));
      return;
   }
   /* runs to the end, or to the frame's end */
   while (i < count)
   {
      int32_t k, run = count - i;
      int at_end     = 0;
      if (end >= cur && ((end - cur) >> 1) < (uint32_t)run)
      {
         run    = (int32_t)((end - cur) >> 1) + 1;
         at_end = 1;
      }
      for (k = 0; k < run; k++)
         out[i + k] = (float)(rds16(base + cur + ((uint32_t)k << 1)) * 256);
      i += run;
      if (!at_end)
      {
         cur += (uint32_t)run << 1;
         break;
      }
      if (rd16(v + V_LOOP_FLAG))
         cur = loop;
      else
      {
         /* the end sample too */
         cur = end;
         wr16(v + V_STATE, 0);
         memset(out + i - 1, 0, (size_t)(count - i + 1) * sizeof(*out));
         break;
      }
   }
   wr32(v + V_CUR_OFF, (cur & 0x1FFFFFFFu) >> 1);
}

int axd_decode(uint8_t *v, const uint8_t *vpb, uint8_t *base, float *out,
      int32_t count)
{
   uint32_t mode = rd16(v + V_SRC_MODE);
   uint32_t fmt  = rd16(v + V_FORMAT);
   if (count > AXD_SAMPLES_MAX)
      count = AXD_SAMPLES_MAX;
   if (count <= 0)
      return 0;
   /* the tap filter is the linear one for now */
   if (mode == MODE_TAP || mode == MODE_LINEAR)
   {
      if (fmt == FMT_ADPCM)
         return adpcm_linear(v, vpb, base, out, count);
      if (fmt == FMT_PCM16)
      {
         pcm16_linear(v, base, out, count);
         return 0;
      }
      if (fmt == FMT_PCM8)
      {
         pcm8_linear(v, base, out, count);
         return 0;
      }
   }
   else if (mode == MODE_NONE)
   {
      if (fmt == FMT_ADPCM)
      {
         adpcm_read_float(v, vpb, base, out, count);
         return 0;
      }
      if (fmt == FMT_PCM16)
      {
         pcm16_none(v, base, out, count);
         return 0;
      }
      if (fmt == FMT_PCM8)
      {
         pcm8_none(v, base, out, count);
         return 0;
      }
   }
   memset(out, 0, (size_t)count * sizeof(*out));
   return 0;
}

static INLINE float clamp_ve(float x)
{
   if (x > 8388352.0f)
      return 8388352.0f;
   if (x < -8388608.0f)
      return -8388608.0f;
   return x;
}

void axd_envelope(uint8_t *v, float *data, int32_t count, int sndcore2)
{
   uint32_t vol  = rd16(v + V_VE_VOLUME);
   int32_t delta = rds16(v + V_VE_DELTA);
   uint32_t last = (uint32_t)((int32_t)vol + delta * count) & 0xFFFFu;
   float scale, step;
   int32_t i;

   if (vol == 0x8000 && delta == 0)
      return;
   scale = (float)vol / 32768.0f;
   /* past 1.0 sndcore2 clamps to 16 bits << 8; the volume never wraps */
   if (!sndcore2 || (vol <= 0x8000 && last <= 0x8000))
   {
      if (delta == 0)
      {
         for (i = 0; i < count; i++)
            data[i] *= scale;
         return;
      }
      step = (float)delta / 32768.0f;
      for (i = 0; i < count; i++)
      {
         scale   += step;
         data[i] *= scale;
      }
   }
   else
   {
      if (delta == 0)
      {
         for (i = 0; i < count; i++)
            data[i] = clamp_ve(data[i] * scale);
         return;
      }
      step = (float)delta / 32768.0f;
      for (i = 0; i < count; i++)
      {
         scale  += step;
         data[i] = clamp_ve(data[i] * scale);
      }
   }
   wr16(v + V_VE_VOLUME, last);
}

/* as std::min then std::max have it: not a number is 32767 */
static INLINE float clamp_y(float y)
{
   y = (y < 32767.0f) ? y : 32767.0f;
   return (-32768.0f < y) ? y : -32768.0f;
}

void axd_biquad(uint8_t *v, float *data, int32_t count)
{
   uint8_t *q = v + V_BQ;
   float a1, a2, b0, b1, b2, xn1, xn2, yn1, yn2;
   int32_t i;

   if (rd16(q) == 0)
      return;
   xn1 = (float)rds16(q + 2);
   xn2 = (float)rds16(q + 4);
   yn1 = (float)rds16(q + 6);
   yn2 = (float)rds16(q + 8);
   b0  = (float)rds16(q + 10) / 16384.0f;
   b1  = (float)rds16(q + 12) / 16384.0f;
   b2  = (float)rds16(q + 14) / 16384.0f;
   a1  = (float)rds16(q + 16) / 16384.0f;
   a2  = (float)rds16(q + 18) / 16384.0f;
   if (rd16(q + 12) != 0)
   {
      for (i = 0; i < count; i++)
      {
         float x = data[i] / 256.0f;
         float y = b0 * x + b1 * xn1 + b2 * xn2 + a1 * yn1 + a2 * yn2;
         data[i] = y * 256.0f;
         y = clamp_y(y);
         yn2 = yn1;
         xn2 = xn1;
         yn1 = y;
         xn1 = x;
      }
   }
   else
   {
      /* b1 of 0, as BotW and Splatoon have it */
      for (i = 0; i < count; i++)
      {
         float x = data[i] / 256.0f;
         float y = b0 * x + b2 * xn2 + a1 * yn1 + a2 * yn2;
         data[i] = y * 256.0f;
         y = clamp_y(y);
         yn2 = yn1;
         xn2 = xn1;
         yn1 = y;
         xn1 = x;
      }
   }
   wr16(q + 2, (uint32_t)f2i(xn1));
   wr16(q + 4, (uint32_t)f2i(xn2));
   wr16(q + 6, (uint32_t)f2i(yn1));
   wr16(q + 8, (uint32_t)f2i(yn2));
}

void axd_lowpass(uint8_t *v, float *data, int32_t count)
{
   uint8_t *l = v + V_LPF;
   float a0, b0, prev;
   int32_t i;

   if (rd16(l) == 0)
      return;
   a0   = (float)rds16(l + 4) / 32767.0f;
   b0   = (float)rds16(l + 6) / 32767.0f;
   prev = (float)rds16(l + 2) * 256.0f / 32767.0f;
   for (i = 0; i < count; i++)
   {
      data[i] = a0 * data[i] - b0 * prev;
      prev    = data[i];
   }
   wr16(l + 2, (uint32_t)f2i(prev / 256.0f * 32767.0f));
}

/* one channel mix of a voice into a bus at its volume, moved by its delta
 * a sample; the volume it ends at back in the mix */
static void merge_into(const float *in, float *out, int32_t count,
      uint8_t *mix)
{
   int32_t d = rds16(mix + 2);
   float vol = (float)rd16(mix) / (float)0x8000;
   int32_t i;
   if (d != 0)
   {
      float delta = (float)d / (float)0x8000;
      for (i = 0; i < count; i++)
      {
         vol    += delta;
         out[i] += in[i] * vol;
      }
   }
   else
      for (i = 0; i < count; i++)
         out[i] += in[i] * vol;
   wr16(mix, (uint32_t)f2i(vol * 32768.0f));
}

void axd_mix_buses(uint8_t *v, const float *data, int32_t count,
      int32_t per_frame, float *tv, float *drc)
{
   int bus, ch;
   for (bus = 0; bus < AXD_BUSES; bus++)
   {
      uint32_t mask = rd16(v + V_MASK_TV + bus * 2);
      for (ch = 0; ch < AXD_TV_CHANNELS; ch++)
      {
         uint8_t *vol = v + V_MIX_VOL + (bus * AXD_TV_CHANNELS + ch) * 2;
         uint8_t *mix = v + V_MIX_TV + (ch * 4 + bus) * 4;
         if (((mask >> (ch * 2)) & 3) == 0)
         {
            vol[0] = vol[1] = 0;
            continue;
         }
         merge_into(data, tv + (bus * AXD_TV_CHANNELS + ch) * per_frame,
               count, mix);
         vol[0] = mix[0];
         vol[1] = mix[1];
      }
   }
   for (bus = 0; bus < AXD_BUSES; bus++)
   {
      uint32_t mask = rd16(v + V_MASK_DRC + bus * 2);
      for (ch = 0; ch < AXD_DRC_CHANNELS; ch++)
      {
         if (((mask >> (ch * 2)) & 3) == 0)
            continue;
         merge_into(data, drc + (bus * AXD_DRC_CHANNELS + ch) * per_frame,
               count, v + V_MIX_DRC + (ch * 4 + bus) * 4);
      }
   }
   /* DRC1 and the remotes are not mixed */
}

int axd_voice(uint8_t *v, const uint8_t *vpb, uint8_t *base, float *data,
      int32_t count, int sndcore2, float *tv, float *drc)
{
   int r;
   if (count > AXD_SAMPLES_MAX)
      count = AXD_SAMPLES_MAX;
   r = axd_decode(v, vpb, base, data, count);
   axd_envelope(v, data, count, sndcore2);
   axd_biquad(v, data, count);
   axd_lowpass(v, data, count);
   axd_mix_buses(v, data, count, count, tv, drc);
   return r;
}

void axd_merge_bus(const float *in, uint32_t *out_be, int32_t count,
      uint16_t *volume, int16_t delta)
{
   float vol = (float)*volume / 32768.0f;
   int32_t i;
   if (delta)
   {
      float step = (float)delta / 32768.0f;
      for (i = 0; i < count; i++)
      {
         float s = in[i] * vol;
         vol    += step;
         st_be(out_be + i, ld_be(out_be + i) + (uint32_t)f2i(s));
      }
      *volume = (uint16_t)f2i(vol * 32768.0f);
   }
   else
      for (i = 0; i < count; i++)
         st_be(out_be + i, ld_be(out_be + i) + (uint32_t)f2i(in[i] * vol));
}

/* AUX callbacks take the buses >> 8, as the DSP's 16 bits have them (Color
 * Splash's effects are wrong otherwise) */
void axd_aux_store(const float *in, uint32_t *out_be, int32_t count)
{
   int32_t i;
   for (i = 0; i < count; i++)
      st_be(out_be + i, (uint32_t)(f2i(in[i]) >> 8));
}

void axd_aux_mix(const uint32_t *in_be, float *out, int32_t count,
      uint16_t volume)
{
   float vol = (float)volume / 32768.0f;
   int32_t i;
   for (i = 0; i < count; i++)
      out[i] += (float)wrap(ld_be(in_be + i) << 8) * vol;
}
