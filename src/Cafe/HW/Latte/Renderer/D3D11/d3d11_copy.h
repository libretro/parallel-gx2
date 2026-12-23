/* The Direct3D 11 renderer's copies between textures and reads of them.
 * C89.
 *
 * Direct3D copies a texture region only within one format family, where
 * Vulkan copies between any formats of the same texel size: Cemu copies
 * so (texture_copyImageSubData). Across families the texels' bits are
 * moved by a draw, read through an integer view of the source (an exact
 * float or unorm one where the family has no integer format) and written
 * through one of the destination; a block-compressed format and the
 * integer format of its block's size are copied as Direct3D allows.
 * Cemu's surface copy (surfaceCopy_copySurfaceWithFormatConversion) is
 * Vulkan's draw: a depth or colour source's red into a colour target's
 * red, or into a depth target's depth.
 *
 * A read of a texture's mip and slice into memory the CPU reads, started
 * and then asked after until the GPU has made it, with nothing waiting:
 * the memory is the staging texture's own, mapped, which a pool of them
 * keeps for the next read of the same format and size.
 *
 * Shaders are made with the module: none where a frame is drawn. All of it
 * on the thread that holds the context, which a copy leaves without the
 * bindings it had (d3d11_device_forget_bindings). */

#ifndef CEMU_D3D11_COPY_H
#define CEMU_D3D11_COPY_H

#include "d3d11_device.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct d3d11_copy d3d11_copy;

/* Its shaders compiled and made. NULL with a message in @err on failure. */
d3d11_copy *d3d11_copy_new(d3d11_device *d, char *err, size_t err_cap);
void d3d11_copy_free(d3d11_copy *c);

/* Whether the texels of formats @a and @b can be copied: the same family,
 * the same texel size where each has a raw layout here, or a compressed
 * format and the integer one of its block's size */
bool d3d11_copy_can(DXGI_FORMAT a, DXGI_FORMAT b);

/* A region's texels, bit for bit, from @src's mip and slice (a 3D
 * texture's depth slice) to @dst's: in texels of each (a block of a
 * compressed one is one texel of the other). False where the formats
 * cannot be copied so. */
bool d3d11_copy_texels(d3d11_copy *c, d3d11_texture *dst, uint32_t dst_mip, uint32_t dst_slice,
      uint32_t dst_x, uint32_t dst_y, d3d11_texture *src, uint32_t src_mip, uint32_t src_slice,
      uint32_t src_x, uint32_t src_y, uint32_t width, uint32_t height);

/* Cemu's surface copy: @width x @height of @src's red (its depth, for a
 * depth texture) into @dst's red, or its depth for a depth texture, from
 * the origin of each */
bool d3d11_copy_surface(d3d11_copy *c, d3d11_texture *dst, uint32_t dst_mip, uint32_t dst_slice,
      d3d11_texture *src, uint32_t src_mip, uint32_t src_slice, uint32_t width, uint32_t height);

/* @src's mip 0, slice 0, from its origin @src_w x @src_h, scaled into
 * @dst's mip 0 at (@dst_x, @dst_y) @dst_w x @dst_h, filtered linearly or
 * not: the frontend's picture (DrawBackbufferQuad). Colour only. */
bool d3d11_copy_blit(d3d11_copy *c, d3d11_texture *dst, uint32_t dst_x, uint32_t dst_y, uint32_t dst_w, uint32_t dst_h,
      d3d11_texture *src, uint32_t src_w, uint32_t src_h, bool linear);

/* ---- reads ---- */

typedef struct d3d11_readback
{
   int slot;              /* the pool's staging texture, -1 for none */
   uint32_t width, height;
   bool mapped;
} d3d11_readback;

/* The copy of @t's mip and slice (3D: its depth slice) started. False when
 * the pool has no staging texture free for it. */
bool d3d11_readback_start(d3d11_copy *c, d3d11_readback *r, d3d11_texture *t, uint32_t mip, uint32_t slice);
/* Whether the GPU has made it; never waits */
bool d3d11_readback_ready(d3d11_copy *c, d3d11_readback *r);
/* Its rows, @row_pitch octets apart: NULL while it is not ready, unless
 * @wait (the guest reading what it must have now), which waits for it */
const void *d3d11_readback_data(d3d11_copy *c, d3d11_readback *r, uint32_t *row_pitch, bool wait);
/* Its staging texture back to the pool */
void d3d11_readback_release(d3d11_copy *c, d3d11_readback *r);
/* Staging textures made so far (a read of a format and size the pool
 * holds makes none) */
uint32_t d3d11_copy_staging_made(const d3d11_copy *c);

#ifdef __cplusplus
}
#endif

#endif
