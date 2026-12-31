/* A GX2Surface's size, alignment, mip levels and swizzle (gx2_surf.h).
 * C89. */

#include <string.h>

#include <retro_endianness.h>

#include "Cafe/HW/Latte/LatteAddrLib/latte_addrlib.h"
#include "gx2_surf.h"

/* the surface's words */
#define S_DIM        0x00
#define S_WIDTH      0x04
#define S_HEIGHT     0x08
#define S_DEPTH      0x0C
#define S_LEVELS     0x10
#define S_FORMAT     0x14
#define S_AA         0x18
#define S_RESFLAG    0x1C
#define S_IMAGE_SIZE 0x20
#define S_IMAGE_PTR  0x24
#define S_MIP_SIZE   0x28
#define S_TILE_MODE  0x30
#define S_SWIZZLE    0x34
#define S_ALIGNMENT  0x38
#define S_PITCH      0x3C
#define S_MIP_OFFSET 0x40

#define RES_COLOR (1 << 1)
#define RES_DEPTH (1 << 2)
#define RES_SCAN  (1 << 3)

#define DIM_1D 0
#define DIM_2D 1
#define DIM_3D 2

#define TM_LINEAR_GENERAL 0
#define TM_LINEAR_ALIGNED 1
#define TM_1D_THIN1       2
#define TM_1D_THICK       3
#define TM_2D_THIN1       4
#define TM_2D_THICK       7
#define TM_LINEAR_SPECIAL 16
#define TM_32_SPECIAL     32

#define FMT_R8G8B8A8_UNORM 0x1A
#define FMT_NV12           0x81
#define TILING_APERTURE    0xE8000000u

static uint32_t rd(const uint8_t *s, uint32_t at)
{
   return retro_get_unaligned_32be((void*)(s + at));
}

static void wr(uint8_t *s, uint32_t at, uint32_t v)
{
   retro_set_unaligned_32be(s + at, v);
}

/* GX2's macro tiled, its own linear special not */
static bool macro_tiled(uint32_t tm)
{
   return tm >= 4 && tm != TM_LINEAR_SPECIAL;
}

/* a remainder, 0 for none to take */
static uint32_t pad_to(uint32_t v, uint32_t align)
{
   return align ? (align - v % align) % align : 0;
}

static void info(const uint8_t *s, uint32_t level, addrlib_surface_t *out)
{
   uint32_t res = rd(s, S_RESFLAG);
   addrlib_surface_info(rd(s, S_FORMAT), rd(s, S_WIDTH), rd(s, S_HEIGHT),
         rd(s, S_DEPTH), rd(s, S_DIM), rd(s, S_TILE_MODE), rd(s, S_AA),
         level, out, (res & RES_DEPTH) != 0, (res & RES_SCAN) != 0);
}

uint32_t gx2s_format_bits(uint32_t format)
{
   static const uint8_t bits[0x40] = {
      0x00,0x08,0x08,0x00,0x00,0x10,0x10,0x10,
      0x10,0x10,0x10,0x10,0x10,0x20,0x20,0x20,
      0x20,0x20,0x00,0x20,0x00,0x00,0x20,0x00,
      0x00,0x20,0x20,0x20,0x40,0x40,0x40,0x40,
      0x40,0x00,0x80,0x80,0x00,0x00,0x00,0x10,
      0x10,0x20,0x20,0x20,0x00,0x00,0x00,0x60,
      0x60,0x40,0x80,0x80,0x40,0x80,0x00,0x00,
      0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00
   };
   uint32_t bpp = bits[format & 0x3F];
   if (gx2s_is_compressed(format))
      bpp /= 4 * 4;
   return bpp;
}

bool gx2s_is_compressed(uint32_t format)
{
   uint32_t hw = format & 0x3F;
   return hw >= 0x31 && hw <= 0x35;
}

uint32_t gx2s_export_format(uint32_t format)
{
   static const uint8_t table[0x40] = {
      0x01, 0x01, 0x01, 0x01, 0x01, 0x00, 0x01, 0x01,
      0x01, 0x01, 0x01, 0x01, 0x01, 0x00, 0x00, 0x00,
      0x01, 0x00, 0x00, 0x00, 0x00, 0x01, 0x01, 0x01,
      0x01, 0x01, 0x01, 0x01, 0x00, 0x00, 0x00, 0x00,
      0x01, 0x00, 0x00, 0x00, 0x01, 0x01, 0x01, 0x00,
      0x00, 0x00, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00,
      0x00, 0x01, 0x01, 0x01, 0x01, 0x01, 0x00, 0x00,
      0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 };
   return table[format & 0x3F];
}

