#ifndef GX2_COPY_H
#define GX2_COPY_H

/* GX2's surface copies: what GX2CopySurface, GX2CopySurfaceEx,
 * GX2ResolveAAColorBuffer and GX2ConvertDepthBufferToTextureSurface copy,
 * on the guest's surfaces, and the words of a copy the GPU does (C89). */

#include <stdint.h>
#include <retro_common_api.h>

RETRO_BEGIN_DECLS

/* one side of a copy, as the HLE copy command and the CPU copy take it */
typedef struct
{
   uint32_t addr;      /* the mip's guest address */
   uint32_t swizzle;
   uint32_t format;
   uint32_t pitch;     /* the mip's, from the surface's address layout */
   uint32_t height;
   uint32_t slice;
   uint32_t dim;
   uint32_t tile_mode; /* the hardware's, or GX2's linear special */
   uint32_t aa;
} gx2cp_side_t;

typedef struct
{
   gx2cp_side_t src;
   gx2cp_side_t dst;
   uint32_t width;
   uint32_t height;
   int cpu;            /* linear special on either side: done on the CPU */
} gx2cp_t;

#define GX2CP_WORDS 23

/* a mip's width or height: at least 1, 1 for a size past 2^31 or a mip
 * past 31 */
uint32_t gx2cp_mip_size(uint32_t size, uint32_t mip);
/* the copy of a surface's mip and slice to another's; 0 for none (mips of
 * other sizes or pixels of other sizes, a mip past the surface's) */
int gx2cp_plan(gx2cp_t *copy, const uint8_t *src, uint32_t src_mip,
      uint32_t src_slice, const uint8_t *dst, uint32_t dst_mip,
      uint32_t dst_slice);
/* the HLE copy command of a copy the GPU does */
uint32_t gx2cp_words(uint32_t *out, const gx2cp_t *copy);

/* GX2CopySurfaceEx's rect (left, top, right, bottom): whether it is the
 * whole of the source surface, the one case it copies */
int gx2cp_whole_rect(const uint8_t *rect, const uint8_t *src);
/* whether GX2ResolveAAColorBuffer copies the color buffer's view to dst's
 * mip: surfaces of one size and hardware format */
int gx2cp_resolve(const uint8_t *color_buffer, const uint8_t *dst,
      uint32_t dst_mip);
/* the slices GX2ConvertDepthBufferToTextureSurface copies: its view's, at
 * least 1, none past the surface's depth; 0 for one converted in place */
uint32_t gx2cp_depth_slices(const uint8_t *depth_buffer, const uint8_t *dst);

/* one side of a copy in memory, for the CPU copy: tile mode the hardware's
 * (16, GX2's linear special, as linear) */
typedef struct
{
   uint8_t *data;
   uint32_t height;
   uint32_t pitch;
   uint32_t depth;
   uint32_t slice;
   uint32_t swizzle;
   uint32_t tile_mode;
} gx2cp_mem_t;

/* the CPU copy of width by height blocks of bpp bits from src to dst;
 * nothing for a bit depth past 8, 16, 32, 64 and 128 */
void gx2cp_software(const gx2cp_mem_t *src, const gx2cp_mem_t *dst,
      uint32_t width, uint32_t height, uint32_t bpp);

RETRO_END_DECLS

#endif
