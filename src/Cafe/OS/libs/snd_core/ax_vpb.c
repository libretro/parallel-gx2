/* AX voice parameters in C89 (ax_vpb.h) */

#include <string.h>
#include <retro_inline.h>
#include <retro_endianness.h>

#include "ax_vpb.h"

/* AXVPB */
#define P_STATE    0x04
#define P_SYNC     0x28
#define P_DEPOP    0x2C
#define P_OFFSETS  0x34
#define P_LOOPFLAG 0x36
#define P_LOOP     0x38
#define P_END      0x3C
#define P_CURRENT  0x40
#define P_SAMPLES  0x44
/* AXPBOFFSET_t */
#define O_FORMAT   0x00
#define O_LOOPFLAG 0x02
#define O_LOOP     0x04
#define O_END      0x08
#define O_CURRENT  0x0C
#define O_SIZE     0x14
/* AXVPBInternal_t */
#define V_SRC_MODE 0x008
#define V_SRC_TAP  0x00A
#define V_TYPE     0x00E
#define V_MASK_TV  0x010
#define V_MASK_DRC 0x018
#define V_MIX_TV   0x028
#define V_MIX_DRC  0x088
#define V_STATE    0x16A
#define V_VE       0x17A
#define V_LOOPFLAG 0x17E
#define V_FORMAT   0x180
#define V_EXT      0x182
#define V_LOOP     0x184
#define V_END      0x188
#define V_CURRENT  0x18C
#define V_ADPCM    0x190
#define V_GAIN     0x1B0
#define V_SCALE    0x1B2
#define V_SRC      0x1B8
#define V_FRAC     0x1BC
#define V_LOOPSC   0x1C6
#define V_LOOPYN1  0x1C8
#define V_LPF      0x1CC
#define V_LPF_A0   0x1D0
#define V_BQ       0x1D4
#define V_BQ_B0    0x1DE

#define SYNC_SRCFILTER  0x1u
#define SYNC_MIXMASK    0x2u
#define SYNC_STATE      0x4u
#define SYNC_TYPE       0x8u
#define SYNC_MIX        0x10u
#define SYNC_VE         0x100u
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

#define FMT_ADPCM 0x00
#define FMT_PCM16 0x0A
#define FMT_PCM8  0x19

#define DEV_TV  0
#define DEV_DRC 1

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

static INLINE void sync_set(uint8_t *vpb, uint32_t flags)
{
   wr32(vpb + P_SYNC, rd32(vpb + P_SYNC) | flags);
}

static INLINE void sync_clear(uint8_t *vpb, uint32_t flags)
{
   wr32(vpb + P_SYNC, rd32(vpb + P_SYNC) & ~flags);
}

int axv_valid_device(int32_t device, int32_t index)
{
   /* the remotes are not mixed */
   if (device == DEV_TV)
      return index != 0 ? -2 : 0;
   if (device == DEV_DRC)
      return (index != 0 && index != 1) ? -2 : 0;
   return -1;
}

int axv_device_mix(uint8_t *vpb, uint8_t *in, int32_t device, int32_t index,
      const uint8_t *mix)
{
   uint32_t masks[4] = { 0, 0, 0, 0 };
   uint8_t *out, *mask;
   int channels, c, i;
   int r = axv_valid_device(device, index);
   if (r)
      return r;
   if (device == DEV_TV)
   {
      channels = 6;
      out      = in + V_MIX_TV;
      mask     = in + V_MASK_TV;
   }
   else
   {
      channels = 4;
      out      = in + V_MIX_DRC + index * 16 * 4;
      mask     = in + V_MASK_DRC + index * 4 * 2;
   }
   /* a bus is on (1) for a volume, ramped (3) for a delta */
   for (c = 0; c < channels; c++)
      for (i = 0; i < 4; i++)
      {
         const uint8_t *m = mix + (c * 4 + i) * 4;
         uint32_t on      = (m[2] | m[3]) ? 3 : (m[0] | m[1]) ? 1 : 0;
         memcpy(out + (c * 4 + i) * 4, m, 4);
         masks[i] |= on << (c * 2);
      }
   for (i = 0; i < 4; i++)
      wr16(mask + i * 2, masks[i]);
   sync_set(vpb, SYNC_MIXMASK | SYNC_MIX);
   return 0;
}

int axv_state(uint8_t *vpb, uint8_t *in, int32_t state)
{
   if (rd32(vpb + P_STATE) == (uint32_t)state)
      return 0;
   wr32(vpb + P_STATE, (uint32_t)state);
   wr16(in + V_STATE, (uint32_t)state);
   sync_set(vpb, SYNC_STATE);
   if (state == 0)
      wr32(vpb + P_DEPOP, 1);
   return 1;
}

int axv_running(const uint8_t *in)
{
   return rd16(in + V_STATE) == 1 ? 1 : 0;
}

void axv_type(uint8_t *vpb, uint8_t *in, uint32_t type)
{
   wr16(in + V_TYPE, type);
   sync_set(vpb, SYNC_TYPE);
}

