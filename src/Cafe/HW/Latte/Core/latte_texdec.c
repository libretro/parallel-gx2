/* The texture decoders that convert their texels, in C89 (latte_texdec.h) */

#include <string.h>
#include <retro_inline.h>

#include "latte_texdec.h"

/* ---- BC blocks as floats ---- */

static INLINE uint32_t rd16(const uint8_t *in)
{
   uint16_t v;
   memcpy(&v, in, 2);
   return v;
}

static INLINE uint32_t rd32(const uint8_t *in)
{
   uint32_t v;
   memcpy(&v, in, 4);
   return v;
}

static INLINE void dec_bc1_float(const uint8_t *in, float *out)
{
   uint32_t c0 = rd16(in + 0);
   uint32_t c1 = rd16(in + 2);
   float r[4], g[4], b[4], a[4];
   int32_t row;
   b[0] = (float)((c0 >> 0) & 0x1F) / 31.0f;
   b[1] = (float)((c1 >> 0) & 0x1F) / 31.0f;
   g[0] = (float)((c0 >> 5) & 0x3F) / 63.0f;
   g[1] = (float)((c1 >> 5) & 0x3F) / 63.0f;
   r[0] = (float)((c0 >> 11) & 0x1F) / 31.0f;
   r[1] = (float)((c1 >> 11) & 0x1F) / 31.0f;
   a[0] = 1.0f;
   a[1] = 1.0f;
   a[2] = 1.0f;
   if (c0 > c1)
   {
      r[2] = (r[0] * 2.0f + r[1]) / 3.0f;
      r[3] = (r[0] * 1.0f + r[1] * 2.0f) / 3.0f;
      g[2] = (g[0] * 2.0f + g[1]) / 3.0f;
      g[3] = (g[0] * 1.0f + g[1] * 2.0f) / 3.0f;
      b[2] = (b[0] * 2.0f + b[1]) / 3.0f;
      b[3] = (b[0] * 1.0f + b[1] * 2.0f) / 3.0f;
      a[3] = 1.0f;
   }
   else
   {
      r[2] = (r[0] + r[1]) / 2.0f;
      r[3] = 0.0f;
      g[2] = (g[0] + g[1]) / 2.0f;
      g[3] = 0.0f;
      b[2] = (b[0] + b[1]) / 2.0f;
      b[3] = 0.0f;
      a[3] = 0.0f;
   }
   for (row = 0; row < 4; row++)
   {
      uint32_t bits = in[4 + row];
      int32_t k;
      for (k = 0; k < 4; k++, out += 4)
      {
         uint32_t i = (bits >> (k * 2)) & 3;
         out[0] = r[i];
         out[1] = g[i];
         out[2] = b[i];
         out[3] = a[i];
      }
   }
}

/* BC2 and BC3's colour: always the four-colour palette */
static void bc23_color(const uint8_t *in, float *out)
{
   uint32_t color0 = rd16(in + 8);
   uint32_t color1 = rd16(in + 10);
   uint32_t bits   = rd32(in + 12);
   float r[4], g[4], b[4];
   uint32_t k;
   r[0] = (float)((color0 >> 11) & 0x1F) / 31.0f;
   r[1] = (float)((color1 >> 11) & 0x1F) / 31.0f;
   r[2] = (r[0] * 2.0f + r[1]) / 3.0f;
   r[3] = (r[0] + r[1] * 2.0f) / 3.0f;
   g[0] = (float)((color0 >> 5) & 0x3F) / 63.0f;
   g[1] = (float)((color1 >> 5) & 0x3F) / 63.0f;
   g[2] = (g[0] * 2.0f + g[1]) / 3.0f;
   g[3] = (g[0] + g[1] * 2.0f) / 3.0f;
   b[0] = (float)(color0 & 0x1F) / 31.0f;
   b[1] = (float)(color1 & 0x1F) / 31.0f;
   b[2] = (b[0] * 2.0f + b[1]) / 3.0f;
   b[3] = (b[0] + b[1] * 2.0f) / 3.0f;
   for (k = 0; k < 16; k++)
   {
      uint32_t i = (bits >> (2 * k)) & 3;
      out[k * 4 + 0] = r[i];
      out[k * 4 + 1] = g[i];
      out[k * 4 + 2] = b[i];
   }
}

