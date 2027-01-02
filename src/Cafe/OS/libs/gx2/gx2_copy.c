/* GX2's surface copies (gx2_copy.h). C89. */

#include <string.h>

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

/* the addresses past which the cached macro tile layout, at the cost of
 * working it out (some 110 addresses' worth), pays */
#define CACHED_FROM 256

/* a side's addresses: its kind, and the cached macro tile layout */
typedef struct
{
   addrlib_cached_t cached;
   const gx2cp_mem_t *mem;
   uint32_t bpp;
   uint32_t pipe;
   uint32_t bank;
   uint32_t linear_slice; /* the pixels before the slice, in a linear one */
   int kind; /* 0 linear, 1 micro, 2 2D thin1, 3 other macro, 4 macro for
              * too few addresses to cache */
} side_addr_t;

static void side_setup(side_addr_t *a, const gx2cp_mem_t *m, uint32_t bpp,
      uint32_t addresses)
{
   uint32_t tm = m->tile_mode == TM_LINEAR_SPECIAL ? 0 : m->tile_mode;
   a->mem  = m;
   a->bpp  = bpp;
   a->pipe = (m->swizzle >> 8) & 1;
   a->bank = (m->swizzle >> 9) & 3;
   /* addrlib_addr_linear at sample 0, in line */
   a->linear_slice = m->slice * m->height * m->pitch;
   if (tm <= 1)
      a->kind = 0;
   else if (tm <= 3)
      a->kind = 1;
   else if (addresses < CACHED_FROM)
      a->kind = 4;
   else
   {
      a->kind = tm == 4 ? 2 : 3;
      memset(&a->cached, 0, sizeof(a->cached));
      addrlib_setup_cached(&a->cached, m->slice, 0, bpp, m->pitch,
            m->height, 1, 1, tm, 0, (m->swizzle >> 8) & 1,
            (m->swizzle >> 9) & 3);
   }
}

/* 2D thin1 to 2D thin1: a micro tile (no more than the 256 byte group) a
 * copy of a size fixed for each bit depth, at one offset for both where
 * the layouts match; the layouts in locals, as the copies could write over
 * the structs */
/* 2D thin1 to 2D thin1: a micro tile (no more than the 256 byte group) a
 * copy of a size fixed for each bit depth, the tiles' addresses from a
 * layout cached for them alone (no pixel index table to work out), one for
 * both where the layouts match */
#define COPY_TILES(name, BPP) \
static void name(const gx2cp_mem_t *src, const gx2cp_mem_t *dst, \
      uint32_t width, uint32_t height) \
{ \
   addrlib_cached_t sc; \
   addrlib_cached_t dc; \
   uint8_t *in    = src->data; \
   uint8_t *out   = dst->data; \
   const int same = src->slice == dst->slice \
      && src->swizzle == dst->swizzle && src->height == dst->height \
      && src->pitch == dst->pitch; \
   uint32_t y; \
   addrlib_setup_cached_tiles(&sc, src->slice, BPP, src->pitch, \
         src->height, 4, (src->swizzle >> 8) & 1, (src->swizzle >> 9) & 3); \
   if (!same) \
      addrlib_setup_cached_tiles(&dc, dst->slice, BPP, dst->pitch, \
            dst->height, 4, (dst->swizzle >> 8) & 1, \
            (dst->swizzle >> 9) & 3); \
   for (y = 0; y < height; y += 8) \
   { \
      uint32_t x; \
      for (x = 0; x < width; x += 8) \
      { \
         const uint32_t o = addrlib_addr_macro_cached_tm04(x, y, &sc); \
         memcpy(out + (same ? o : addrlib_addr_macro_cached_tm04(x, y, \
                     &dc)), in + o, BPP / 8 * 64); \
      } \
   } \
}

COPY_TILES(tiles_8, 8)
COPY_TILES(tiles_16, 16)
COPY_TILES(tiles_32, 32)

#define SIDE_ADDR(a, x, y) \
   ((a)->kind == 0 ? ((x) + (a)->mem->pitch * (y) + (a)->linear_slice) \
         * (a)->bpp / 8 \
    : (a)->kind == 1 ? addrlib_addr_micro(x, y, (a)->mem->slice, (a)->bpp, \
         (a)->mem->pitch, (a)->mem->height, (a)->mem->tile_mode, 0) \
    : (a)->kind == 2 ? addrlib_addr_macro_cached_tm04(x, y, &(a)->cached) \
    : (a)->kind == 3 ? addrlib_addr_macro_cached(x, y, &(a)->cached) \
    : addrlib_addr_macro(x, y, (a)->mem->slice, 0, (a)->bpp, \
         (a)->mem->pitch, (a)->mem->height, 1, (a)->mem->tile_mode, 0, \
         (a)->pipe, (a)->bank))

/* the copy of one bit depth, block by block */
#define COPY_BPP(name, BYTES) \
static void name(const side_addr_t *sa, const side_addr_t *da, \
      uint32_t width, uint32_t height) \
{ \
   uint8_t *in  = sa->mem->data; \
   uint8_t *out = da->mem->data; \
   uint32_t y; \
   for (y = 0; y < height; y++) \
   { \
      uint32_t x; \
      for (x = 0; x < width; x++) \
         memcpy(out + SIDE_ADDR(da, x, y), in + SIDE_ADDR(sa, x, y), BYTES); \
   } \
}

COPY_BPP(copy_8, 1)
COPY_BPP(copy_16, 2)
COPY_BPP(copy_32, 4)
COPY_BPP(copy_64, 8)
COPY_BPP(copy_128, 16)

/* the copy block by block, its frame (the cached layouts) apart from the
 * tile copies' */
static void copy_blocks(const gx2cp_mem_t *src, const gx2cp_mem_t *dst,
      uint32_t width, uint32_t height, uint32_t bpp)
{
   side_addr_t sa;
   side_addr_t da;
   side_setup(&sa, src, bpp, width * height);
   side_setup(&da, dst, bpp, width * height);
   switch (bpp)
   {
      case 8:   copy_8(&sa, &da, width, height); break;
      case 16:  copy_16(&sa, &da, width, height); break;
      case 32:  copy_32(&sa, &da, width, height); break;
      case 64:  copy_64(&sa, &da, width, height); break;
      default:  copy_128(&sa, &da, width, height); break;
   }
}

void gx2cp_software(const gx2cp_mem_t *src, const gx2cp_mem_t *dst,
      uint32_t width, uint32_t height, uint32_t bpp)
{
   if (bpp != 8 && bpp != 16 && bpp != 32 && bpp != 64 && bpp != 128)
      return;
   if (src->tile_mode == 4 && dst->tile_mode == 4 && (width & 7) == 0
         && (height & 7) == 0 && bpp <= 32)
   {
      if (bpp == 8)
         tiles_8(src, dst, width, height);
      else if (bpp == 16)
         tiles_16(src, dst, width, height);
      else
         tiles_32(src, dst, width, height);
      return;
   }
   copy_blocks(src, dst, width, height, bpp);
}