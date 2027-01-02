/* Latte's surface address library, as Cemu's LatteAddrLib was, after AMD's
 * addrlib for R6xx/R7xx.
 *
 * - Extra samples for AA are stored in their own micro-tiles.
 * - A macro-tile holds one micro-tile for every bank and pipe: 4 banks and
 *   2 pipes make 8 micro-tiles (8*4 thick), 1x8, 2x4 or 4x2 by tile mode.
 * - Address: .... aaaaabbc aaaaaaaa, a offset, b bank, c pipe; pipe0 =
 *   x[3] ^ y[3], bank0 = x[3] ^ y[5], bank1 = x[4] ^ y[4].
 *
 * Where the old code divided by zero or looped for good on values a title
 * can give (a format of no known size, a bank-swapped surface of pitch 0)
 * it now gives 0; the rest is as it was. */

#include <string.h>

#include <retro_inline.h>

#include "Cafe/HW/Latte/LatteAddrLib/latte_addrlib.h"

#define M_BANKS 4u
#define M_BANKS_BITS 2u
#define M_PIPES 2u
#define M_PIPES_BITS 1u
#define M_PIPE_INTERLEAVE 256u
#define M_PIPE_INTERLEAVE_BITS 8u
#define M_ROW_SIZE 2048u
#define M_SWAP_SIZE 256u
#define M_SPLIT_SIZE 2048u
#define M_CHIP_FAMILY 2u

/* the config flags of this addrlib: no 1D tiled MSAA, nothing else */
#define CFG_SLICE_FLAGS 0u
#define CFG_FILL_SIZES 0u
#define CFG_NO_CUBE_MIP_SLICES_PAD 0
#define CFG_NO_1D_TILED_MSAA 1

/* E_HWFMT, as far as needed */
#define FMT_INVALID 0x00u
#define FMT_32_32_32 0x2Fu
#define FMT_32_32_32_FLOAT 0x30u
#define FMT_BC1 0x31u
#define FMT_BC5 0x35u

/* E_DIM */
enum
{
   DIM_1D = 0,
   DIM_2D,
   DIM_3D,
   DIM_CUBEMAP,
   DIM_1D_ARRAY,
   DIM_2D_ARRAY,
   DIM_2D_MSAA,
   DIM_2D_ARRAY_MSAA
};

/* the surface flags */
#define F_DEPTH (1u << 1)
#define F_CUBE (1u << 4)
#define F_3D (1u << 5)
#define F_FMASK (1u << 6)
#define F_CUBE_AS_ARRAY (1u << 7)
#define F_LINEAR_WA (1u << 9)
#define F_INPUT_IS_BASE (1u << 12)
#define F_DISPLAY (1u << 13)

enum
{
   RESULT_OK = 0,
   RESULT_UNKNOWN_FORMAT = 3
};

typedef struct surf_in
{
   uint32_t tile_mode, format, bpp, num_samples, width, height, num_slices;
   uint32_t slice, mip_level, flags;
} surf_in_t;

/* a shift by a level or AA count a title gives, as an x86 build made it */
#define SHR(v, n) ((v) >> ((n) & 31))
#define SHL1(n) (1u << ((n) & 31))

static uint32_t ad_div(uint32_t a, uint32_t b)
{
   return b ? a / b : 0;
}

static uint32_t ad_max(uint32_t a, uint32_t b)
{
   return a > b ? a : b;
}

static int is_pow2(uint32_t v)
{
   return (v & (v - 1)) == 0;
}

static uint32_t pow2_align(uint32_t x, uint32_t align)
{
   return (x + align - 1) & ~(align - 1);
}

/* the next power of two (std::bit_ceil); 1 for 0 and, as an x86 build
 * made it, for anything past 2^31 */
static uint32_t next_pow2(uint32_t v)
{
   unsigned shift = 0;
   if (v <= 1)
      return 1;
   v -= 1;
   while (v)
   {
      shift++;
      v >>= 1;
   }
   return 1u << (shift & 31);
}

/* the tile modes with a property, a bit each */
#define TM_THICK_MASK 0xA888u       /* 1D 2D 2B 3D 3B thick */
#define TM_THICK_MACRO_MASK 0xA880u /* 2D 2B 3D 3B thick */
#define TM_BANK_SWAPPED_MASK 0xCF00u /* 2B, 3B */
#define TM_IN(mask, tm) ((tm) < 16 && (((mask) >> (tm)) & 1))

static int tm_thick(uint32_t tm)
{
   return TM_IN(TM_THICK_MASK, tm);
}

static uint32_t tm_thickness(uint32_t tm)
{
   return tm_thick(tm) ? 4 : 1;
}

static int tm_thick_macro(uint32_t tm)
{
   return TM_IN(TM_THICK_MACRO_MASK, tm);
}

static int tm_macro(uint32_t tm)
{
   return tm >= 4;
}

static int tm_bank_swapped(uint32_t tm)
{
   return TM_IN(TM_BANK_SWAPPED_MASK, tm);
}

/* a macro tile's pitch is 8 * banks and height 8 * pipes, the one halved
 * and the other doubled for THIN2, twice for THIN4 */
#define MACRO_SHIFT(tm) \
   ((tm) == ADDR_TM_2D_TILED_THIN2 || (tm) == ADDR_TM_2B_TILED_THIN2 ? 1u \
    : (tm) == ADDR_TM_2D_TILED_THIN4 || (tm) == ADDR_TM_2B_TILED_THIN4 ? 2u : 0u)
#define MACRO_PITCH(tm) ((8 * M_BANKS) >> MACRO_SHIFT(tm))
#define MACRO_HEIGHT(tm) ((8 * M_PIPES) << MACRO_SHIFT(tm))
/* their log2: 32 and 16 shifted */
#define MACRO_PITCH_BITS(tm) (5 - MACRO_SHIFT(tm))
#define MACRO_HEIGHT_BITS(tm) (4 + MACRO_SHIFT(tm))

/* Latte::GetFormatBits */
static uint32_t format_bits(uint32_t hw_format)
{
   static const unsigned char bits[0x40] = {
      0x00, 0x08, 0x08, 0x00, 0x00, 0x10, 0x10, 0x10,
      0x10, 0x10, 0x10, 0x10, 0x10, 0x20, 0x20, 0x20,
      0x20, 0x20, 0x00, 0x20, 0x00, 0x00, 0x20, 0x00,
      0x00, 0x20, 0x20, 0x20, 0x40, 0x40, 0x40, 0x40,
      0x40, 0x00, 0x80, 0x80, 0x00, 0x00, 0x00, 0x10,
      0x10, 0x20, 0x20, 0x20, 0x00, 0x00, 0x00, 0x60,
      0x60, 0x40, 0x80, 0x80, 0x40, 0x80, 0x00, 0x00,
      0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 };
   return bits[hw_format & 0x3F];
}