static INLINE void dec_bc2_float(const uint8_t *in, float *out)
{
   uint32_t k;
   bc23_color(in, out);
   for (k = 0; k < 16; k++)
   {
      uint32_t a = (in[k / 2] >> ((k & 1) * 4)) & 0xF;
      out[k * 4 + 3] = (float)(uint8_t)(a | (a << 4)) / 255.0f;
   }
}

/* the eight-entry ramp of BC3's alpha, BC4 and BC5, lo the value that
 * selectors 6 and 7 fall back to below the ramp */
static void ramp_float(float *v, float lo)
{
   if (v[0] > v[1])
   {
      v[2] = (6 * v[0] + 1 * v[1]) / 7.0f;
      v[3] = (5 * v[0] + 2 * v[1]) / 7.0f;
      v[4] = (4 * v[0] + 3 * v[1]) / 7.0f;
      v[5] = (3 * v[0] + 4 * v[1]) / 7.0f;
      v[6] = (2 * v[0] + 5 * v[1]) / 7.0f;
      v[7] = (1 * v[0] + 6 * v[1]) / 7.0f;
   }
   else
   {
      v[2] = (4 * v[0] + 1 * v[1]) / 5.0f;
      v[3] = (3 * v[0] + 2 * v[1]) / 5.0f;
      v[4] = (2 * v[0] + 3 * v[1]) / 5.0f;
      v[5] = (1 * v[0] + 4 * v[1]) / 5.0f;
      v[6] = lo;
      v[7] = 1.0f;
   }
}

/* BC3's alpha ramp mixes in the other order */
static void ramp_alpha(float *a)
{
   if (a[0] > a[1])
   {
      a[2] = (a[0] * 6.0f + a[1] * 1.0f) / 7.0f;
      a[3] = (a[0] * 5.0f + a[1] * 2.0f) / 7.0f;
      a[4] = (a[0] * 4.0f + a[1] * 3.0f) / 7.0f;
      a[5] = (a[0] * 3.0f + a[1] * 4.0f) / 7.0f;
      a[6] = (a[0] * 2.0f + a[1] * 5.0f) / 7.0f;
      a[7] = (a[0] * 1.0f + a[1] * 6.0f) / 7.0f;
   }
   else
   {
      a[2] = (a[0] * 4.0f + a[1] * 1.0f) / 5.0f;
      a[3] = (a[0] * 3.0f + a[1] * 2.0f) / 5.0f;
      a[4] = (a[0] * 2.0f + a[1] * 3.0f) / 5.0f;
      a[5] = (a[0] * 1.0f + a[1] * 4.0f) / 5.0f;
      a[6] = 0.0f;
      a[7] = 1.0f;
   }
}

/* a ramp channel's 48 selector bits as one run, a pixel's a shift */
static INLINE uint64_t sel48(const uint8_t *in)
{
   return (uint64_t)in[0] | ((uint64_t)in[1] << 8) | ((uint64_t)in[2] << 16)
      | ((uint64_t)in[3] << 24) | ((uint64_t)in[4] << 32)
      | ((uint64_t)in[5] << 40);
}
#define SEL(run, k) ((uint32_t)((run) >> ((k) * 3)) & 7)

static INLINE void dec_bc3_float(const uint8_t *in, float *out)
{
   float a[8];
   uint64_t idx = sel48(in + 2);
   uint32_t k;
   bc23_color(in, out);
   a[0] = (float)in[0] / 255.0f;
   a[1] = (float)in[1] / 255.0f;
   ramp_alpha(a);
   for (k = 0; k < 16; k++)
      out[k * 4 + 3] = a[SEL(idx, k)];
}

static INLINE void dec_bc4_float(const uint8_t *in, float *out)
{
   float v[8];
   uint64_t idx = sel48(in + 2);
   uint32_t k;
   v[0] = ((float)in[0]) / 255.0f;
   v[1] = ((float)in[1]) / 255.0f;
   ramp_float(v, 0.0f);
   for (k = 0; k < 16; k++)
      out[k] = v[SEL(idx, k)];
}

