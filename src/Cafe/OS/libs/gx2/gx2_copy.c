/* GX2's surface copies (gx2_copy.h). C89. */

#include <retro_endianness.h>

#include "Cafe/HW/Latte/Core/LattePM4.h"
#include "Cafe/HW/Latte/LatteAddrLib/latte_addrlib.h"
#include "gx2_copy.h"

/* LattePM4.h's type 3 header, in C types */
#define PM4_T3(it, words) (0xC0000000u | ((uint32_t)(it) << 8) \
      | ((uint32_t)((words) - 1) << 16))

/* the GX2Surface (0x74 bytes) */
#define S_DIM        0x00
#define S_WIDTH      0x04
#define S_HEIGHT     0x08
#define S_DEPTH      0x0C
#define S_LEVELS     0x10
#define S_FORMAT     0x14
#define S_AA         0x18
#define S_RESFLAG    0x1C
#define S_IMAGE      0x24
#define S_MIP        0x2C
#define S_TILE_MODE  0x30
#define S_SWIZZLE    0x34
#define S_MIP_OFFSET 0x40
/* a color or depth buffer's view, after its surface */
#define B_VIEW_MIP    0x74
#define B_VIEW_SLICE  0x78
#define B_VIEW_SLICES 0x7C

#define RES_DEPTH (1u << 2)
#define RES_SCAN  (1u << 3)
#define TM_LINEAR_SPECIAL 16
#define MIP_OFFSETS 13

static uint32_t rd(const uint8_t *p, uint32_t at)
{
   return retro_get_unaligned_32be((void*)(p + at));
}

uint32_t gx2cp_mip_size(uint32_t size, uint32_t mip)
{
   /* the C++ shifted it signed: a size past 2^31 stayed below 1 */
   if ((size & 0x80000000u) || mip >= 32)
      return 1;
   size >>= mip;
   return size ? size : 1;
}

static void info(const uint8_t *s, uint32_t mip, addrlib_surface_t *out)
{
   uint32_t res = rd(s, S_RESFLAG);
   addrlib_surface_info(rd(s, S_FORMAT), rd(s, S_WIDTH), rd(s, S_HEIGHT),
         rd(s, S_DEPTH), rd(s, S_DIM), rd(s, S_TILE_MODE), rd(s, S_AA), mip,
         out, (res & RES_DEPTH) != 0, (res & RES_SCAN) != 0);
}

static uint32_t mip_addr(const uint8_t *s, uint32_t mip)
{
   if (mip == 0)
      return rd(s, S_IMAGE);
   if (mip == 1)
      return rd(s, S_MIP);
   return rd(s, S_MIP) + rd(s, S_MIP_OFFSET + (mip - 1) * 4);
}

static void side(gx2cp_side_t *out, const uint8_t *s, uint32_t mip,
      uint32_t slice, const addrlib_surface_t *info)
{
   uint32_t tm    = rd(s, S_TILE_MODE);
   out->addr      = mip_addr(s, mip);
   out->swizzle   = rd(s, S_SWIZZLE);
   out->format    = rd(s, S_FORMAT);
   out->pitch     = info->pitch;
   out->height    = info->height;
   out->slice     = slice;
   out->dim       = rd(s, S_DIM);
   out->tile_mode = tm == TM_LINEAR_SPECIAL ? tm : (uint32_t)info->hwTileMode;
   out->aa        = rd(s, S_AA);
}

int gx2cp_plan(gx2cp_t *copy, const uint8_t *src, uint32_t src_mip,
      uint32_t src_slice, const uint8_t *dst, uint32_t dst_mip,
      uint32_t dst_slice)
{
   addrlib_surface_t si;
   addrlib_surface_t di;
   uint32_t width  = gx2cp_mip_size(rd(dst, S_WIDTH), dst_mip);
   uint32_t height = gx2cp_mip_size(rd(dst, S_HEIGHT), dst_mip);
   if (width != gx2cp_mip_size(rd(src, S_WIDTH), src_mip)
         || height != gx2cp_mip_size(rd(src, S_HEIGHT), src_mip))
      return 0;
   /* a mip past the surface's (or the 13 mip offsets): there is none to
    * copy, where the C++ read past the offsets and broke into a debugger */
   if (src_mip >= rd(src, S_LEVELS) || src_mip > MIP_OFFSETS
         || dst_mip >= rd(dst, S_LEVELS) || dst_mip > MIP_OFFSETS)
      return 0;
   info(src, src_mip, &si);
   info(dst, dst_mip, &di);
   if (si.bpp != di.bpp)
      return 0;
   side(&copy->src, src, src_mip, src_slice, &si);
   side(&copy->dst, dst, dst_mip, dst_slice, &di);
   copy->width  = width;
   copy->height = height;
   copy->cpu    = rd(src, S_TILE_MODE) == TM_LINEAR_SPECIAL
         || rd(dst, S_TILE_MODE) == TM_LINEAR_SPECIAL;
   return 1;
}

static uint32_t side_words(uint32_t *out, const gx2cp_side_t *s)
{
   out[0] = s->addr;
   out[1] = s->swizzle;
   out[2] = s->format;
   out[3] = s->pitch;
   out[4] = s->height;
   out[5] = s->slice;
   out[6] = s->dim;
   out[7] = s->tile_mode;
   out[8] = s->aa;
   return 9;
}

uint32_t gx2cp_words(uint32_t *out, const gx2cp_t *copy)
{
   uint32_t n = 0;
   out[n++] = PM4_T3(IT_HLE_COPY_SURFACE_NEW, 4 + 9 * 2);
   out[n++] = 0;
   out[n++] = 0;
   out[n++] = copy->width;
   out[n++] = copy->height;
   n += side_words(out + n, &copy->src);
   n += side_words(out + n, &copy->dst);
   return n;
}

int gx2cp_whole_rect(const uint8_t *rect, const uint8_t *src)
{
   uint32_t left   = rd(rect, 0);
   uint32_t top    = rd(rect, 4);
   return left == 0 && top == 0
      && rd(rect, 8) - left == rd(src, S_WIDTH)
      && rd(rect, 12) - top == rd(src, S_HEIGHT);
}

int gx2cp_resolve(const uint8_t *cb, const uint8_t *dst, uint32_t dst_mip)
{
   uint32_t src_mip = rd(cb, B_VIEW_MIP);
   if (rd(cb, S_WIDTH) != rd(dst, S_WIDTH)
         || rd(cb, S_HEIGHT) != rd(dst, S_HEIGHT))
      return 0;
   if (gx2cp_mip_size(rd(dst, S_WIDTH), dst_mip)
         != gx2cp_mip_size(rd(cb, S_WIDTH), src_mip)
         || gx2cp_mip_size(rd(dst, S_HEIGHT), dst_mip)
         != gx2cp_mip_size(rd(cb, S_HEIGHT), src_mip))
      return 0;
   /* the hardware format, without the number type */
   return (rd(cb, S_FORMAT) & 0x3F) == (rd(dst, S_FORMAT) & 0x3F);
}

uint32_t gx2cp_depth_slices(const uint8_t *db, const uint8_t *dst)
{
   uint32_t slices = rd(db, B_VIEW_SLICES);
   uint32_t depth  = rd(db, S_DEPTH);
   if (rd(db, S_IMAGE) == rd(dst, S_IMAGE))
      return 0; /* in place: nothing to copy */
   if (depth == 0)
      depth = 1;
   if (slices == 0)
      slices = 1;
   /* a count past the surface's depth would queue a copy for each */
   return slices < depth ? slices : depth;
}