static uint32_t bits_per_pixel(uint32_t format, uint32_t *elem_mode,
      uint32_t *expand_x, uint32_t *expand_y)
{
   uint32_t bpp;
   *elem_mode = 3;
   *expand_x = 1;
   *expand_y = 1;
   switch (format)
   {
      case 0x01: case 0x02: case 0x03:
         bpp = 8;
         break;
      case 0x05: case 0x06: case 0x07: case 0x08: case 0x09: case 0x0A:
      case 0x0B: case 0x0C:
         bpp = 16;
         break;
      case 0x0D: case 0x0E: case 0x0F: case 0x10: case 0x11: case 0x12:
      case 0x13: case 0x14: case 0x15: case 0x16: case 0x17: case 0x18:
      case 0x19: case 0x1A: case 0x1B:
         bpp = 32;
         break;
      case 0x1C: case 0x1D: case 0x1E: case 0x1F: case 0x20:
         bpp = 64;
         break;
      case 0x22: case 0x23:
         bpp = 128;
         break;
      case 0x31: case 0x32: case 0x33: case 0x34: case 0x35:
         /* BC1 - BC5: 4x4 blocks of 64 or 128 bits */
         *elem_mode = 9 + (format - 0x31);
         bpp = (format == 0x31 || format == 0x34) ? 64 : 128;
         *expand_x = 4;
         *expand_y = 4;
         break;
      default: /* invalid, or no size known */
         bpp = 0;
         break;
   }
   return bpp;
}

static void adjust_surface_info(uint32_t elem_mode, uint32_t expand_x,
      uint32_t expand_y, uint32_t *bpp, uint32_t *width, uint32_t *height)
{
   int is_bc = 0;
   uint32_t w, h;
   switch (elem_mode)
   {
      case 4:
         *bpp = ad_div(ad_div(*bpp, expand_x), expand_y);
         break;
      case 5:
      case 6:
         *bpp = expand_y * expand_x * *bpp;
         break;
      case 9:
      case 12:
         *bpp = 64;
         is_bc = 1;
         break;
      case 10:
      case 11:
      case 13:
         *bpp = 128;
         is_bc = 1;
         break;
      default:
         break;
   }
   if (expand_x <= 1 && expand_y <= 1)
      return;
   if (elem_mode == 4)
   {
      w = expand_x * *width;
      h = expand_y * *height;
   }
   else if (is_bc)
   {
      w = *width / expand_x;
      h = *height / expand_y;
   }
   else
   {
      w = (*width + expand_x - 1) / expand_x;
      h = (*height + expand_y - 1) / expand_y;
   }
   *width = ad_max(w, 1);
   *height = ad_max(h, 1);
}

static void restore_surface_info(uint32_t elem_mode, uint32_t expand_x,
      uint32_t expand_y, uint32_t *bpp, uint32_t *width, uint32_t *height)
{
   uint32_t w = *width, h = *height;
   switch (elem_mode)
   {
      case 4:
         *bpp = expand_y * expand_x * *bpp;
         break;
      case 5:
      case 6:
         *bpp = ad_div(ad_div(*bpp, expand_x), expand_y);
         break;
      case 9:
      case 12:
         *bpp = 64;
         break;
      case 10:
      case 11:
      case 13:
         *bpp = 128;
         break;
      default:
         break;
   }
   if (expand_x > 1 || expand_y > 1)
   {
      if (elem_mode == 4)
      {
         w /= expand_x;
         h /= expand_y;
      }
      else
      {
         w *= expand_x;
         h *= expand_y;
      }
   }
   *width = ad_max(w, 1);
   *height = ad_max(h, 1);
}

static void mip_level_dimensions(uint32_t *width, uint32_t *height,
      uint32_t *slices, uint32_t flags, uint32_t format, uint32_t mip)
{
   const int is_bc = format >= FMT_BC1 && format <= FMT_BC5;
   if (is_bc && (mip == 0 || (flags & F_INPUT_IS_BASE)))
   {
      *width = pow2_align(*width, 4);
      *height = pow2_align(*height, 4);
   }
   if (is_bc)
   {
      if (mip != 0)
      {
         uint32_t w = *width, h = *height, s = *slices;
         if (flags & F_INPUT_IS_BASE)
         {
            if (!(flags & F_CUBE))
               s = SHR(s, mip);
            w = ad_max(SHR(w, mip), 1);
            h = ad_max(SHR(h, mip), 1);
            s = ad_max(s, 1);
         }
         *width = next_pow2(w);
         *height = next_pow2(h);
         *slices = s;
      }
   }
   else if (mip && (flags & F_INPUT_IS_BASE))
   {
      uint32_t w = ad_max(SHR(*width, mip), 1);
      uint32_t h = ad_max(SHR(*height, mip), 1);
      uint32_t s = *slices;
      if (!(flags & F_CUBE)) /* 3D */
         s = SHR(s, mip);
      s = ad_max(s, 1);
      if (format != FMT_32_32_32 && format != FMT_32_32_32_FLOAT)
      {
         w = next_pow2(w);
         h = next_pow2(h);
         s = next_pow2(s);
      }
      *width = w;
      *height = h;
      *slices = s;
   }
}

static uint32_t non_bank_swapped(uint32_t tm)
{
   switch (tm)
   {
      case ADDR_TM_2B_TILED_THIN1:
         return ADDR_TM_2D_TILED_THIN1;
      case ADDR_TM_2B_TILED_THIN2:
         return ADDR_TM_2D_TILED_THIN2;
      case ADDR_TM_2B_TILED_THIN4:
         return ADDR_TM_2D_TILED_THIN4;
      case ADDR_TM_2B_TILED_THICK:
         return ADDR_TM_2D_TILED_THICK;
      case ADDR_TM_3B_TILED_THIN1:
         return ADDR_TM_3D_TILED_THIN1;
      case ADDR_TM_3B_TILED_THICK:
         return ADDR_TM_3D_TILED_THICK;
      default:
         return tm;
   }
}

static uint32_t tile_slices(uint32_t tm, uint32_t bpp, uint32_t num_samples)
{
   const uint32_t bytes_per_sample = ((bpp << 6) + 7) >> 3;
   uint32_t slices = 1;
   if (tm_thickness(tm) > 1)
      num_samples = 4;
   if (bytes_per_sample)
   {
      const uint32_t per_tile = M_SPLIT_SIZE / bytes_per_sample;
      if (per_tile && num_samples / per_tile)
         slices = num_samples / per_tile;
   }
   return slices;
}

uint32_t addrlib_rotation(uint32_t tm)
{
   switch (tm)
   {
      case ADDR_TM_2D_TILED_THIN1:
      case ADDR_TM_2D_TILED_THIN2:
      case ADDR_TM_2D_TILED_THIN4:
      case ADDR_TM_2D_TILED_THICK:
      case ADDR_TM_2B_TILED_THIN1:
      case ADDR_TM_2B_TILED_THIN2:
      case ADDR_TM_2B_TILED_THIN4:
      case ADDR_TM_2B_TILED_THICK:
         return M_PIPES * ((M_BANKS >> 1) - 1);
      case ADDR_TM_3D_TILED_THIN1:
      case ADDR_TM_3D_TILED_THICK:
      case ADDR_TM_3B_TILED_THIN1:
      case ADDR_TM_3B_TILED_THICK:
         return 1; /* (pipes >> 1) - 1 from 4 pipes */
      default:
         return 0;
   }
}