static INLINE void dec_bc5_float(const uint8_t *in, float *out)
{
   float r[8], g[8];
   uint64_t ri = sel48(in + 2), gi = sel48(in + 10);
   uint32_t k;
   r[0] = ((float)in[0]) / 255.0f;
   r[1] = ((float)in[1]) / 255.0f;
   ramp_float(r, 0.0f);
   g[0] = ((float)in[8]) / 255.0f;
   g[1] = ((float)in[9]) / 255.0f;
   ramp_float(g, 0.0f);
   for (k = 0; k < 16; k++)
   {
      out[k * 2 + 0] = r[SEL(ri, k)];
      out[k * 2 + 1] = g[SEL(gi, k)];
   }
}

static INLINE void dec_bc5_snorm_float(const uint8_t *in, float *out)
{
   float r[8], g[8];
   uint64_t ri = sel48(in + 2), gi = sel48(in + 10);
   uint32_t k;
   r[0] = ((float)(int8_t)in[0] + 128.0f) / 255.0f;
   r[1] = ((float)(int8_t)in[1] + 128.0f) / 255.0f;
   r[0] = (r[0] * 2.0f - 1.0f);
   r[1] = (r[1] * 2.0f - 1.0f);
   ramp_float(r, -1.0f);
   g[0] = ((float)(int8_t)in[8] + 128.0f) / 255.0f;
   g[1] = ((float)(int8_t)in[9] + 128.0f) / 255.0f;
   g[0] = (g[0] * 2.0f - 1.0f);
   g[1] = (g[1] * 2.0f - 1.0f);
   ramp_float(g, -1.0f);
   for (k = 0; k < 16; k++)
   {
      out[k * 2 + 0] = r[SEL(ri, k)];
      out[k * 2 + 1] = g[SEL(gi, k)];
   }
}

/* ---- BC blocks as bytes ----
 * The endpoints mix in integers: the numerator doubled and half the divisor
 * added, so the truncating division rounds to nearest as the float path's
 * adding of 0.5f before the cast did, in one step instead of two. */
#define BC_MIX(v0, v1, n0, n1, d, M) \
   ((2u * ((uint32_t)(n0) * (uint32_t)(v0) + (uint32_t)(n1) * (uint32_t)(v1)) \
     * 255u + (uint32_t)(d) * (uint32_t)(M)) / (2u * (uint32_t)(d) * (uint32_t)(M)))

#define RGBA(r, g, b, a) \
   ((uint32_t)(r) | ((uint32_t)(g) << 8) | ((uint32_t)(b) << 16) \
    | ((uint32_t)(a) << 24))

static void palette(uint32_t c0, uint32_t c1, int four, uint32_t *pal)
{
   uint32_t r0 = (c0 >> 11) & 0x1F, g0 = (c0 >> 5) & 0x3F, b0 = c0 & 0x1F;
   uint32_t r1 = (c1 >> 11) & 0x1F, g1 = (c1 >> 5) & 0x3F, b1 = c1 & 0x1F;
   pal[0] = RGBA(BC_MIX(r0, 0, 1, 0, 1, 31), BC_MIX(g0, 0, 1, 0, 1, 63),
         BC_MIX(b0, 0, 1, 0, 1, 31), 255);
   pal[1] = RGBA(BC_MIX(r1, 0, 1, 0, 1, 31), BC_MIX(g1, 0, 1, 0, 1, 63),
         BC_MIX(b1, 0, 1, 0, 1, 31), 255);
   if (four)
   {
      pal[2] = RGBA(BC_MIX(r0, r1, 2, 1, 3, 31), BC_MIX(g0, g1, 2, 1, 3, 63),
            BC_MIX(b0, b1, 2, 1, 3, 31), 255);
      pal[3] = RGBA(BC_MIX(r0, r1, 1, 2, 3, 31), BC_MIX(g0, g1, 1, 2, 3, 63),
            BC_MIX(b0, b1, 1, 2, 3, 31), 255);
   }
   else
   {
      pal[2] = RGBA(BC_MIX(r0, r1, 1, 1, 2, 31), BC_MIX(g0, g1, 1, 1, 2, 63),
            BC_MIX(b0, b1, 1, 1, 2, 31), 255);
      pal[3] = 0; /* black, and transparent */
   }
}

