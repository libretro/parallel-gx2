/* A GX2ColorBuffer's and GX2DepthBuffer's registers (gx2_rt.h). C89. */

#include <string.h>

#include <retro_endianness.h>

#include "Cafe/HW/Latte/LatteAddrLib/latte_addrlib.h"
#include "gx2_surf.h"
#include "gx2_rt.h"

#define S_DIM        0x00
#define S_WIDTH      0x04
#define S_HEIGHT     0x08
#define S_DEPTH      0x0C
#define S_FORMAT     0x14
#define S_AA         0x18
#define S_IMAGE_PTR  0x24
#define S_MIP_PTR    0x2C
#define S_TILE_MODE  0x30
#define S_SWIZZLE    0x34
#define S_MIP_OFFSET 0x40
#define V_MIP        0x74
#define V_FIRST      0x78
#define V_SLICES     0x7C
#define C_SIZE       0x88
#define C_INFO       0x8C
#define C_VIEW       0x90
#define C_MASK       0x94
#define D_SIZE       0x90

#define TM_LINEAR_SPECIAL 16

static uint32_t rd(const uint8_t *s, uint32_t at)
{
   return retro_get_unaligned_32be((void*)(s + at));
}

static void wr(uint8_t *s, uint32_t at, uint32_t v)
{
   retro_set_unaligned_32be(s + at, v);
}

/* the view level's layout; the address library's flags off, as the C++
 * passed none */
static void level_info(const uint8_t *b, addrlib_surface_t *out)
{
   memset(out, 0, sizeof(*out));
   addrlib_surface_info(rd(b, S_FORMAT), rd(b, S_WIDTH), rd(b, S_HEIGHT),
         rd(b, S_DEPTH), rd(b, S_DIM), rd(b, S_TILE_MODE), rd(b, S_AA),
         rd(b, V_MIP), out, false, false);
}

/* CB_COLOR*_SIZE and DB_DEPTH_SIZE: the pitch in 8s, the area in 64s */
static uint32_t size_reg(const addrlib_surface_t *out)
{
   uint32_t area = (out->height * out->pitch) >> 6;
   return (((out->pitch >> 3) - 1) & 0x3FF) | (((area - 1) & 0xFFFFF) << 10);
}

uint32_t gx2rt_view(uint32_t first, uint32_t count)
{
   return (first & 0x7FF) | (((count + first - 1) & 0x7FF) << 13);
}

void gx2rt_color_regs(uint8_t *c)
{
   addrlib_surface_t out;
   uint32_t format = rd(c, S_FORMAT);
   uint32_t hw     = format & 0x3F;
   uint32_t high   = format & 0xF00;
   uint32_t info   = 0; /* no endian swap for any format */
   bool clamp      = false;
   bool integer    = (format & 0x100) != 0;
   level_info(c, &out);
   wr(c, C_SIZE, size_reg(&out));

   info |= hw << 2;
   info |= (uint32_t)out.hwTileMode << 8;
   switch (high)
   {
      case 0x000: clamp = true; break;
      case 0x100: info |= 4 << 12; break; /* integer */
      case 0x200: info |= 1 << 12; clamp = true; break; /* signed */
      case 0x300: info |= 5 << 12; break; /* integer, signed */
      case 0x400: info |= 6 << 12; clamp = true; break; /* srgb */
      case 0x800: info |= 7 << 12; break; /* float */
      default: break;
   }
   if (hw == 0x0C || hw == 0x1B) /* 5_5_5_1, 10_10_10_2 */
      info |= 2 << 16;
   else
      info &= ~(3u << 16);
   if (rd(c, S_AA) != 0)
      info |= 2 << 18;
   if (!integer)
      info |= gx2s_export_format(format) << 27; /* 0 full, 1 normalized */
   /* formats blending is not for: the blend bypass */
   if (integer || format == 0x11 || format == 0x811 || format == 0x81C)
   {
      info |= 1 << 22;
      clamp = false;
   }
   if (clamp)
      info |= 1 << 20;
   if (format & 0x800)
      info |= 1 << 25; /* the round mode */
   wr(c, C_INFO, info);

   wr(c, C_VIEW, rd(c, S_TILE_MODE) != TM_LINEAR_SPECIAL
         ? gx2rt_view(rd(c, V_FIRST), rd(c, V_SLICES)) : 0);
   wr(c, C_MASK, 0);
}

void gx2rt_depth_regs(uint8_t *d)
{
   addrlib_surface_t out;
   level_info(d, &out);
   wr(d, D_SIZE, size_reg(&out));
}

void gx2rt_color_base(const uint8_t *c, uint32_t *addr, uint32_t *xor_with)
{
   uint32_t mip     = rd(c, V_MIP);
   uint32_t tm      = rd(c, S_TILE_MODE);
   uint32_t swizzle = rd(c, S_SWIZZLE);
   *addr = rd(c, S_IMAGE_PTR);
   if (mip == 1)
      *addr = rd(c, S_MIP_PTR);
   else if (mip > 1)
   {
      /* past the 13 offsets the surface holds: its mips */
      *addr = rd(c, S_MIP_PTR);
      if (mip - 1 < GX2S_MIP_OFFSETS)
         *addr += rd(c, S_MIP_OFFSET + (mip - 1) * 4);
   }
   /* the swizzle off for the small mips */
   *xor_with = (tm >= 4 && tm != TM_LINEAR_SPECIAL
         && mip < ((swizzle >> 16) & 0xFF)) ? (swizzle & 0xFFFF) : 0;
}

uint32_t gx2rt_depth_info(const uint8_t *d)
{
   uint32_t info   = (rd(d, S_TILE_MODE) & 0xF) << 15;
   uint32_t format = rd(d, S_FORMAT);
   switch (format)
   {
      case 0x005: info |= 1; break; /* D16_UNORM */
      case 0x011: info |= 3; break; /* D24_S8_UNORM */
      case 0x80E: info |= 6; break; /* D32_FLOAT */
      case 0x81C: info |= 7; break; /* D32_S8_FLOAT */
      case 0x811: info |= 5; break; /* D24_S8_FLOAT */
      default: break;
   }
   return info;
}