static uint32_t mip_level_tile_mode(uint32_t base, uint32_t bpp,
      uint32_t level, uint32_t width, uint32_t height, uint32_t num_slices,
      uint32_t num_samples, int is_depth, int no_recursion)
{
   uint32_t tm = base;
   const uint32_t slices = tile_slices(base, bpp, num_samples);
   uint32_t w2, h2, s2;
   switch (base)
   {
      case ADDR_TM_1D_TILED_THIN1:
         if (num_samples > 1 && CFG_NO_1D_TILED_MSAA)
            tm = ADDR_TM_2D_TILED_THIN1;
         break;
      case ADDR_TM_1D_TILED_THICK:
         if (num_samples > 1 || is_depth)
            tm = ADDR_TM_1D_TILED_THIN1;
         if (num_samples == 2 || num_samples == 4)
            tm = ADDR_TM_2D_TILED_THICK;
         break;
      /* THIN2 and THIN4 fit the split size: as they are */
      case ADDR_TM_2D_TILED_THICK:
         if (num_samples > 1 || slices > 1 || is_depth)
            tm = ADDR_TM_2D_TILED_THIN1;
         break;
      case ADDR_TM_2B_TILED_THICK:
         if (num_samples > 1 || slices > 1 || is_depth)
            tm = ADDR_TM_2B_TILED_THIN1;
         break;
      case ADDR_TM_3D_TILED_THICK:
         if (num_samples > 1 || slices > 1 || is_depth)
            tm = ADDR_TM_3D_TILED_THIN1;
         break;
      case ADDR_TM_3B_TILED_THICK:
         if (num_samples > 1 || slices > 1 || is_depth)
            tm = ADDR_TM_3B_TILED_THIN1;
         break;
      default:
         break;
   }
   if (!(addrlib_rotation(tm) % M_PIPES))
   {
      switch (tm)
      {
         case ADDR_TM_3D_TILED_THIN1:
            tm = ADDR_TM_2D_TILED_THIN1;
            break;
         case ADDR_TM_3D_TILED_THICK:
            tm = ADDR_TM_2D_TILED_THICK;
            break;
         case ADDR_TM_3B_TILED_THIN1:
            tm = ADDR_TM_2B_TILED_THIN1;
            break;
         case ADDR_TM_3B_TILED_THICK:
            tm = ADDR_TM_2B_TILED_THICK;
            break;
         default:
            break;
      }
   }
   if (no_recursion || !level)
      return tm;
   if (bpp == 96 || bpp == 48 || bpp == 24)
      bpp /= 3;
   w2 = next_pow2(width);
   h2 = next_pow2(height);
   s2 = next_pow2(num_slices);
   tm = non_bank_swapped(tm);
   {
      const uint32_t micro_bytes =
         (num_samples * bpp * (tm_thickness(tm) << 6) + 7) >> 3;
      const uint32_t align_factor = micro_bytes >= M_PIPE_INTERLEAVE
         ? 1 : ad_div(M_PIPE_INTERLEAVE, micro_bytes);
      uint32_t mw = 8 * M_BANKS;
      uint32_t mh = 8 * M_PIPES;
      switch (tm)
      {
         case ADDR_TM_2D_TILED_THIN1:
         case ADDR_TM_3D_TILED_THIN1:
            if (w2 < align_factor * mw || h2 < mh)
               tm = ADDR_TM_1D_TILED_THIN1;
            break;
         case ADDR_TM_2D_TILED_THIN2:
            mw >>= 1;
            mh *= 2;
            if (w2 < align_factor * mw || h2 < mh)
               tm = ADDR_TM_1D_TILED_THIN1;
            break;
         case ADDR_TM_2D_TILED_THIN4:
            mw >>= 2;
            mh *= 4;
            if (w2 < align_factor * mw || h2 < mh)
               tm = ADDR_TM_1D_TILED_THIN1;
            break;
         case ADDR_TM_2D_TILED_THICK:
         case ADDR_TM_3D_TILED_THICK:
            if (w2 < align_factor * mw || h2 < mh)
               tm = ADDR_TM_1D_TILED_THICK;
            break;
         default:
            break;
      }
   }
   if (s2 < 4)
   {
      if (tm == ADDR_TM_1D_TILED_THICK)
         tm = ADDR_TM_1D_TILED_THIN1;
      else if (tm == ADDR_TM_2D_TILED_THICK)
         tm = ADDR_TM_2D_TILED_THIN1;
      else if (tm == ADDR_TM_3D_TILED_THICK)
         tm = ADDR_TM_3D_TILED_THIN1;
   }
   return mip_level_tile_mode(tm, bpp, level, w2, h2, s2, num_samples,
         is_depth, 1);
}

static uint32_t macro_aspect_ratio(uint32_t tm)
{
   switch (tm)
   {
      case ADDR_TM_2D_TILED_THIN2:
      case ADDR_TM_2B_TILED_THIN2:
         return 2;
      case ADDR_TM_2D_TILED_THIN4:
      case ADDR_TM_2B_TILED_THIN4:
         return 4;
      default:
         return 1;
   }
}

static void alignments_macro(uint32_t tm, uint32_t bpp, uint32_t num_samples,
      uint32_t *base_align, uint32_t *pitch_align, uint32_t *height_align)
{
   const uint32_t aspect = macro_aspect_ratio(tm);
   const uint32_t thickness = tm_thickness(tm);
   uint32_t mw, mh, pa, macro_bytes, ba, micro_bytes, splits;
   if (bpp == 96 || bpp == 48 || bpp == 24)
      bpp /= 3;
   if (bpp == 3)
      bpp = 1;
   mw = (8 * M_BANKS) / aspect;
   mh = aspect * 8 * M_PIPES;
   pa = ad_max(mw, mw * ad_div(ad_div(ad_div(M_PIPE_INTERLEAVE, bpp),
               8 * thickness), num_samples));
   /* the display pitch alignment went to the pitch alignment passed in,
    * which was then overwritten: none */
   macro_bytes = num_samples * ((bpp * mh * mw + 7) >> 3);
   if (thickness == 1)
      ba = ad_max(macro_bytes, (num_samples * mh * bpp * pa + 7) >> 3);
   else
      ba = ad_max(M_PIPE_INTERLEAVE, (4 * mh * bpp * pa + 7) >> 3);
   micro_bytes = (thickness * num_samples * (bpp << 6) + 7) >> 3;
   splits = micro_bytes < M_SPLIT_SIZE ? 1 : micro_bytes / M_SPLIT_SIZE;
   *base_align = ba / splits;
   *pitch_align = pa;
   *height_align = mh;
}

/* log2 of a power of two (de Bruijn) */
static unsigned log2_pow2(uint32_t v)
{
   static const unsigned char pos[32] = {
      0, 1, 28, 2, 29, 14, 24, 3, 30, 22, 20, 15, 25, 17, 4, 8,
      31, 27, 13, 23, 21, 19, 16, 7, 26, 12, 18, 6, 11, 5, 10, 9 };
   return pos[(uint32_t)(v * 0x077CB531u) >> 27];
}

/* The bank swap width for a power-of-two bpp and sample count, whose every
 * division is a shift: false if the products would wrap as the general
 * case's do, which then works it out */