static void ramp8(uint32_t v0, uint32_t v1, uint32_t *ramp)
{
   uint32_t i;
   ramp[0] = v0;
   ramp[1] = v1;
   if (v0 > v1)
   {
      for (i = 1; i < 7; i++)
         ramp[i + 1] = BC_MIX(v0, v1, 7 - i, i, 7, 255);
   }
   else
   {
      for (i = 1; i < 5; i++)
         ramp[i + 1] = BC_MIX(v0, v1, 5 - i, i, 5, 255);
      ramp[6] = 0;
      ramp[7] = 255;
   }
}

static INLINE void dec_bc1_rgba8(const uint8_t *in, uint32_t *out)
{
   uint32_t c0 = rd16(in + 0);
   uint32_t c1 = rd16(in + 2);
   uint32_t pal[4];
   uint32_t bits = rd32(in + 4);
   uint32_t k;
   palette(c0, c1, c0 > c1, pal);
   for (k = 0; k < 16; k++)
      out[k] = pal[(bits >> (k * 2)) & 3];
}

static INLINE void dec_bc2_rgba8(const uint8_t *in, uint32_t *out)
{
   uint32_t pal[4];
   uint32_t bits = rd32(in + 12);
   uint32_t k;
   palette(rd16(in + 8), rd16(in + 10), 1, pal);
   for (k = 0; k < 16; k++)
   {
      /* four bits of alpha, repeated into both nibbles */
      uint32_t a = (in[k >> 1] >> ((k & 1) * 4)) & 0xF;
      out[k] = (pal[(bits >> (k * 2)) & 3] & 0x00FFFFFF) | ((a | (a << 4)) << 24);
   }
}

static INLINE void dec_bc3_rgba8(const uint8_t *in, uint32_t *out)
{
   uint32_t pal[4], ramp[8];
   uint32_t bits = rd32(in + 12);
   uint64_t idx = sel48(in + 2);
   uint32_t k;
   palette(rd16(in + 8), rd16(in + 10), 1, pal);
   ramp8(in[0], in[1], ramp);
   for (k = 0; k < 16; k++)
      out[k] = (pal[(bits >> (k * 2)) & 3] & 0x00FFFFFF)
         | (ramp[SEL(idx, k)] << 24);
}

static INLINE void dec_bc4_r8(const uint8_t *in, uint8_t *out)
{
   uint32_t ramp[8];
   uint64_t idx = sel48(in + 2);
   uint32_t k;
   ramp8(in[0], in[1], ramp);
   for (k = 0; k < 16; k++)
      out[k] = (uint8_t)ramp[SEL(idx, k)];
}

static INLINE void dec_bc5_rg8(const uint8_t *in, uint8_t *out)
{
   uint32_t r[8], g[8];
   uint64_t ri = sel48(in + 2), gi = sel48(in + 10);
   uint32_t k;
   ramp8(in[0], in[1], r);
   ramp8(in[8], in[9], g);
   for (k = 0; k < 16; k++)
   {
      out[k * 2 + 0] = (uint8_t)r[SEL(ri, k)];
      out[k * 2 + 1] = (uint8_t)g[SEL(gi, k)];
   }
}

static INLINE uint16_t pack5551(uint32_t rgba)
{
   /* each channel rounded to nearest, so a flat colour keeps its level */
   uint32_t r = (((rgba >>  0) & 0xFF) * 31 + 127) / 255;
   uint32_t g = (((rgba >>  8) & 0xFF) * 31 + 127) / 255;
   uint32_t b = (((rgba >> 16) & 0xFF) * 31 + 127) / 255;
   uint32_t a = ((rgba >> 24) & 0x80) ? 1u : 0u;
   return (uint16_t)((r << 11) | (g << 6) | (b << 1) | a);
}

/* ---- texels ---- */

static INLINE uint8_t nib_swap(uint32_t v)
{
   return (uint8_t)(((v >> 4) & 0xF) | ((v << 4) & 0xF0));
}

static INLINE uint32_t dup4(uint32_t v)
{
   return (v << 4) | v;
}

static INLINE uint32_t dup5(uint32_t v)
{
   return ((v << 3) | (v >> 2)) & 0xFF;
}

static INLINE void wr16(uint8_t *o, uint32_t v)
{
   uint16_t s = (uint16_t)v;
   memcpy(o, &s, 2);
}

