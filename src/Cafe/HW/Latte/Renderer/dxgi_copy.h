/* Copies of texels between DXGI formats by a draw, for the Direct3D
 * renderers. C89.
 *
 * Direct3D copies a texture region only within one format family, where
 * Vulkan copies between any formats of the same texel size: Cemu copies
 * so (texture_copyImageSubData). Across families the texels' bits are
 * moved by a draw, read through an integer view of the source (an exact
 * float or unorm one where the family has no integer format) and written
 * through one of the destination; a block-compressed format and the
 * integer format of its block's size are copied as Direct3D allows. This
 * is what both renderers share of it: which formats copy how, the stages
 * (GLSL, Vulkan's dialect, which rslc compiles for each) and their
 * constants. Each stage reads at its pixel the constants at binding 0 and
 * the source at binding 1 (an unsigned 2D array), 2 (a float 2D array, the
 * blit's sampler too), 3 (an unsigned 3D) or 4 (a float 3D). */

#ifndef CEMU_DXGI_COPY_H
#define CEMU_DXGI_COPY_H

#include <stddef.h>
#include <stdint.h>
#include "dxgi_format.h"

#ifdef __cplusplus
extern "C" {
#endif

enum dxgi_copy_stage
{
   DXGI_COPY_BITS_UINT = 0,   /* bits into an integer view */
   DXGI_COPY_BITS_FLOAT,      /* bits into a unorm or 11- and 10-bit float view */
   DXGI_COPY_TO_COLOUR,       /* a source's red (a depth's depth) into a colour's red */
   DXGI_COPY_TO_DEPTH,        /* a source's red into a depth target */
   DXGI_COPY_BLIT,            /* a region scaled into another, sampled */
   DXGI_COPY_PS_COUNT,
   DXGI_COPY_VS = DXGI_COPY_PS_COUNT   /* the full-target triangle */
};

/* The constants: rect the destination's origin (xy) and the source's (zw),
 * or for the blit the destination's origin and size; where the source's
 * slice (x) and whether it is 3D (y); src and dst each layout's kind,
 * channel count, order and widths (the blit: src the source region's
 * size); widths each layout's width of every shader channel */
typedef struct dxgi_copy_constants
{
   int32_t rect[4];
   int32_t where[4];
   uint32_t src[4];
   uint32_t dst[4];
   uint32_t widths[4];
} dxgi_copy_constants;

/* Whether formats @a and @b share a family (a copy the runtime makes) */
bool dxgi_copy_same_family(DXGI_FORMAT a, DXGI_FORMAT b);
/* A block-compressed format and an integer one of its block's size */
bool dxgi_copy_block_pair(DXGI_FORMAT a, DXGI_FORMAT b);
/* Whether the texels of @a and @b can be copied: the same family, the same
 * texel size where each has a raw layout here, or a block pair */
bool dxgi_copy_can(DXGI_FORMAT a, DXGI_FORMAT b);
/* The view a raw copy reads or writes @f's texels through: its family's
 * integer format, or itself (unorm, 11- and 10-bit float); UNKNOWN where
 * it has none */
DXGI_FORMAT dxgi_copy_raw_view(DXGI_FORMAT f);

/* A copy by a draw: its stage, constants, the views of each side and the
 * binding the source is read at */
typedef struct dxgi_copy_plan
{
   dxgi_copy_constants k;
   enum dxgi_copy_stage ps;
   DXGI_FORMAT src_view, dst_view;
   unsigned slot;
} dxgi_copy_plan;
/* The draw that moves @src's texels at (@src_x, @src_y) of its slice
 * @src_slice (a 3D texture's when @src3d) to @dst's at (@dst_x, @dst_y):
 * false where the two have no raw layouts of one size */
bool dxgi_copy_texels_plan(dxgi_copy_plan *p, DXGI_FORMAT dst, DXGI_FORMAT src, bool src3d, uint32_t src_slice,
      uint32_t dst_x, uint32_t dst_y, uint32_t src_x, uint32_t src_y);

/* A stage's GLSL (enum dxgi_copy_stage), malloc'd: free it. NULL on
 * failure. */
char *dxgi_copy_source(int stage, size_t *len);

#ifdef __cplusplus
}
#endif

#endif