static int bank_width_pow2(uint32_t tm, uint32_t bpp, uint32_t num_samples,
      uint32_t *width)
{
   const unsigned lb = log2_pow2(bpp);
   unsigned ls = log2_pow2(num_samples);
   const unsigned la = MACRO_SHIFT(tm); /* the aspect ratio's log2 */
   unsigned lslices = 0, ltsb, lhb;
   uint32_t swap_width, swap_max, swap_min;
   if (lb + 3 + ls >= 31 || lb + ls + la + 1 >= 31)
      return 0;
   /* samples a tile: 2048 / (8 * bpp), none past 256 bpp */
   if (lb <= 8 && ls >= 8 - lb)
      lslices = ls - (8 - lb);
   if (tm_thick_macro(tm))
      ls = 2;
   ltsb = ls + lb + 3 - lslices;
   lhb = ls + la + 1 + lb;
   if (lhb < lslices || ltsb >= 31)
      return 0;
   lhb -= lslices;
   swap_width = (lb <= 7 ? 1u << (7 - lb) : 1u) * 8 * M_BANKS;
   swap_max = lhb <= 14 ? 1u << (14 - lhb) : 0;
   swap_min = ltsb <= 13 ? 1u << (13 - ltsb) : 0;
   *width = swap_max >= swap_width ? ad_max(swap_width, swap_min) : swap_max;
   return 1;
}

uint32_t addrlib_bank_swapped_width(uint32_t tm, uint32_t bpp,
      uint32_t num_samples, uint32_t pitch)
{
   uint32_t width = 0;
   uint32_t slices_per_tile = 1;
   const uint32_t bytes_per_sample = 8 * bpp;
   uint32_t samples_per_tile;
   /* none for a tile mode not bank swapped; none for no size, where the old
    * code divided by zero */
   if (!tm_bank_swapped(tm) || !bytes_per_sample)
      return 0;
   if (num_samples && is_pow2(bpp) && is_pow2(num_samples)
         && bank_width_pow2(tm, bpp, num_samples, &width))
   {
      while (width && width >= 2 * pitch)
         width >>= 1;
      return width;
   }
   samples_per_tile = M_SPLIT_SIZE / bytes_per_sample;
   if (samples_per_tile && num_samples / samples_per_tile)
      slices_per_tile = num_samples / samples_per_tile;
   if (tm_thick_macro(tm))
      num_samples = 4;
   {
      /* slices_per_tile is at least 1 */
      const uint32_t tile_slice_bytes =
         num_samples * bytes_per_sample / slices_per_tile;
      const uint32_t swap_tiles = ad_max((M_SWAP_SIZE >> 1) / bpp, 1);
      const uint32_t swap_width = swap_tiles * 8 * M_BANKS;
      const uint32_t height_bytes = num_samples * macro_aspect_ratio(tm)
         * M_PIPES * bpp / slices_per_tile;
      const uint32_t swap_max = ad_div(M_PIPES * M_BANKS * M_ROW_SIZE,
            height_bytes);
      const uint32_t swap_min = ad_div(M_PIPE_INTERLEAVE * 8 * M_BANKS,
            tile_slice_bytes);
      width = swap_max >= swap_width ? ad_max(swap_width, swap_min) : swap_max;
      /* halved below twice the pitch; 0 stays 0 */
      while (width && width >= 2 * pitch)
         width >>= 1;
   }
   return width;
}

static void pad_dimensions(uint32_t tm, uint32_t pad_dims, uint32_t flags,
      uint32_t *pitch, uint32_t pitch_align, uint32_t *height,
      uint32_t height_align, uint32_t *slices, uint32_t slice_align)
{
   const uint32_t thickness = tm_thickness(tm);
   if (!pad_dims)
      pad_dims = 3;
   if (is_pow2(pitch_align))
      *pitch = pow2_align(*pitch, pitch_align);
   else
      *pitch = (pitch_align + *pitch - 1) / pitch_align * pitch_align;
   if (pad_dims > 1)
      *height = pow2_align(*height, height_align);
   if (pad_dims > 2 || thickness > 1)
   {
      if ((flags & F_CUBE) && (!CFG_NO_CUBE_MIP_SLICES_PAD
               || (flags & F_CUBE_AS_ARRAY)))
         *slices = next_pow2(*slices);
      if (thickness > 1)
         *slices = pow2_align(*slices, slice_align);
   }
}

static void info_linear(uint32_t tm, uint32_t bpp, uint32_t num_samples,
      uint32_t pitch, uint32_t height, uint32_t num_slices, uint32_t mip,
      uint32_t pad_dims, uint32_t flags, addrlib_surface_t *out)
{
   uint32_t ba, pa, ha, thickness;
   if (tm == ADDR_TM_LINEAR_ALIGNED)
   {
      ba = M_PIPE_INTERLEAVE;
      pa = ad_max(64, ad_div(8 * M_PIPE_INTERLEAVE, bpp));
      ha = 1;
   }
   else
      ba = pa = ha = 1;
   if (flags & F_DISPLAY)
      pa = pow2_align(pa, 32);
   if ((flags & F_LINEAR_WA) && mip == 0)
      pitch = next_pow2(pitch / 3);
   if (mip)
   {
      pitch = next_pow2(pitch);
      height = next_pow2(height);
      if (flags & F_CUBE)
         pad_dims = num_slices <= 1 ? 2 : 0;
      else
         num_slices = next_pow2(num_slices);
   }
   thickness = tm_thickness(tm);
   pad_dimensions(tm, pad_dims, flags, &pitch, pa, &height, ha, &num_slices,
         thickness);
   if ((flags & F_LINEAR_WA) && mip == 0)
      pitch *= 3;
   out->pitch = pitch;
   out->height = height;
   out->depth = num_slices;
   out->surfSize = ((uint64_t)height * pitch
         * (num_slices * num_samples / thickness) * bpp * num_samples + 7) / 8;
   out->baseAlign = ba;
   out->pitchAlign = pa;
   out->heightAlign = ha;
   out->depthAlign = thickness;
}

static void info_micro(uint32_t tm, uint32_t bpp, uint32_t num_samples,
      uint32_t pitch, uint32_t height, uint32_t num_slices, uint32_t mip,
      uint32_t pad_dims, uint32_t flags, addrlib_surface_t *out)
{
   uint32_t thickness = tm_thickness(tm);
   uint32_t b = bpp, pa;
   if (mip)
   {
      pitch = next_pow2(pitch);
      height = next_pow2(height);
      if (flags & F_CUBE)
         pad_dims = num_slices <= 1 ? 2 : 0;
      else
         num_slices = next_pow2(num_slices);
      if (tm == ADDR_TM_1D_TILED_THICK && num_slices < 4)
      {
         tm = ADDR_TM_1D_TILED_THIN1;
         thickness = 1;
      }
   }
   if (b == 96 || b == 48 || b == 24)
      b /= 3;
   pa = ad_max(8, ad_div(ad_div(ad_div(M_PIPE_INTERLEAVE, b), num_samples),
            tm_thickness(tm)));
   if (flags & F_DISPLAY)
      pa = pow2_align(pa, 32);
   pad_dimensions(tm, pad_dims, flags, &pitch, pa, &height, 8, &num_slices,
         thickness);
   out->pitch = pitch;
   out->height = height;
   out->depth = num_slices;
   out->surfSize = ((uint64_t)height * pitch * num_slices * bpp * num_samples
         + 7) / 8;
   out->hwTileMode = tm;
   out->baseAlign = M_PIPE_INTERLEAVE;
   out->pitchAlign = pa;
   out->heightAlign = 8;
   out->depthAlign = thickness;
}

