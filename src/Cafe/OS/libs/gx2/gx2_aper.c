/* GX2's tiling apertures (gx2_aper.h). C89. */

#include <string.h>

#include <retro_endianness.h>

#include "gx2_surf.h"
#include "gx2_aper.h"

/* the GX2Surface */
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

#define RES_DEPTH (1u << 2)
#define RES_SCAN  (1u << 3)

static uint32_t rd(const uint8_t *p, uint32_t at)
{
   return retro_get_unaligned_32be((void*)(p + at));
}

static void info(const uint8_t *s, uint32_t mip, addrlib_surface_t *out)
{
   uint32_t res = rd(s, S_RESFLAG);
   memset(out, 0, sizeof(*out));
   addrlib_surface_info(rd(s, S_FORMAT), rd(s, S_WIDTH), rd(s, S_HEIGHT),
         rd(s, S_DEPTH), rd(s, S_DIM), rd(s, S_TILE_MODE), rd(s, S_AA), mip,
         out, (res & RES_DEPTH) != 0, (res & RES_SCAN) != 0);
}

/* a mip's size: at least 1 */
static uint32_t mip_size(uint32_t size, uint32_t mip)
{
   size >>= mip;
   return size ? size : 1;
}

static int mip_ok(const uint8_t *s, uint32_t mip)
{
   return mip < rd(s, S_LEVELS) && mip <= GX2S_MIP_OFFSETS;
}

uint32_t gx2ap_size(const uint8_t *s, uint32_t mip)
{
   addrlib_surface_t si;
   uint32_t rows;
   if (!mip_ok(s, mip))
      return 0;
   info(s, 0, &si);
   rows = (mip_size(rd(s, S_HEIGHT), mip) + 3) & ~3u;
   return (uint32_t)(((uint64_t)si.pitch * rows
         * gx2s_format_bits(rd(s, S_FORMAT)) + 7) / 8);
}

uint32_t gx2ap_place(const gx2ap_table_t *t, uint32_t size)
{
   uint32_t at = 0;
   for (;;)
   {
      uint32_t next = 0xFFFFFFFFu;
      int      free = 1;
      int32_t  i;
      at = (at + 0xFFF) & ~0xFFFu;
      /* in 64 bits: a size near 4 G wrapped to fit */
      if ((uint64_t)at + size >= GX2AP_AREA_SIZE)
         return 0;
      for (i = 0; i < t->count; i++)
      {
         uint32_t start = t->ap[i].addr - GX2AP_AREA_ADDR;
         uint32_t end   = start + t->ap[i].size;
         if (at < end && at + size >= start)
         {
            free = 0;
            if (end < next)
               next = end;
         }
      }
      if (free)
         return at + GX2AP_AREA_ADDR;
      at = next;
   }
}

int gx2ap_add(gx2ap_table_t *t, uint32_t addr, uint32_t size,
      uint32_t handle, uint32_t endian, const uint8_t *surface,
      uint32_t slice, uint32_t mip)
{
   gx2ap_t *ap;
   if (t->count >= GX2AP_MAX)
      return 0;
   ap         = &t->ap[t->count++];
   ap->addr   = addr;
   ap->size   = size;
   ap->handle = handle;
   ap->endian = endian;
   memcpy(ap->surface, surface, sizeof(ap->surface));
   ap->slice  = slice;
   ap->mip    = mip;
   return 1;
}

int32_t gx2ap_find(const gx2ap_table_t *t, uint32_t handle)
{
   int32_t i;
   for (i = 0; i < t->count; i++)
      if (t->ap[i].handle == handle)
         return i;
   return -1;
}

void gx2ap_remove(gx2ap_table_t *t, int32_t index)
{
   if (index < 0 || index >= t->count)
      return;
   if (index + 1 < t->count)
      t->ap[index] = t->ap[t->count - 1];
   t->count--;
}

int gx2ap_plan(gx2ap_copy_t *c, const gx2ap_t *ap)
{
   addrlib_surface_t si;
   const uint8_t *s = ap->surface;
   uint32_t swizzle = rd(s, S_SWIZZLE);
   uint32_t mip     = ap->mip;
   int      step;
   if (!mip_ok(s, mip))
      return 0;
   info(s, mip, &si);
   c->format     = rd(s, S_FORMAT);
   c->dim        = rd(s, S_DIM);
   c->levels     = rd(s, S_LEVELS);
   c->swizzle    = swizzle;
   c->image_addr = rd(s, S_IMAGE);
   c->mip_addr   = rd(s, S_MIP);
   c->pitch      = si.pitch;
   c->height     = si.height;
   c->depth      = si.depth ? si.depth : 1;
   c->bpp        = si.bpp;
   c->tile_mode  = (uint32_t)si.hwTileMode;
   c->width_px   = (int32_t)mip_size(rd(s, S_WIDTH), mip);
   c->height_px  = (int32_t)mip_size(rd(s, S_HEIGHT), mip);
   c->compressed = gx2s_is_compressed(c->format);
   step          = c->compressed ? 4 : 1;
   c->width      = c->width_px / step;
   c->rows       = c->height_px / step;
   if (mip == 0)
      c->out_addr = c->image_addr;
   else if (mip == 1)
      c->out_addr = c->mip_addr;
   else
      c->out_addr = c->mip_addr + rd(s, S_MIP_OFFSET + (mip - 1) * 4);
   /* the texture loader's loops start at the base image: for a mip the
    * C++ copied the mip's pixels over the base image's */
   c->fast = mip == 0 && c->tile_mode == 4 && c->bpp == 32 && !c->compressed;
   /* the bit depths and tile modes copied */
   if (c->bpp != 8 && c->bpp != 16 && c->bpp != 32 && c->bpp != 64
         && c->bpp != 128)
      return 0;
   if (!c->fast && c->tile_mode > 4 && c->tile_mode != 7)
      return 0;
   memset(&c->cached, 0, sizeof(c->cached));
   addrlib_setup_cached(&c->cached, ap->slice, 0, c->bpp, si.pitch,
         si.height, si.depth, 1, c->tile_mode, 0, (swizzle >> 8) & 1,
         (swizzle >> 9) & 3);
   return 1;
}