static INLINE void wr32(uint8_t *o, uint32_t v)
{
   memcpy(o, &v, 4);
}

/* count texels from in to out, each read whole before its output is
 * written, so out may start where in does or below it by as much as the
 * outputs grow */
static void convert(int kind, const uint8_t *in, uint8_t *out, size_t count)
{
   size_t i;
   switch (kind)
   {
      case TEXDEC_R4G4_TO_RGBA4:
         for (i = 0; i < count; i++, in++, out += 2)
         {
            uint32_t v = in[0];
            out[0] = 0;
            out[1] = nib_swap(v);
         }
         break;
      case TEXDEC_R4G4_TO_ABGR4:
         for (i = 0; i < count; i++, in++, out += 2)
         {
            uint32_t v = in[0];
            out[0] = 0;
            out[1] = (uint8_t)v;
         }
         break;
      case TEXDEC_R4G4_TO_RGBA8:
         for (i = 0; i < count; i++, in++, out += 4)
         {
            uint32_t v = in[0];
            wr32(out, RGBA(dup4((v >> 4) & 0xF), dup4(v & 0xF), 0, 255));
         }
         break;
      case TEXDEC_R4G4_TO_RG8:
         for (i = 0; i < count; i++, in++, out += 2)
         {
            uint32_t v = in[0];
            out[0] = (uint8_t)dup4((v >> 4) & 0xF);
            out[1] = (uint8_t)dup4(v & 0xF);
         }
         break;
      case TEXDEC_R4G4B4A4:
         for (i = 0; i < count; i++, in += 2, out += 2)
         {
            uint32_t v0 = in[0], v1 = in[1];
            out[0] = nib_swap(v1);
            out[1] = nib_swap(v0);
         }
         break;
      case TEXDEC_R4G4B4A4_TO_RGBA8:
         for (i = 0; i < count; i++, in += 2, out += 4)
         {
            uint32_t v0 = in[0], v1 = in[1];
            wr32(out, RGBA(dup4(v0 & 0xF), dup4(v0 >> 4), dup4(v1 & 0xF),
                     dup4(v1 >> 4)));
         }
         break;
      case TEXDEC_R5G6B5_SWAP_RB:
         for (i = 0; i < count; i++, in += 2, out += 2)
         {
            uint32_t c = rd16(in);
            wr16(out, ((c >> 11) & 0x1F) | (c & (0x3F << 5))
                  | ((c << 11) & (0x1F << 11)));
         }
         break;
      case TEXDEC_R5G6B5_TO_RGBA8:
         for (i = 0; i < count; i++, in += 2, out += 4)
         {
            uint32_t v  = rd16(in);
            uint32_t c0 = v & 0x1F, c1 = (v >> 5) & 0x3F, c2 = (v >> 11) & 0x1F;
            wr32(out, RGBA((c0 << 3) | (c0 >> 3), (c1 << 2) | (c1 >> 4),
                     (c2 << 3) | (c2 >> 3), 255));
         }
         break;
      case TEXDEC_R5G5B5A1_SWAP_RB_TO_RGBA8:
         for (i = 0; i < count; i++, in += 2, out += 4)
         {
            uint32_t v = rd16(in);
            wr32(out, RGBA(dup5(v & 0x1F), dup5((v >> 5) & 0x1F),
                     dup5((v >> 10) & 0x1F), ((v >> 15) & 1) * 0xFF));
         }
         break;
      case TEXDEC_A1B5G5R5_VULKAN:
         for (i = 0; i < count; i++, in += 2, out += 2)
         {
            uint32_t v = rd16(in);
            wr16(out, ((v >> 1) & 0x1F) | (((v >> 6) & 0x1F) << 5)
                  | (((v >> 11) & 0x1F) << 10) | ((v & 1) << 15));
         }
         break;
      case TEXDEC_A1B5G5R5_VULKAN_TO_RGBA8:
         for (i = 0; i < count; i++, in += 2, out += 4)
         {
            uint32_t v = rd16(in);
            wr32(out, RGBA(dup5((v >> 11) & 0x1F), dup5((v >> 6) & 0x1F),
                     dup5((v >> 1) & 0x1F), (v & 1) * 0xFF));
         }
         break;
   }
}