static void info_macro(uint32_t tm, uint32_t base_tm, uint32_t bpp,
      uint32_t num_samples, uint32_t pitch, uint32_t height,
      uint32_t num_slices, uint32_t mip, uint32_t pad_dims, uint32_t flags,
      addrlib_surface_t *out)
{
   uint32_t ba, pa, ha, bank_width;
   uint32_t p = pitch, h = height, s = num_slices;
   uint32_t exp_tm = tm;
   uint32_t thickness = tm_thickness(tm);
   if (mip)
   {
      p = next_pow2(pitch);
      h = next_pow2(height);
      s = next_pow2(num_slices);
      if (flags & F_CUBE)
      {
         s = num_slices;
         pad_dims = num_slices <= 1 ? 2 : 0;
      }
      if (exp_tm == ADDR_TM_2D_TILED_THICK && s < 4)
      {
         exp_tm = ADDR_TM_2D_TILED_THIN1;
         thickness = 1;
      }
   }
   if (tm != base_tm && mip != 0 && tm_thick_macro(base_tm)
         && !tm_thick_macro(tm))
   {
      const uint32_t factor = ad_max(ad_div(M_PIPE_INTERLEAVE >> 3, bpp), 1);
      alignments_macro(base_tm, bpp, num_samples, &ba, &pa, &ha);
      if (p < pa * factor || h < ha)
      {
         info_micro(ADDR_TM_1D_TILED_THIN1, bpp, num_samples, pitch, height,
               num_slices, mip, pad_dims, flags, out);
         return;
      }
   }
   alignments_macro(tm, bpp, num_samples, &ba, &pa, &ha);
   bank_width = addrlib_bank_swapped_width(tm, bpp, num_samples, pitch);
   if (bank_width > pa)
      pa = bank_width;
   pad_dimensions(tm, pad_dims, flags, &p, pa, &h, ha, &s, thickness);
   out->pitch = p;
   out->height = h;
   out->depth = s;
   out->surfSize = ((uint64_t)h * p * s * bpp * num_samples + 7) / 8;
   out->hwTileMode = exp_tm;
   out->baseAlign = ba;
   out->pitchAlign = pa;
   out->heightAlign = ha;
   out->depthAlign = thickness;
}

static int surface_info_ex(const surf_in_t *in, addrlib_surface_t *out)
{
   const uint32_t num_samples = ad_max(in->num_samples, 1);
   uint32_t pad_dims = 0;
   uint32_t tm;
   if ((in->flags & F_CUBE) && in->mip_level == 0)
      pad_dims = 2;
   if (in->flags & F_FMASK)
      tm = non_bank_swapped(in->tile_mode);
   else
      tm = mip_level_tile_mode(in->tile_mode, in->bpp, in->mip_level,
            in->width, in->height, in->num_slices, num_samples,
            (in->flags & F_DEPTH) != 0, 0);
   switch (tm)
   {
      case ADDR_TM_LINEAR_GENERAL:
      case ADDR_TM_LINEAR_ALIGNED:
         info_linear(tm, in->bpp, num_samples, in->width, in->height,
               in->num_slices, in->mip_level, pad_dims, in->flags, out);
         out->hwTileMode = tm;
         return RESULT_OK;
      case ADDR_TM_1D_TILED_THIN1:
      case ADDR_TM_1D_TILED_THICK:
         info_micro(tm, in->bpp, num_samples, in->width, in->height,
               in->num_slices, in->mip_level, pad_dims, in->flags, out);
         return RESULT_OK;
      default:
         if (tm > ADDR_TM_3B_TILED_THICK)
            return RESULT_UNKNOWN_FORMAT;
         info_macro(tm, in->tile_mode, in->bpp, num_samples, in->width,
               in->height, in->num_slices, in->mip_level, pad_dims, in->flags,
               out);
         return RESULT_OK;
   }
}

static int surface_info(surf_in_t *in, addrlib_surface_t *out)
{
   uint32_t width, height, bpp, elem_mode = 0, expand_x = 1, expand_y = 1;
   mip_level_dimensions(&in->width, &in->height, &in->num_slices, in->flags,
         in->format, in->mip_level);
   width = in->width;
   height = in->height;
   bpp = in->bpp;
   out->pixelBits = in->bpp;
   if (in->format != FMT_INVALID)
   {
      bpp = bits_per_pixel(in->format, &elem_mode, &expand_x, &expand_y);
      if (in->tile_mode == ADDR_TM_LINEAR_ALIGNED && elem_mode == 4
            && expand_x == 3)
         in->flags |= F_LINEAR_WA;
      adjust_surface_info(elem_mode, expand_x, expand_y, &bpp, &width,
            &height);
      in->width = width;
      in->height = height;
      in->bpp = bpp;
   }
   else if (in->bpp != 0)
   {
      in->width = ad_max(in->width, 1);
      in->height = ad_max(in->height, 1);
   }
   else
      return RESULT_UNKNOWN_FORMAT;
   if (surface_info_ex(in, out) != RESULT_OK)
      return RESULT_UNKNOWN_FORMAT;
   out->bpp = in->bpp;
   out->pixelPitch = out->pitch;
   out->pixelHeight = out->height;
   if (in->format != FMT_INVALID
         && (!(in->flags & F_LINEAR_WA) || in->mip_level == 0))
      restore_surface_info(elem_mode, expand_x, expand_y, &bpp,
            &out->pixelPitch, &out->pixelHeight);
   if (in->flags & F_3D)
      out->sliceSize = (uint32_t)out->surfSize;
   else
   {
      if (out->surfSize == 0 && out->depth == 0)
         out->sliceSize = 0; /* (1D) arrays of 0x0x0 */
      else
         out->sliceSize = out->depth ? (uint32_t)(out->surfSize / out->depth) : 0;
      if (in->slice == in->num_slices - 1 && in->num_slices > 1)
         out->sliceSize += out->sliceSize * (out->depth - in->num_slices);
   }
   out->pitchTileMax = (out->pitch >> 3) - 1;
   out->heightTileMax = (out->height >> 3) - 1;
   out->sliceTileMax = (out->height * out->pitch >> 6) - 1;
   return RESULT_OK;
}