void axv_adpcm(uint8_t *vpb, uint8_t *in, const uint8_t *adpcm)
{
   /* the coefficients, gain and scale; not the history */
   memcpy(in + V_ADPCM, adpcm, 0x24);
   sync_set(vpb, SYNC_ADPCM);
}

void axv_adpcm_loop(uint8_t *vpb, uint8_t *in, const uint8_t *loop)
{
   memcpy(in + V_LOOPSC, loop, 2);
   /* the history for a voice of type 0 only */
   if (rd16(in + V_TYPE) == 0)
      memcpy(in + V_LOOPYN1, loop + 2, 4);
   sync_set(vpb, SYNC_ADPCMLOOP);
}

void axv_src(uint8_t *vpb, uint8_t *in, const uint8_t *src)
{
   memcpy(in + V_SRC, src, 14);
   sync_clear(vpb, SYNC_SRCRATIO);
   sync_set(vpb, SYNC_SRCDATA);
}

int axv_src_type(uint8_t *vpb, uint8_t *in, uint32_t type)
{
   /* none, linear, then the tap filter at 8, 12 and 16 kHz */
   int r = 0;
   if (type == 0)
      wr16(in + V_SRC_MODE, 2);
   else if (type == 1)
      wr16(in + V_SRC_MODE, 1);
   else if (type <= 4)
   {
      wr16(in + V_SRC_MODE, 0);
      wr16(in + V_SRC_TAP, type - 2);
   }
   else
      r = -1;
   sync_set(vpb, SYNC_SRCFILTER);
   return r;
}

int axv_src_ratio(uint8_t *vpb, uint8_t *in, float ratio)
{
   uint32_t r;
   ratio *= 65536.0f;
   /* 0 to 8: not a number and below are 0, past is 8 */
   if (ratio >= 524288.0f)
      r = 0x80000;
   else if (ratio > 0.0f)
      r = (uint32_t)ratio;
   else
      r = 0;
   if (rd32(in + V_SRC) == r)
      return 0;
   wr32(in + V_SRC, r);
   sync_set(vpb, SYNC_SRCRATIO);
   return 1;
}

void axv_ve(uint8_t *vpb, uint8_t *in, const uint8_t *ve)
{
   memcpy(in + V_VE, ve, 4);
   sync_set(vpb, SYNC_VE);
}

void axv_lpf(uint8_t *vpb, uint8_t *in, const uint8_t *lpf)
{
   memcpy(in + V_LPF, lpf, 8);
   sync_set(vpb, SYNC_LPFDATA);
}

void axv_lpf_coefs(uint8_t *vpb, uint8_t *in, uint32_t a0, uint32_t b0)
{
   wr16(in + V_LPF_A0, a0);
   wr16(in + V_LPF_A0 + 2, b0);
   sync_set(vpb, SYNC_LPFCOEF);
}

void axv_biquad(uint8_t *vpb, uint8_t *in, const uint8_t *biquad)
{
   memcpy(in + V_BQ, biquad, 0x14);
   sync_set(vpb, SYNC_BQDATA);
}

void axv_biquad_coefs(uint8_t *vpb, uint8_t *in, uint32_t b0, uint32_t b1,
      uint32_t b2, uint32_t a1, uint32_t a2)
{
   wr16(in + V_BQ_B0, b0);
   wr16(in + V_BQ_B0 + 2, b1);
   wr16(in + V_BQ_B0 + 4, b2);
   wr16(in + V_BQ_B0 + 6, a1);
   wr16(in + V_BQ_B0 + 8, a2);
   sync_set(vpb, SYNC_BQCOEF);
}

/* a format's address of an offset from base: bytes, samples or nibbles */
static INLINE uint32_t addr_of(uint32_t fmt, uint32_t base, uint32_t off)
{
   if (fmt == FMT_PCM8)
      return base + off;
   if (fmt == FMT_PCM16)
      return base / 2 + off;
   return base * 2 + off;
}

