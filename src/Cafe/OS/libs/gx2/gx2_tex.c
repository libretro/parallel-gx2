/* A GX2Texture's resource registers and a GX2Sampler's words
 * (gx2_tex.h). C89. */

#include <math.h>

#include <retro_endianness.h>

#include "gx2_tex.h"

/* the surface's words, then the texture's */
#define S_DIM        0x00
#define S_WIDTH      0x04
#define S_HEIGHT     0x08
#define S_DEPTH      0x0C
#define S_LEVELS     0x10
#define S_FORMAT     0x14
#define S_AA         0x18
#define S_RESFLAG    0x1C
#define S_IMAGE_PTR  0x24
#define S_MIP_PTR    0x2C
#define S_TILE_MODE  0x30
#define S_SWIZZLE    0x34
#define S_PITCH      0x3C
#define T_FIRST_MIP  0x74
#define T_NUM_MIPS   0x78
#define T_FIRST_SLICE 0x7C
#define T_NUM_SLICES 0x80
#define T_COMP_SEL   0x84
#define T_WORD0      0x88
#define T_WORD1      0x8C
#define T_WORD4      0x90
#define T_WORD5      0x94
#define T_WORD6      0x98

#define DIM_3D            2
#define DIM_CUBEMAP       3
#define DIM_1D_ARRAY      4
#define DIM_2D_ARRAY      5
#define DIM_2D_ARRAY_MSAA 7

#define FMT_INT    0x100
#define FMT_SIGNED 0x200
#define FMT_SRGB   0x400
#define FMT_FLOAT  0x800

static uint32_t rd(const uint8_t *s, uint32_t at)
{
   return retro_get_unaligned_32be((void*)(s + at));
}

static void wr(uint8_t *s, uint32_t at, uint32_t v)
{
   retro_set_unaligned_32be(s + at, v);
}

/* a field set as the registers' setters do: cleared, then the value or'd
 * in unmasked */
static uint32_t field(uint32_t reg, uint32_t at, uint32_t bits, uint32_t v)
{
   reg &= ~((((uint32_t)1 << bits) - 1) << at);
   return reg | (v << at);
}

void gx2t_init_regs(uint8_t *t)
{
   uint32_t first_mip;
   uint32_t num_mips;
   uint32_t first_slice;
   uint32_t num_slices;
   uint32_t comp_sel;
   uint32_t width;
   uint32_t height;
   uint32_t depth;
   uint32_t pitch;
   uint32_t format;
   uint32_t dim;
   uint32_t aa;
   uint32_t hw;
   uint32_t comp;
   uint32_t w = 0;

   /* the counts a texture has at least one of */
   if (rd(t, T_NUM_MIPS) == 0)
      wr(t, T_NUM_MIPS, 1);
   if (rd(t, T_NUM_SLICES) == 0)
      wr(t, T_NUM_SLICES, 1);
   if (rd(t, S_HEIGHT) == 0)
      wr(t, S_HEIGHT, 1);
   if (rd(t, S_DEPTH) == 0)
      wr(t, S_DEPTH, 1);
   if (rd(t, S_LEVELS) == 0)
      wr(t, S_LEVELS, 1);

   first_mip   = rd(t, T_FIRST_MIP);
   num_mips    = rd(t, T_NUM_MIPS);
   first_slice = rd(t, T_FIRST_SLICE);
   num_slices  = rd(t, T_NUM_SLICES);
   comp_sel    = rd(t, T_COMP_SEL);
   width       = rd(t, S_WIDTH);
   height      = rd(t, S_HEIGHT);
   depth       = rd(t, S_DEPTH);
   pitch       = rd(t, S_PITCH);
   format      = rd(t, S_FORMAT);
   dim         = rd(t, S_DIM);
   aa          = rd(t, S_AA);
   hw          = format & 0x3F;

   /* word 0 */
   w = field(w, 0, 3, dim);
   w = field(w, 3, 4, rd(t, S_TILE_MODE) & 0xF);
   w = field(w, 7, 1, (rd(t, S_RESFLAG) & 4) ? 1 : 0); /* set or cleared */
   if (hw >= 0x31 && hw <= 0x35)
      pitch *= 4; /* in pixels, of blocks of 4 */
   w = field(w, 8, 11, pitch == 0 ? 0x7FF : (pitch >> 3) - 1);
   w = field(w, 19, 13, width == 0 ? 0x1FFF : width - 1);
   wr(t, T_WORD0, w);

   /* word 1 */
   w = 0;
   w = field(w, 0, 13, height - 1);
   if (dim == DIM_CUBEMAP)
      w = field(w, 13, 13, depth / 6 - 1);
   else if (dim == DIM_3D || dim == DIM_2D_ARRAY_MSAA || dim == DIM_2D_ARRAY
         || dim == DIM_1D_ARRAY)
      w = field(w, 13, 13, depth - 1);
   else
      w = field(w, 13, 13, 0);
   w = field(w, 26, 6, hw);
   wr(t, T_WORD1, w);

   /* word 4 */
   w    = 0;
   comp = (format & FMT_SIGNED) ? 1 : 0;
   w = field(w, 0, 2, comp);
   w = field(w, 2, 2, comp);
   w = field(w, 4, 2, comp);
   w = field(w, 6, 2, comp);
   w = field(w, 8, 2, (format & FMT_FLOAT) ? 2 : (format & FMT_INT) ? 1 : 0);
   if (format & FMT_SRGB)
      w |= 1u << 11;
   w = field(w, 12, 2, 0); /* no endian swap for any format */
   w = field(w, 14, 2, 2); /* the request size */
   w = field(w, 16, 3, (comp_sel >> 24) & 7);
   w = field(w, 19, 3, (comp_sel >> 16) & 7);
   w = field(w, 22, 3, (comp_sel >> 8) & 7);
   w = field(w, 25, 3, comp_sel & 7);
   w = field(w, 28, 4, first_mip);
   wr(t, T_WORD4, w);

   /* word 5 */
   w = 0;
   w = field(w, 0, 4, first_mip + num_mips - 1);
   w = field(w, 4, 13, first_slice);
   w = field(w, 17, 13, first_slice + num_slices - 1);
   if (dim == DIM_CUBEMAP && depth / 6 - 1 != 0)
      w |= 1u << 30;
   if (aa >= 1 && aa <= 3)
      w = field(w, 0, 4, aa); /* a multisampled texture's sample count */
   wr(t, T_WORD5, w);

   /* word 6: aniso 4, perf modulation 7, a valid texture */
   w = 0;
   w = field(w, 2, 3, 4);
   w = field(w, 5, 3, 7);
   w = field(w, 30, 2, 2);
   wr(t, T_WORD6, w);
}