void addrlib_surface_info(uint32_t format, uint32_t width, uint32_t height,
      uint32_t depth, uint32_t dim, uint32_t gx2_tile_mode, uint32_t aa,
      uint32_t level, addrlib_surface_t *out, int for_depth, int for_scan)
{
   const uint32_t hw_format = format & 0x3F;
   memset(out, 0, sizeof(*out));
   out->size = sizeof(*out);
   if (gx2_tile_mode == ADDR_TM_LINEAR_SPECIAL)
   {
      const uint32_t num_samples = SHL1(aa);
      const uint32_t block = (hw_format >= FMT_BC1 && hw_format <= FMT_BC5) ? 4 : 1;
      const uint32_t w = ((SHR(width, level)) + block - 1) & ~(block - 1);
      out->bpp = format_bits(hw_format);
      out->pitch = w / block;
      out->pixelBits = out->bpp;
      out->baseAlign = 1;
      out->pitchAlign = 1;
      out->heightAlign = 1;
      out->depthAlign = 1;
      switch (dim)
      {
         case DIM_1D:
            out->height = 1;
            out->depth = 1;
            break;
         case DIM_2D:
            out->height = ad_max(SHR(height, level), 1);
            out->depth = 1;
            break;
         case DIM_3D:
            out->height = ad_max(SHR(height, level), 1);
            out->depth = ad_max(SHR(depth, level), 1);
            break;
         case DIM_CUBEMAP:
            out->height = ad_max(SHR(height, level), 1);
            out->depth = ad_max(depth, 6);
            break;
         case DIM_1D_ARRAY:
            out->height = 1;
            out->depth = depth;
            break;
         case DIM_2D_ARRAY:
            out->height = ad_max(SHR(height, level), 1);
            out->depth = depth;
            break;
         default:
            break;
      }
      out->height = (~(block - 1) & (out->height + block - 1)) / block;
      out->pixelPitch = ad_max(~(block - 1) & ((SHR(width, level)) + block - 1), block);
      out->pixelHeight = ad_max(~(block - 1) & ((SHR(height, level)) + block - 1), block);
      out->pitch = ad_max(out->pitch, 1);
      out->height = ad_max(out->height, 1);
      /* in 32 bits, as it was, then widened */
      out->surfSize = (uint32_t)(out->bpp * num_samples * out->depth
            * out->height * out->pitch) >> 3;
      if (dim == DIM_3D)
         out->sliceSize = (uint32_t)out->surfSize;
      else if (out->surfSize == 0 && out->depth == 0)
         out->sliceSize = 0;
      else
         out->sliceSize = out->depth ? (uint32_t)(out->surfSize / out->depth) : 0;
      out->pitchTileMax = (out->pitch >> 3) - 1;
      out->heightTileMax = (out->height >> 3) - 1;
      out->sliceTileMax = (out->height * out->pitch >> 6) - 1;
   }
   else
   {
      surf_in_t in;
      memset(&in, 0, sizeof(in));
      in.tile_mode = gx2_tile_mode & 0xF;
      in.format = hw_format;
      in.bpp = format_bits(hw_format);
      in.num_samples = SHL1(aa);
      in.width = ad_max(SHR(width, level), 1);
      switch (dim)
      {
         case DIM_1D:
            in.height = 1;
            in.num_slices = 1;
            break;
         case DIM_2D:
         case DIM_2D_MSAA:
            in.height = ad_max(SHR(height, level), 1);
            in.num_slices = 1;
            break;
         case DIM_3D:
            in.height = ad_max(SHR(height, level), 1);
            in.num_slices = ad_max(SHR(depth, level), 1);
            in.flags |= F_3D;
            break;
         case DIM_CUBEMAP:
            in.height = ad_max(SHR(height, level), 1);
            in.num_slices = ad_max(depth, 6);
            in.flags |= F_CUBE;
            break;
         case DIM_1D_ARRAY:
            in.height = 1;
            in.num_slices = depth;
            break;
         case DIM_2D_ARRAY:
         case DIM_2D_ARRAY_MSAA:
            in.height = ad_max(SHR(height, level), 1);
            in.num_slices = depth;
            break;
         default:
            break;
      }
      in.mip_level = level;
      if (level == 0)
         in.flags |= F_INPUT_IS_BASE;
      if (for_depth)
         in.flags |= F_DEPTH;
      if (for_scan)
         in.flags |= F_DISPLAY;
      surface_info(&in, out);
   }
}

/* the mip levels before mip_index, laid out from the first mip's start */
static uint32_t mip_offset(uint32_t format, uint32_t width, uint32_t height,
      uint32_t depth, uint32_t dim, uint32_t tile_mode, uint32_t swizzle,
      uint32_t aa, int32_t mip_index, uint32_t *phys_mip_addr,
      addrlib_surface_t *info)
{
   uint32_t offset = 0, prev_size = 0, last_tm = tile_mode;
   int32_t level;
   for (level = 1; level <= mip_index; level++)
   {
      uint32_t pad = 0;
      addrlib_surface_info(format, width, height, depth, dim, tile_mode, aa,
            (uint32_t)level, info, 0, 0);
      /* the swizzle from the mip pointer if macro tiled */
      if (phys_mip_addr && level == 1 && tm_macro(info->hwTileMode))
      {
         swizzle = *phys_mip_addr & 0x700;
         *phys_mip_addr &= ~0x700u;
      }
      if (tm_macro(last_tm) && !tm_macro(info->hwTileMode) && level > 1)
         pad = swizzle & 0xFFFF;
      pad += info->baseAlign ? (info->baseAlign - offset % info->baseAlign)
         % info->baseAlign : 0;
      offset = offset + pad + prev_size;
      last_tm = info->hwTileMode;
      prev_size = (uint32_t)info->surfSize;
   }
   return offset;
}

uint32_t addrlib_mip_offset(uint32_t format, uint32_t width, uint32_t height,
      uint32_t depth, uint32_t dim, uint32_t tile_mode, uint32_t swizzle,
      uint32_t aa, int32_t mip_index)
{
   addrlib_surface_t info;
   return mip_offset(format, width, height, depth, dim, tile_mode, swizzle,
         aa, mip_index, NULL, &info);
}

void addrlib_mip_slice_addr(uint32_t phys_addr, uint32_t phys_mip_addr,
      uint32_t format, uint32_t width, uint32_t height, uint32_t depth,
      uint32_t dim, uint32_t tile_mode, uint32_t swizzle, uint32_t aa,
      int32_t mip_index, int32_t slice_index, uint32_t *slice_offset,
      uint32_t *slice_size, int32_t *sub_slice)
{
   addrlib_surface_t info;
   uint32_t offset, base, slice;
   memset(&info, 0, sizeof(info));
   offset = mip_offset(format, width, height, depth, dim, tile_mode, swizzle,
         aa, mip_index, &phys_mip_addr, &info);
   if (mip_index == 0)
      addrlib_surface_info(format, width, height, depth, dim, tile_mode, aa,
            0, &info, 0, 0);
   /* the slice size by hand: pitch and height are aligned to the tiles */
   slice = info.pitch * info.height * info.bpp / 8;
   if (tm_thick(info.hwTileMode))
   {
      /* 4 slices interleaved */
      base = (uint32_t)(slice_index & ~3) * slice;
      *slice_size = slice * 4;
      *sub_slice = slice_index & 3;
   }
   else
   {
      base = (uint32_t)slice_index * slice;
      *slice_size = slice;
      *sub_slice = 0;
   }
   base += mip_index ? phys_mip_addr : phys_addr;
   *slice_offset = offset + base;
}

/* ---- pixel access */

static const uint32_t bank_swap_order[] = { 0, 1, 3, 2 };

#if defined(__GNUC__)
#define ADDR_INLINE static __inline__ __attribute__((always_inline))
#elif defined(_MSC_VER)
#define ADDR_INLINE static __forceinline
#else
#define ADDR_INLINE static INLINE
#endif