static const uint8_t s_in_bytes[TEXDEC_BC1_FLOAT] =
   { 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 2, 2, 2 };
static const uint8_t s_out_bytes[TEXDEC_BC1_FLOAT] =
   { 4, 8, 2, 2, 4, 2, 2, 4, 2, 4, 4, 2, 4 };

static void texels(int kind, texld_t *ld, uint8_t *out)
{
   uint32_t ib = s_in_bytes[kind], ob = s_out_bytes[kind];
   size_t n = (size_t)ld->width * (size_t)ld->height;
   if (ld->width <= 0 || ld->height <= 0)
      return;
   if (ld->decodedTexelCountX == ld->width)
   {
      /* the raw texels at the image's end, at their rows, then converted
       * forward into place */
      uint8_t *staged = out + n * (ob - ib);
      uint32_t tm = (uint32_t)ld->tileMode;
      if (tm == ADDR_TM_LINEAR_GENERAL || tm == ADDR_TM_LINEAR_ALIGNED)
      {
         /* the rows where texel addressing puts them (texld_copy's linear
          * aligned rows are the copy decoders' own layout) */
         int32_t y;
         for (y = 0; y < ld->height; y++)
            memcpy(staged + (size_t)y * ld->width * ib, ld->inputData
                  + addrlib_addr_linear(0, (uint32_t)y, ld->sliceIndex, 0,
                     ld->bpp, (uint32_t)ld->pitch, ld->surfaceInfoHeight,
                     ld->surfaceInfoDepth), (size_t)ld->width * ib);
      }
      else
         texld_copy(ld, staged, ib, 0, 0);
      convert(kind, staged, out, n);
   }
   else
   {
      int32_t x, y;
      for (y = 0; y < ld->height; y++)
         for (x = 0; x < ld->width; x++)
            convert(kind, texld_get_input(ld, x, y),
                  out + ((size_t)y * ld->width + x) * ob, 1);
   }
}

/* ---- BC levels ---- */

/* A level's blocks: each decoded to T blk[N] (DECODE), then its rows that lie
 * in the level written (ROW(o, src, bw) for a row of bw pixels from src to
 * o, OB bytes a pixel) */
#define BLOCKS(NAME, T, N, OB, DECODE, ROW) \
static void NAME(texld_t *ld, uint8_t *out) \
{ \
   int32_t w = ld->width, x, y; \
   for (y = 0; y < ld->height; y += 4) \
   { \
      int32_t bh = ld->height - y < 4 ? ld->height - y : 4; \
      for (x = 0; x < w; x += 4) \
      { \
         const uint8_t *in = texld_get_input(ld, x, y); \
         int32_t bw = w - x < 4 ? w - x : 4; \
         uint8_t *o = out + ((size_t)y * w + x) * (OB); \
         T blk[N]; \
         int32_t py; \
         DECODE(in, blk); \
         for (py = 0; py < bh; py++, o += (size_t)w * (OB)) \
            ROW(o, blk + py * ((N) / 4), bw); \
      } \
   } \
}

/* a whole row a fixed-size move, one hanging off the right edge as long as
 * it is */
#define ROW_COPY(o, src, bw, B) \
   do { \
      if ((bw) == 4) \
         memcpy((o), (src), 4 * (B)); \
      else \
         memcpy((o), (src), (size_t)(bw) * (B)); \
   } while (0)
#define ROW_COPY16(o, src, bw) ROW_COPY(o, src, bw, 16)
#define ROW_COPY8(o, src, bw)  ROW_COPY(o, src, bw, 8)
#define ROW_COPY4(o, src, bw)  ROW_COPY(o, src, bw, 4)
#define ROW_COPY2(o, src, bw)  ROW_COPY(o, src, bw, 2)
#define ROW_COPY1(o, src, bw)  ROW_COPY(o, src, bw, 1)
/* BC4's red and a zero green a pixel */
#define ROW_R_ZERO(o, src, bw) \
   do { \
      float pair[8]; \
      int32_t px; \
      for (px = 0; px < 4; px++) \
      { \
         pair[px * 2] = (src)[px]; \
         pair[px * 2 + 1] = 0.0f; \
      } \
      ROW_COPY(o, pair, bw, 8); \
   } while (0)