uint32_t gx2s_mip_pitch(const uint8_t *surface, uint32_t level)
{
   addrlib_surface_t out;
   info(surface, level, &out);
   return out.pitch;
}

uint32_t gx2s_mip_slice_size(const uint8_t *surface, uint32_t level)
{
   addrlib_surface_t out;
   uint32_t aa_scale;
   info(surface, level, &out);
   /* the shift as the hardware takes it, modulo the word */
   aa_scale = (uint32_t)1 << (rd(surface, S_AA) & 31);
   return aa_scale * (out.bpp >> 3) * out.height * out.pitch;
}

uint32_t gx2s_swizzle_offset(const uint8_t *surface, uint32_t level)
{
   uint32_t swizzle = rd(surface, S_SWIZZLE);
   if (!macro_tiled(rd(surface, S_TILE_MODE))
         || level >= ((swizzle >> 16) & 0xFF))
      return 0;
   return swizzle & 0xFFFF;
}

uint32_t gx2s_swizzle(const uint8_t *surface)
{
   return (rd(surface, S_SWIZZLE) >> 8) & 0xFF;
}

void gx2s_set_swizzle(uint8_t *surface, uint32_t swizzle)
{
   /* not masked: some games set values above 0xFF */
   wr(surface, S_SWIZZLE, (rd(surface, S_SWIZZLE) & ~0xFF00u) | (swizzle << 8));
}

/* the number of bits up to the highest set */
static uint32_t levels_of(uint32_t v)
{
   uint32_t n = 0;
   while (v)
   {
      n++;
      v >>= 1;
   }
   return n;
}

static uint32_t max_levels(const uint8_t *s)
{
   uint32_t levels;
   uint32_t d;
   if (rd(s, S_LEVELS) <= 1)
      return 1;
   levels = levels_of(rd(s, S_WIDTH));
   d      = levels_of(rd(s, S_HEIGHT));
   if (d > levels)
      levels = d;
   if (rd(s, S_DIM) == DIM_3D)
   {
      d = levels_of(rd(s, S_DEPTH));
      if (d > levels)
         levels = d;
   }
   return levels;
}

/* the FFL (Mii) library of some games (Sonic Lost World, Super Mario 3D
 * World) passes a surface never set up where its files are missing */
static bool placeholder(uint8_t *s)
{
   if (rd(s, S_DIM) < 50 && rd(s, S_AA) < 0x100 && rd(s, S_WIDTH) < 0x01000000
         && rd(s, S_HEIGHT) < 0x01000000 && rd(s, S_DEPTH) < 0x01000000
         && rd(s, S_FORMAT) < 0x10000)
      return false;
   wr(s, S_DIM, DIM_2D);
   wr(s, S_WIDTH, 8);
   wr(s, S_HEIGHT, 8);
   wr(s, S_DEPTH, 1);
   wr(s, S_TILE_MODE, TM_2D_THIN1);
   wr(s, S_PITCH, 8);
   wr(s, S_LEVELS, 0);
   wr(s, S_IMAGE_PTR, TILING_APERTURE);
   wr(s, S_SWIZZLE, 0);
   wr(s, S_AA, 0);
   wr(s, S_FORMAT, FMT_R8G8B8A8_UNORM);
   return true; /* its alignment is the computed one */
}