ADDR_INLINE uint32_t pixel_index(uint32_t x, uint32_t y, uint32_t z, uint32_t bpp,
      uint32_t tile_mode, uint32_t micro_tile_type)
{
   uint32_t b0, b1, b2, b3, b4, b5, b6 = 0, b7 = 0;
   if (micro_tile_type)
   {
      b0 = x & 1;
      b1 = y & 1;
      b2 = (x & 2) >> 1;
      b3 = (y & 2) >> 1;
      b4 = (x & 4) >> 2;
      b5 = (y & 4) >> 2;
   }
   else
   {
      b5 = (y & 4) >> 2;
      switch (bpp)
      {
         case 8:
            b0 = x & 1;
            b1 = (x & 2) >> 1;
            b2 = (x & 4) >> 2;
            b3 = (y & 2) >> 1;
            b4 = y & 1;
            break;
         case 0x10:
            b0 = x & 1;
            b1 = (x & 2) >> 1;
            b2 = (x & 4) >> 2;
            b3 = y & 1;
            b4 = (y & 2) >> 1;
            break;
         case 0x40:
            b0 = x & 1;
            b1 = y & 1;
            b2 = (x & 2) >> 1;
            b3 = (x & 4) >> 2;
            b4 = (y & 2) >> 1;
            break;
         case 0x80:
            b0 = y & 1;
            b1 = x & 1;
            b2 = (x & 2) >> 1;
            b3 = (x & 4) >> 2;
            b4 = (y & 2) >> 1;
            break;
         default: /* 32, 96 and any other */
            b0 = x & 1;
            b1 = (x & 2) >> 1;
            b2 = y & 1;
            b3 = (x & 4) >> 2;
            b4 = (y & 2) >> 1;
            break;
      }
   }
   if (tm_thick(tile_mode))
   {
      b6 = z & 1;
      b7 = (z & 2) >> 1;
   }
   return (b7 << 7) | (b6 << 6) | (b5 << 5) | (b4 << 4) | (b3 << 3)
      | (b2 << 2) | (b1 << 1) | b0;
}

uint32_t addrlib_pixel_index(uint32_t x, uint32_t y, uint32_t z, uint32_t bpp,
      uint32_t tile_mode, uint32_t micro_tile_type)
{
   return pixel_index(x, y, z, bpp, tile_mode, micro_tile_type);
}

/* two pipes, four banks */
#define PIPE_OF(x, y) ((((y) >> 3) ^ ((x) >> 3)) & 1)
#define BANK_OF(x, y) \
   (((((((y) >> 4) & 3) >> 1) | ((((y) >> 4) & 3) << 1)) ^ ((x) >> 3)) & 3)

uint32_t addrlib_addr_linear(uint32_t x, uint32_t y, uint32_t slice,
      uint32_t sample, uint32_t bpp, uint32_t pitch, uint32_t height,
      uint32_t num_slices)
{
   const uint32_t index = x + pitch * y + (slice + num_slices * sample)
      * height * pitch;
   return index * bpp / 8;
}

uint32_t addrlib_addr_micro(uint32_t x, uint32_t y, uint32_t slice,
      uint32_t bpp, uint32_t pitch, uint32_t height, uint32_t tile_mode,
      int is_depth)
{
   const uint32_t thickness = tile_mode == ADDR_TM_1D_TILED_THICK ? 4 : 1;
   const uint32_t micro_bytes = thickness * (((bpp << 6) + 7) >> 3);
   const uint32_t micro_offset = (uint32_t)(micro_bytes
         * (uint64_t)((x >> 3) + (pitch >> 3) * (y >> 3)));
   const uint32_t slice_bytes = (uint32_t)((height * (uint64_t)pitch
            * thickness * bpp + 7) / 8);
   const uint32_t slice_offset = slice_bytes * (slice / thickness);
   const uint32_t index = pixel_index(x, y, slice, bpp, tile_mode,
         is_depth ? 1 : 0);
   return ((bpp * index) >> 3) + micro_offset + slice_offset;
}

/* the macro tile's and slice's offset (in 64 bits uncached, 32 cached, as
 * they were), the element's, and the pipe and bank swizzled in */
static uint32_t macro_final(uint64_t tile_and_slice, uint32_t elem_offset,
      uint32_t pipe, uint32_t bank)
{
   const uint32_t swizzle_bits = M_BANKS_BITS + M_PIPES_BITS;
   const uint32_t low_mask = (1u << M_PIPE_INTERLEAVE_BITS) - 1;
   const uint32_t off = (uint32_t)(tile_and_slice >> swizzle_bits)
      + elem_offset;
   return ((off & ~low_mask) << swizzle_bits) | (off & low_mask)
      | (pipe << M_PIPE_INTERLEAVE_BITS)
      | (bank << (M_PIPES_BITS + M_PIPE_INTERLEAVE_BITS));
}


uint32_t addrlib_addr_macro(uint32_t x, uint32_t y, uint32_t slice,
      uint32_t sample, uint32_t bpp, uint32_t pitch, uint32_t height,
      uint32_t num_samples, uint32_t tile_mode, int is_depth,
      uint32_t pipe_swizzle, uint32_t bank_swizzle)
{
   const uint32_t thickness = tm_thickness(tile_mode);
   const uint32_t micro_bits = num_samples * bpp * (thickness * 64);
   const uint32_t micro_bytes = micro_bits >> 3;
   const uint32_t index = pixel_index(x, y, slice, bpp, tile_mode,
         is_depth ? 1 : 0);
   const uint32_t thick_bits = thickness == 4 ? 2 : 0;
   uint32_t elem, sample_slice = 0, splits = 1;
   uint32_t bank_pipe, pipe, bank, slice_in, mtp, mth, mtp_bits, mth_bits,
            macro_bytes, macro_offset, mx;
   uint64_t slice_bytes, slice_offset;
   if (is_depth)
      elem = num_samples * bpp * index + bpp * sample;
   else
      elem = bpp * index + sample * (num_samples == 1 ? micro_bits
            : ad_div(micro_bits, num_samples));
   if (num_samples > 1 && micro_bytes > M_SPLIT_SIZE)
   {
      const uint32_t per_slice = ad_div(M_SPLIT_SIZE,
            ad_div(micro_bytes, num_samples));
      uint32_t split_bits;
      splits = ad_div(num_samples, per_slice);
      num_samples = per_slice;
      split_bits = ad_div(micro_bits, splits);
      sample_slice = ad_div(elem, split_bits);
      elem = split_bits ? elem % split_bits : elem;
   }
   elem >>= 3;
   bank_pipe = PIPE_OF(x, y) + M_PIPES * BANK_OF(x, y);
   slice_in = slice;
   if (tm_thick_macro(tile_mode))
      slice_in >>= 2;
   bank_pipe ^= M_PIPES * sample_slice * ((M_BANKS >> 1) + 1)
      ^ (pipe_swizzle + M_PIPES * bank_swizzle
            + slice_in * addrlib_rotation(tile_mode));
   bank_pipe %= M_PIPES * M_BANKS;
   pipe = bank_pipe % M_PIPES;
   bank = bank_pipe / M_PIPES;
   slice_bytes = ((uint64_t)height * pitch * thickness * bpp * num_samples
         + 7) / 8;
   slice_offset = slice_bytes * ((sample_slice + splits * slice) >> thick_bits);
   mtp = MACRO_PITCH(tile_mode);
   mth = MACRO_HEIGHT(tile_mode);
   mtp_bits = MACRO_PITCH_BITS(tile_mode);
   mth_bits = MACRO_HEIGHT_BITS(tile_mode);
   macro_bytes = (num_samples * thickness * bpp * mth * mtp + 7) >> 3;
   mx = x >> mtp_bits;
   macro_offset = (mx + (pitch >> mtp_bits) * (y >> mth_bits)) * macro_bytes;
   if (tm_bank_swapped(tile_mode))
   {
      const uint32_t width = addrlib_bank_swapped_width(tile_mode, bpp,
            num_samples, pitch);
      bank ^= bank_swap_order[ad_div(mtp * mx, width) & (M_BANKS - 1)];
   }
   return macro_final(macro_offset + slice_offset, elem, pipe, bank);
}