/* the pixel addresses of each tile mode */
#define ADDR_LINEAR(x, y, ci) addrlib_addr_linear(x, y, (ci)->slice, 0, \
      (ci)->bpp, (ci)->pitch, (ci)->height, (ci)->depth)
#define ADDR_MICRO(x, y, ci) addrlib_addr_micro(x, y, (ci)->slice, \
      (ci)->bpp, (ci)->pitch, (ci)->height, (ci)->tileMode, 0)
#define ADDR_TM04(x, y, ci) addrlib_addr_macro_cached_tm04(x, y, ci)
#define ADDR_MACRO(x, y, ci) addrlib_addr_macro_cached(x, y, ci)

/* the copy of one bit depth, tile mode and direction: the window's rows
 * in order, 8 bits a pixel read at x ^ 8, y ^ 2 as the C++ had it */
#define RETILE(name, BYTES, ADDR, WRITE) \
static void name(const gx2ap_copy_t *c, uint8_t *ap, uint8_t *surf) \
{ \
   const addrlib_cached_t *ci = &c->cached; \
   const uint32_t pitch = c->pitch; \
   const int32_t width = c->width; \
   const int32_t rows = c->rows; \
   int32_t y; \
   for (y = 0; y < rows; y++) \
   { \
      uint8_t *in = ap + (uint32_t)y * pitch * BYTES; \
      int32_t x; \
      for (x = 0; x < width; x++) \
      { \
         uint8_t *out = surf + ADDR((uint32_t)x, (uint32_t)y, ci); \
         if (BYTES == 1) \
            in = ap + ((uint32_t)(x ^ 8) + (uint32_t)(y ^ 2) * pitch); \
         if (WRITE) \
            memcpy(out, in, BYTES); \
         else \
            memcpy(in, out, BYTES); \
         if (BYTES != 1) \
            in += BYTES; \
      } \
   } \
}

#define RETILE_MODE(mode, BYTES, ADDR) \
   RETILE(read_##mode##_##BYTES, BYTES, ADDR, 0) \
   RETILE(write_##mode##_##BYTES, BYTES, ADDR, 1)

#define RETILE_BPP(BYTES) \
   RETILE_MODE(linear, BYTES, ADDR_LINEAR) \
   RETILE_MODE(micro, BYTES, ADDR_MICRO) \
   RETILE_MODE(tm04, BYTES, ADDR_TM04) \
   RETILE_MODE(macro, BYTES, ADDR_MACRO)

RETILE_BPP(1)
RETILE_BPP(2)
RETILE_BPP(4)
RETILE_BPP(8)
RETILE_BPP(16)

typedef void (*retile_t)(const gx2ap_copy_t *, uint8_t *, uint8_t *);

#define RETILE_ROW(dir, BYTES) \
   { dir##_linear_##BYTES, dir##_micro_##BYTES, dir##_tm04_##BYTES, \
      dir##_macro_##BYTES }

/* [write][bit depth][tile mode] */
static const retile_t retiles[2][5][4] = {
   { RETILE_ROW(read, 1), RETILE_ROW(read, 2), RETILE_ROW(read, 4),
      RETILE_ROW(read, 8), RETILE_ROW(read, 16) },
   { RETILE_ROW(write, 1), RETILE_ROW(write, 2), RETILE_ROW(write, 4),
      RETILE_ROW(write, 8), RETILE_ROW(write, 16) }
};

void gx2ap_copy(const gx2ap_copy_t *c, uint8_t *aperture, uint8_t *surface,
      int write)
{
   uint32_t b;
   uint32_t m;
   switch (c->bpp)
   {
      case 8:   b = 0; break;
      case 16:  b = 1; break;
      case 32:  b = 2; break;
      case 64:  b = 3; break;
      case 128: b = 4; break;
      default:  return;
   }
   switch (c->tile_mode)
   {
      case 0: case 1: m = 0; break;
      case 2: case 3: m = 1; break;
      case 4:         m = 2; break;
      case 7:         m = 3; break;
      default:        return;
   }
   retiles[write ? 1 : 0][b][m](c, aperture, surface);
}