void gx2t_addresses(const uint8_t *t, uint32_t *image, uint32_t *mip)
{
   uint32_t swizzle = rd(t, S_SWIZZLE);
   uint32_t tm      = rd(t, S_TILE_MODE);
   *image = rd(t, S_IMAGE_PTR);
   *mip   = rd(t, S_MIP_PTR);
   if (*mip == 0)
      *mip = *image;
   if (tm >= 4 && tm != 16)
   {
      /* the levels before the swizzle stops, the base and the first mip */
      uint32_t stop = (swizzle >> 16) & 0xFF;
      if (stop > 0)
         *image ^= swizzle & 0xFFFF;
      if (stop > 1)
         *mip ^= swizzle & 0xFFFF;
   }
}

/* sampler word 0 */
#define W0 0
#define W1 4
#define W2 8

void gx2smp_init(uint8_t *s, uint32_t clamp, uint32_t filter)
{
   uint32_t w = 0;
   w = field(w, 0, 3, clamp);
   w = field(w, 3, 3, clamp);
   w = field(w, 6, 3, clamp);
   w = field(w, 9, 3, filter);
   w = field(w, 12, 3, filter);
   w = field(w, 15, 2, 1); /* z: point */
   w = field(w, 17, 2, 1); /* mip: point */
   w |= 1u << 25;          /* texture array override */
   wr(s, W0, w);
   wr(s, W1, field(0, 10, 10, 0x3FF));
   wr(s, W2, field(0, 31, 1, 1));
}

static uint32_t aniso_filter(uint32_t f)
{
   if (f == 0)
      return 4; /* point */
   if (f == 1)
      return 5; /* bilinear */
   return 0;
}

void gx2smp_xy_filter(uint8_t *s, uint32_t mag, uint32_t min, uint32_t aniso)
{
   uint32_t w = rd(s, W0);
   if (aniso == 0)
   {
      w = field(w, 9, 3, mag);
      w = field(w, 12, 3, min);
      w = field(w, 19, 3, 0);
   }
   else
   {
      w = field(w, 9, 3, aniso_filter(mag));
      w = field(w, 12, 3, aniso_filter(min));
      w = field(w, 19, 3, aniso);
   }
   wr(s, W0, w);
}

void gx2smp_zm_filter(uint8_t *s, uint32_t z, uint32_t mip)
{
   uint32_t w = rd(s, W0);
   w = field(w, 15, 2, z);
   w = field(w, 17, 2, mip);
   wr(s, W0, w);
}

/* floor(v * 64) held to lo..hi; not a number is nan_is */
static int32_t lod_fixed(float v, int32_t lo, int32_t hi, int32_t nan_is)
{
   float f = v * 64.0f;
   if (f != f)
      return nan_is;
   if (f <= (float)lo)
      return lo;
   if (f >= (float)hi)
      return hi;
   return (int32_t)floor(f);
}

void gx2smp_lod(uint8_t *s, float min_lod, float max_lod, float bias)
{
   uint32_t w = rd(s, W1);
   /* Mario & Sonic Rio passes the least and most floats: each is held to
    * its field, 0 to 16 */
   w = field(w, 0, 10, (uint32_t)lod_fixed(min_lod, 0, 1023, 0));
   w = field(w, 10, 10, (uint32_t)lod_fixed(max_lod, 0, 1023, 1023));
   /* the bias signed, masked to its field */
   w = field(w, 20, 12, (uint32_t)lod_fixed(bias, -2048, 2047, 0) & 0xFFF);
   wr(s, W1, w);
}

void gx2smp_clamping(uint8_t *s, uint32_t x, uint32_t y, uint32_t z)
{
   uint32_t w = rd(s, W0);
   w = field(w, 0, 3, x);
   w = field(w, 3, 3, y);
   w = field(w, 6, 3, z);
   wr(s, W0, w);
}

void gx2smp_border(uint8_t *s, uint32_t type)
{
   wr(s, W0, field(rd(s, W0), 22, 2, type));
}

void gx2smp_depth_compare(uint8_t *s, uint32_t func)
{
   wr(s, W0, field(rd(s, W0), 26, 3, func));
}