/* the highest bit set; v is never 0 here */
static uint32_t high_bit(uint32_t v)
{
   uint32_t n = 0;
   while (v >>= 1)
      n++;
   return n;
}

/* the cached layout but for its pixel index table */
static void setup_fields(addrlib_cached_t *info, uint32_t slice,
      uint32_t sample, uint32_t bpp, uint32_t pitch, uint32_t height,
      uint32_t depth, uint32_t num_samples, uint32_t tile_mode, int is_depth,
      uint32_t pipe_swizzle, uint32_t bank_swizzle)
{
   info->slice = slice;
   info->sample = sample;
   info->bpp = bpp;
   info->pitch = pitch;
   info->height = height;
   info->depth = depth;
   info->numSamples = num_samples;
   info->tileMode = tile_mode;
   info->isDepth = is_depth;
   info->pipeSwizzle = pipe_swizzle;
   info->bankSwizzle = bank_swizzle;
   info->microTileThickness = tm_thickness(tile_mode);
   info->microTileBits = num_samples * bpp * (info->microTileThickness * 64);
   info->microTileBytes = info->microTileBits >> 3;
   info->microTileType = is_depth != 0 ? 1 : 0;
   info->rotation = addrlib_rotation(tile_mode);
   info->macroTilePitch = MACRO_PITCH(tile_mode);
   info->macroTileHeight = MACRO_HEIGHT(tile_mode);
   info->macroTilePitchBits = high_bit(info->macroTilePitch);
   info->macroTileHeightBits = high_bit(info->macroTileHeight);
   info->macroTilesPerRow = pitch / info->macroTilePitch;
   info->macroTileBytes = (num_samples * info->microTileThickness * bpp
         * info->macroTileHeight * info->macroTilePitch + 7) >> 3;
   info->sliceBytes = (uint32_t)((height * (uint64_t)pitch
            * info->microTileThickness * bpp * num_samples + 7) / 8);
   info->sliceIn = slice;
   if (tm_thick_macro(tile_mode))
      info->sliceIn >>= 2;
   if (tm_bank_swapped(tile_mode))
      info->bankSwapWidth = addrlib_bank_swapped_width(tile_mode, bpp,
            num_samples, pitch);
   info->pixelOffsetMul = is_depth ? num_samples * bpp : bpp;
   info->bytesPerPixel = info->pixelOffsetMul >> 3;
   info->c0 = pipe_swizzle + M_PIPES * bank_swizzle
      + info->sliceIn * info->rotation;
}

void addrlib_setup_cached(addrlib_cached_t *info, uint32_t slice,
      uint32_t sample, uint32_t bpp, uint32_t pitch, uint32_t height,
      uint32_t depth, uint32_t num_samples, uint32_t tile_mode, int is_depth,
      uint32_t pipe_swizzle, uint32_t bank_swizzle)
{
   uint32_t x, y, z;
   setup_fields(info, slice, sample, bpp, pitch, height, depth, num_samples,
         tile_mode, is_depth, pipe_swizzle, bank_swizzle);
   for (z = 0; z < 8; z++)
      for (y = 0; y < 8; y++)
         for (x = 0; x < 8; x++)
            info->microTilePixelIndexTable[x + y * 8 + z * 64] = (uint16_t)
               pixel_index(x, y, z, bpp, tile_mode, info->microTileType);
}

void addrlib_setup_cached_tiles(addrlib_cached_t *info, uint32_t slice,
      uint32_t bpp, uint32_t pitch, uint32_t height, uint32_t tile_mode,
      uint32_t pipe_swizzle, uint32_t bank_swizzle)
{
   uint32_t z;
   setup_fields(info, slice, 0, bpp, pitch, height, 1, 1, tile_mode, 0,
         pipe_swizzle, bank_swizzle);
   for (z = 0; z < 8; z++)
      info->microTilePixelIndexTable[z * 64] = (uint16_t)pixel_index(0, 0, z,
            bpp, tile_mode, info->microTileType);
}

uint32_t addrlib_addr_macro_cached(uint32_t x, uint32_t y,
      const addrlib_cached_t *info)
{
   uint32_t num_samples = info->numSamples;
   uint32_t offset = (uint32_t)info->microTilePixelIndexTable[(x & 7)
      + ((y & 7) << 3) + ((info->slice & 7) << 6)] * info->pixelOffsetMul;
   uint32_t sample_slice = 0, splits = 1;
   uint32_t bank_pipe, pipe, bank, mx;
   if (num_samples > 1 && info->microTileBytes > M_SPLIT_SIZE)
   {
      const uint32_t per_slice = ad_div(M_SPLIT_SIZE,
            ad_div(info->microTileBytes, num_samples));
      uint32_t split_bits;
      splits = ad_div(num_samples, per_slice);
      split_bits = ad_div(info->microTileBits, splits);
      sample_slice = ad_div(offset, split_bits);
      offset = split_bits ? offset % split_bits : offset;
   }
   offset >>= 3;
   bank_pipe = PIPE_OF(x, y) + M_PIPES * BANK_OF(x, y);
   bank_pipe ^= M_PIPES * sample_slice * ((M_BANKS >> 1) + 1) ^ info->c0;
   bank_pipe %= M_PIPES * M_BANKS;
   pipe = bank_pipe % M_PIPES;
   bank = bank_pipe / M_PIPES;
   mx = x >> info->macroTilePitchBits;
   if (tm_bank_swapped(info->tileMode))
      bank ^= bank_swap_order[ad_div(info->macroTilePitch * mx,
            info->bankSwapWidth) & (M_BANKS - 1)];
   return macro_final((uint32_t)((mx + (info->pitch >> info->macroTilePitchBits)
            * (y >> info->macroTileHeightBits)) * info->macroTileBytes
         + info->sliceBytes * ((sample_slice + splits * info->slice)
            / info->microTileThickness)), offset, pipe, bank);
}

uint32_t addrlib_addr_macro_cached_tm04(uint32_t x, uint32_t y,
      const addrlib_cached_t *info)
{
   const uint32_t offset = ((uint32_t)info->microTilePixelIndexTable[(x & 7)
         + ((y & 7) << 3) + ((info->slice & 7) << 6)] * info->pixelOffsetMul)
      >> 3;
   const uint32_t pipe = PIPE_OF(x, y) ^ (info->c0 & 1);
   const uint32_t bank = BANK_OF(x, y) ^ ((info->c0 >> 1) & 3);
   return macro_final((uint32_t)(((x >> info->macroTilePitchBits)
            + (info->pitch >> info->macroTilePitchBits)
            * (y >> info->macroTileHeightBits)) * info->macroTileBytes
         + info->sliceBytes * (info->slice / info->microTileThickness)),
         offset, pipe, bank);
}
