/* The Direct3D 12 renderer's copies between textures by a draw. C89.
 *
 * What the Direct3D 11 renderer's d3d11_copy does, as dxgi_copy plans it:
 * a region's texels bit for bit between any two formats of one texel size
 * (the runtime's copy within a family and between a compressed format and
 * the integer one of its block's size, a draw across families); Cemu's
 * surface copy, a source's red into a colour's red or a depth target's
 * depth; the frontend's picture, a region scaled into place. Every
 * pipeline a copy can take - each stage for each format it can write - is
 * made with the module: none where a frame is drawn. A copy's draw leaves
 * the list without what the renderer bound (d3d12_device_forget_bindings).
 * All of it on the thread that records. */

#ifndef CEMU_D3D12_COPY_H
#define CEMU_D3D12_COPY_H

#include "d3d12_texture.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct d3d12_copy d3d12_copy;

/* Its stages compiled and its pipelines made. NULL with a message in @err
 * on failure. */
d3d12_copy *d3d12_copy_new(d3d12_device *d, char *err, size_t err_cap);
void d3d12_copy_free(d3d12_copy *c);
/* The pipelines made (a format the device cannot write has none) */
uint32_t d3d12_copy_pipelines(const d3d12_copy *c);

/* A region's texels, bit for bit, from @src's mip and slice (a 3D
 * texture's depth slice) to @dst's: in texels of each (a block of a
 * compressed one is one texel of the other). False where the formats
 * cannot be copied so. */
bool d3d12_copy_texels(d3d12_copy *c, d3d12_texture *dst, uint32_t dst_mip, uint32_t dst_slice,
      uint32_t dst_x, uint32_t dst_y, d3d12_texture *src, uint32_t src_mip, uint32_t src_slice,
      uint32_t src_x, uint32_t src_y, uint32_t width, uint32_t height);

/* Cemu's surface copy: @width x @height of @src's red (its depth, for a
 * depth texture) into @dst's red, or its depth for a depth texture, from
 * the origin of each */
bool d3d12_copy_surface(d3d12_copy *c, d3d12_texture *dst, uint32_t dst_mip, uint32_t dst_slice,
      d3d12_texture *src, uint32_t src_mip, uint32_t src_slice, uint32_t width, uint32_t height);

/* @src's mip 0, slice 0, from its origin @src_w x @src_h, scaled into
 * @dst's mip 0 at (@dst_x, @dst_y) @dst_w x @dst_h, filtered linearly or
 * not: the frontend's picture. Colour only. */
bool d3d12_copy_blit(d3d12_copy *c, d3d12_texture *dst, uint32_t dst_x, uint32_t dst_y, uint32_t dst_w, uint32_t dst_h,
      d3d12_texture *src, uint32_t src_w, uint32_t src_h, bool linear);

#ifdef __cplusplus
}
#endif

#endif