int axv_set_offsets(uint8_t *vpb, uint8_t *in, const uint8_t *pb,
      uint32_t base)
{
   uint8_t o[O_SIZE];
   uint32_t fmt, high, cur, ext, gain;
   memcpy(o, pb, O_SIZE);
   memcpy(vpb + P_OFFSETS, o, O_SIZE);
   fmt = rd16(o + O_FORMAT);
   cur = rd32(o + O_CURRENT);
   /* the high halves hold 512 MB of the format's units, the rest of the
    * current sample's address the extension */
   if (fmt == FMT_PCM8)
   {
      high = 0x1FFF;
      ext  = (base + cur) >> 29;
      gain = 0x100;
   }
   else if (fmt == FMT_PCM16)
   {
      high = 0x0FFF;
      ext  = (base + cur * 2) >> 29;
      gain = 0x800;
   }
   else if (fmt == FMT_ADPCM)
   {
      high = 0x3FFF;
      ext  = (base + cur / 2) >> 29;
      gain = 0;
   }
   else
      return 0;
   wr16(in + V_LOOPFLAG, rd16(o + O_LOOPFLAG));
   wr16(in + V_FORMAT, fmt);
   wr16(in + V_EXT, ext);
   {
      static const unsigned src[3] = { O_LOOP, O_END, O_CURRENT };
      static const unsigned dst[3] = { V_LOOP, V_END, V_CURRENT };
      int i;
      for (i = 0; i < 3; i++)
      {
         uint32_t a = addr_of(fmt, base, rd32(o + src[i]));
         wr16(in + dst[i], (a >> 16) & high);
         wr16(in + dst[i] + 2, a);
      }
   }
   /* a PCM voice's ADPCM state is cleared to its gain (stored as the host
    * held it, the low byte first); an ADPCM voice keeps it */
   if (gain)
   {
      memset(in + V_ADPCM, 0, 0x28);
      in[V_GAIN]     = (uint8_t)gain;
      in[V_GAIN + 1] = (uint8_t)(gain >> 8);
      sync_set(vpb, SYNC_ADPCM);
   }
   sync_clear(vpb, SYNC_LOOPFLAG | SYNC_LOOPOFFSET | SYNC_ENDOFFSET
         | SYNC_CUROFFSET);
   sync_set(vpb, SYNC_OFFSETS);
   return 1;
}

void axv_get_offsets(const uint8_t *vpb, const uint8_t *in, uint8_t *pb,
      uint32_t base)
{
   static const unsigned src[3] = { V_LOOP, V_END, V_CURRENT };
   static const unsigned dst[3] = { O_LOOP, O_END, O_CURRENT };
   uint32_t fmt, ext, from;
   int i;
   memmove(pb, vpb + P_OFFSETS, O_SIZE);
   fmt = rd16(pb + O_FORMAT);
   ext = rd16(in + V_EXT) << 29;
   if (fmt == FMT_PCM8)
      from = base;
   else if (fmt == FMT_PCM16)
   {
      ext /= 2;
      from = base / 2;
   }
   else if (fmt == FMT_ADPCM)
   {
      ext *= 2;
      from = base * 2;
   }
   else
      return;
   for (i = 0; i < 3; i++)
      wr32(pb + dst[i], (rd32(in + src[i]) | ext) - from);
}

void axv_set_offset(uint8_t *vpb, uint8_t *in, int which, uint32_t offset,
      uint32_t base)
{
   static const unsigned pfield[3] = { P_CURRENT, P_LOOP, P_END };
   static const unsigned vfield[3] = { V_CURRENT, V_LOOP, V_END };
   static const uint32_t flag[3]   = { SYNC_CUROFFSET, SYNC_LOOPOFFSET,
      SYNC_ENDOFFSET };
   uint32_t fmt = rd16(in + V_FORMAT);
   if (which < 0 || which > 2)
      return;
   wr32(vpb + pfield[which], offset);
   /* a format there is none of has no address */
   if (fmt == FMT_PCM8 || fmt == FMT_PCM16 || fmt == FMT_ADPCM)
      wr32(in + vfield[which], addr_of(fmt, base & 0x1FFFFFFFu, offset));
   sync_set(vpb, flag[which]);
}

void axv_loop(uint8_t *vpb, uint8_t *in, uint32_t state)
{
   wr16(vpb + P_LOOPFLAG, state);
   wr16(in + V_LOOPFLAG, state);
   sync_set(vpb, SYNC_LOOPFLAG);
}

static uint32_t s_loops[AXV_VOICES];
static uint32_t s_prev[AXV_VOICES];

void axv_loop_reset(uint32_t index)
{
   if (index >= AXV_VOICES)
      return;
   s_loops[index] = 0;
   s_prev[index]  = 0;
}

int32_t axv_loop_count(const uint8_t *in, uint32_t index, uint32_t per_frame)
{
   uint32_t loop, end, cur, ratio, len = 0, prev;
   if (index >= AXV_VOICES)
      return 0;
   loop  = rd32(in + V_LOOP);
   end   = rd32(in + V_END);
   cur   = rd32(in + V_CURRENT);
   /* a voice with no converter takes a sample a sample */
   ratio = rd16(in + V_SRC_MODE) == 2 ? 0x10000 : rd32(in + V_SRC);
   if (ratio != 0)
      len = ((end - loop) * 0x10000) / ratio;
   prev = s_prev[index];
   if (loop < end && ratio != 0 && len <= per_frame)
   {
      /* loops shorter than a frame; one too short to count is none */
      if (len != 0)
         s_loops[index] += ((prev - loop) + per_frame) / len;
   }
   else if (prev <= end)
   {
      /* a loop is only made from before the end */
      if (loop > end && cur >= loop)
         s_loops[index]++;
      else if (cur < prev && cur >= loop)
         s_loops[index]++;
   }
   s_prev[index] = cur;
   return (int32_t)s_loops[index];
}