#define ROW_5551(o, src, bw) \
   do { \
      int32_t px; \
      for (px = 0; px < (bw); px++) \
         wr16((o) + px * 2, pack5551((src)[px])); \
   } while (0)

BLOCKS(blocks_bc1_float, float, 64, 16, dec_bc1_float, ROW_COPY16)
BLOCKS(blocks_bc2_float, float, 64, 16, dec_bc2_float, ROW_COPY16)
BLOCKS(blocks_bc3_float, float, 64, 16, dec_bc3_float, ROW_COPY16)
BLOCKS(blocks_bc4_float, float, 16, 8, dec_bc4_float, ROW_R_ZERO)
BLOCKS(blocks_bc5_float, float, 32, 8, dec_bc5_float, ROW_COPY8)
BLOCKS(blocks_bc5_snorm_float, float, 32, 8, dec_bc5_snorm_float, ROW_COPY8)
BLOCKS(blocks_bc1_rgba8, uint32_t, 16, 4, dec_bc1_rgba8, ROW_COPY4)
BLOCKS(blocks_bc2_rgba8, uint32_t, 16, 4, dec_bc2_rgba8, ROW_COPY4)
BLOCKS(blocks_bc3_rgba8, uint32_t, 16, 4, dec_bc3_rgba8, ROW_COPY4)
BLOCKS(blocks_bc1_rgb5a1, uint32_t, 16, 2, dec_bc1_rgba8, ROW_5551)
BLOCKS(blocks_bc4_r8, uint8_t, 16, 1, dec_bc4_r8, ROW_COPY1)
BLOCKS(blocks_bc5_rg8, uint8_t, 32, 2, dec_bc5_rg8, ROW_COPY2)

static void (*const s_blocks[TEXDEC_COUNT - TEXDEC_BC1_FLOAT])(texld_t*,
      uint8_t*) =
{
   blocks_bc1_float, blocks_bc2_float, blocks_bc3_float, blocks_bc4_float,
   blocks_bc5_float, blocks_bc5_snorm_float, blocks_bc1_rgba8,
   blocks_bc2_rgba8, blocks_bc3_rgba8, blocks_bc1_rgb5a1, blocks_bc4_r8,
   blocks_bc5_rg8
};

void texdec_bc1_float(const uint8_t *in, float *out) { dec_bc1_float(in, out); }
void texdec_bc2_float(const uint8_t *in, float *out) { dec_bc2_float(in, out); }
void texdec_bc3_float(const uint8_t *in, float *out) { dec_bc3_float(in, out); }
void texdec_bc4_float(const uint8_t *in, float *out) { dec_bc4_float(in, out); }
void texdec_bc5_float(const uint8_t *in, float *out) { dec_bc5_float(in, out); }
void texdec_bc5_snorm_float(const uint8_t *in, float *out)
{
   dec_bc5_snorm_float(in, out);
}
void texdec_bc1_rgba8(const uint8_t *in, uint32_t *out) { dec_bc1_rgba8(in, out); }
void texdec_bc2_rgba8(const uint8_t *in, uint32_t *out) { dec_bc2_rgba8(in, out); }
void texdec_bc3_rgba8(const uint8_t *in, uint32_t *out) { dec_bc3_rgba8(in, out); }
void texdec_bc4_r8(const uint8_t *in, uint8_t *out) { dec_bc4_r8(in, out); }
void texdec_bc5_rg8(const uint8_t *in, uint8_t *out) { dec_bc5_rg8(in, out); }
uint16_t texdec_pack5551(uint32_t rgba) { return pack5551(rgba); }

void texdec_decode(int kind, texld_t *ld, uint8_t *out)
{
   if (kind == TEXDEC_ZERO32 || kind == TEXDEC_ZERO64)
   {
      if (ld->width > 0 && ld->height > 0)
         memset(out, 0, (size_t)ld->width * (size_t)ld->height
               * (kind == TEXDEC_ZERO32 ? 4 : 8));
   }
   else if (kind < TEXDEC_BC1_FLOAT)
      texels(kind, ld, out);
   else if (kind < TEXDEC_COUNT)
      s_blocks[kind - TEXDEC_BC1_FLOAT](ld, out);
}