bool gx2s_calc_size(uint8_t *s)
{
   addrlib_surface_t out;
   bool was_placeholder = placeholder(s);
   uint32_t first_mip   = 0;
   bool change_tm       = false;
   uint32_t tm          = rd(s, S_TILE_MODE);
   uint32_t last_tm     = tm;
   bool tm32            = tm == TM_32_SPECIAL;
   uint32_t fix32       = 0;
   uint32_t levels;
   uint32_t cap;
   uint32_t prev_size   = 0;
   uint32_t level;
   memset(&out, 0, sizeof(out));
   if (tm == TM_LINEAR_GENERAL || tm32)
   {
      uint32_t dim = rd(s, S_DIM);
      uint32_t res = rd(s, S_RESFLAG);
      if (dim != DIM_1D || (res & RES_DEPTH) != 0 || rd(s, S_AA) != 0)
      {
         tm        = (dim != DIM_3D || (res & RES_COLOR) != 0) ? TM_2D_THIN1 : TM_2D_THICK;
         change_tm = true;
      }
      else
         tm = TM_LINEAR_ALIGNED;
      wr(s, S_TILE_MODE, tm);
      last_tm = tm;
   }

   levels = rd(s, S_LEVELS);
   if (levels == 0)
      levels = 1;
   cap = max_levels(s);
   if (levels > cap)
      levels = cap;
   /* no more than the mip offsets there are room for */
   if (levels > GX2S_MAX_LEVELS)
      levels = GX2S_MAX_LEVELS;
   wr(s, S_LEVELS, levels);
   wr(s, S_MIP_OFFSET, 0);
   if (macro_tiled(tm))
      wr(s, S_SWIZZLE, (rd(s, S_SWIZZLE) & 0xFF00FFFFu) | 0xD0000);
   else
      wr(s, S_SWIZZLE, rd(s, S_SWIZZLE) & 0xFF00FFFFu);
   if (tm32 && gx2s_is_compressed(rd(s, S_FORMAT)))
      fix32 = 2;

   for (level = 0; level < levels; level++)
   {
      info(s, level, &out);
      if (level)
      {
         uint32_t pad = 0;
         if (macro_tiled(last_tm) && !((uint32_t)out.hwTileMode >= 4))
         {
            wr(s, S_SWIZZLE, (rd(s, S_SWIZZLE) & 0xFF00FFFFu) | (level << 16));
            last_tm = (uint32_t)out.hwTileMode;
            if (level > 1)
               pad = rd(s, S_SWIZZLE) & 0xFFFF;
         }
         pad += pad_to(prev_size, out.baseAlign);
         if (level == 1)
            first_mip = pad + prev_size;
         else
            wr(s, S_MIP_OFFSET + (level - 1) * 4,
                  pad + prev_size + rd(s, S_MIP_OFFSET + (level - 2) * 4));
      }
      else
      {
         if (change_tm)
         {
            if (rd(s, S_TILE_MODE) != (uint32_t)out.hwTileMode)
            {
               wr(s, S_TILE_MODE, (uint32_t)out.hwTileMode);
               info(s, 0, &out);
               if (!macro_tiled(rd(s, S_TILE_MODE)))
                  wr(s, S_SWIZZLE, rd(s, S_SWIZZLE) & 0xFF00FFFFu);
               last_tm = rd(s, S_TILE_MODE);
            }
            if (rd(s, S_WIDTH) < (out.pitchAlign << fix32)
                  && rd(s, S_HEIGHT) < (out.heightAlign << fix32))
            {
               wr(s, S_TILE_MODE, rd(s, S_TILE_MODE) == TM_2D_THICK
                     ? TM_1D_THICK : TM_1D_THIN1);
               info(s, 0, &out);
               wr(s, S_SWIZZLE, rd(s, S_SWIZZLE) & 0xFF00FFFFu);
               last_tm = rd(s, S_TILE_MODE);
            }
         }
         wr(s, S_IMAGE_SIZE, (uint32_t)out.surfSize);
         wr(s, S_ALIGNMENT, out.baseAlign);
         wr(s, S_PITCH, out.pitch);
      }
      prev_size = (uint32_t)out.surfSize;
   }
   if (levels > 1)
      wr(s, S_MIP_SIZE, prev_size + rd(s, S_MIP_OFFSET + (levels - 2) * 4));
   else
      wr(s, S_MIP_SIZE, 0);
   wr(s, S_MIP_OFFSET, first_mip);
   if (rd(s, S_FORMAT) == FMT_NV12)
   {
      uint32_t image = rd(s, S_IMAGE_SIZE);
      uint32_t off   = pad_to(image, rd(s, S_ALIGNMENT)) + image;
      wr(s, S_MIP_OFFSET, off);
      wr(s, S_IMAGE_SIZE, off + (image >> 1));
   }
   return was_placeholder;
}
