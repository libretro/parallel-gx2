/* The deko3d renderer's textures. C89.
 *
 * A texture is a deko3d image in the device's image memory (dk_device.h),
 * made once with its layout; its views are DkImageViews over it, those that
 * are sampled with a descriptor of their own. Texels are uploaded through
 * the data ring and copied in by the GPU; clears are the 3D engine's on the
 * slice bound as the target; copies between textures are the 2D engine's
 * (a format to itself, a raw one of the texel's size between formats of a
 * size); a read of a texture goes into the device's readback block, its
 * data there once the GPU is past it, never waited for but where the guest
 * must have it now. Cube maps are 2D arrays of their faces viewed as cube
 * arrays, as the core holds them. Allocates nothing past the device's. */

#ifndef CEMU_DK_TEXTURE_H
#define CEMU_DK_TEXTURE_H

#include "dk_device.h"

#ifdef __cplusplus
extern "C" {
#endif

enum dk_dim
{
   DK_DIM_1D = 0,
   DK_DIM_2D,
   DK_DIM_2D_ARRAY,
   DK_DIM_3D,
   DK_DIM_CUBE_ARRAY
};

typedef struct dk_texture
{
   DkImage image;
   DkImageFormat format;
   enum dk_dim dim;
   uint32_t width, height, depth;   /* depth: a 3D one's, or the layers */
   uint32_t mips;
   uint32_t granule;                /* its image memory's, ~0 none */
   bool made;
   bool depth_target;
   bool render_target;
} dk_texture;

/* @t made: @depth slices (3D) or layers. False where the format is none,
 * memory is short, or the size is not one deko3d makes. */
bool dk_texture_make(dk_device *d, dk_texture *t, enum dk_dim dim, DkImageFormat format,
      uint32_t width, uint32_t height, uint32_t depth, uint32_t mips);
/* Its memory handed out again once the GPU is done with it */
void dk_texture_free(dk_device *d, dk_texture *t);

/* A view of @mip_count mips from @first_mip and @layer_count layers from
 * @first_layer (a 3D one's are its slices: all of them), in @format (None:
 * the texture's own), of the stencil where @stencil (a depth-stencil one) */
void dk_texture_view(const dk_texture *t, DkImageView *out, enum dk_dim dim, DkImageFormat format,
      uint32_t first_mip, uint32_t mip_count, uint32_t first_layer, uint32_t layer_count, bool stencil);

/* Texels of @mip's @layer (a 3D one's slice) from @data, rows @pitch
 * octets apart (rows of blocks, compressed), through the data ring */
bool dk_texture_upload(dk_device *d, dk_texture *t, uint32_t mip, uint32_t layer, const void *data,
      uint32_t pitch, uint32_t size);
void dk_texture_clear_color(dk_device *d, dk_texture *t, uint32_t mip, uint32_t layer, const float rgba[4]);
void dk_texture_clear_depth(dk_device *d, dk_texture *t, uint32_t mip, uint32_t layer, bool depth, bool stencil,
      float depth_value, uint8_t stencil_value);
/* A rectangle of texels between two textures, @dst's own format or a raw
 * one of the texel's size: false where the two cannot be copied so */
bool dk_texture_copy(dk_device *d, dk_texture *dst, uint32_t dst_mip, uint32_t dst_layer, uint32_t dst_x, uint32_t dst_y,
      dk_texture *src, uint32_t src_mip, uint32_t src_layer, uint32_t src_x, uint32_t src_y,
      uint32_t width, uint32_t height);
/* @src's mip and layer scaled into a rectangle of @dst's (the 2D engine,
 * filtered where @linear) */
void dk_texture_blit(dk_device *d, dk_texture *dst, uint32_t dst_x, uint32_t dst_y, uint32_t dst_w, uint32_t dst_h,
      dk_texture *src, uint32_t src_mip, uint32_t src_layer, uint32_t src_w, uint32_t src_h, bool linear);

/* The size of @mip of the texture, at least 1 */
uint32_t dk_texture_mip_width(const dk_texture *t, uint32_t mip);
uint32_t dk_texture_mip_height(const dk_texture *t, uint32_t mip);

/* ---- reads ---- */

/* A read of a texture: where its texels go, and the value they are there
 * at */
typedef struct dk_readback
{
   uint32_t offset, size, pitch;
   uint64_t value;
   bool started;
} dk_readback;

typedef struct dk_readbacks
{
   DkMemBlock block;
   unsigned char *cpu;
   DkGpuAddr gpu;
   granule_heap heap;
} dk_readbacks;

/* The readback block, of @size octets */
bool dk_readbacks_init(dk_device *d, dk_readbacks *r, uint32_t size);
void dk_readbacks_free(dk_readbacks *r);
/* @mip's @layer of @t copied into the block: false where it has no room */
bool dk_readback_start(dk_device *d, dk_readbacks *r, dk_readback *rb, dk_texture *t, uint32_t mip, uint32_t layer);
bool dk_readback_ready(dk_device *d, const dk_readback *rb);
/* The texels, rows of @pitch octets: waited for where @wait (submitting
 * where the read is not yet), NULL where not ready */
const void *dk_readback_data(dk_device *d, dk_readbacks *r, dk_readback *rb, uint32_t *pitch, bool wait);
void dk_readback_release(dk_device *d, dk_readbacks *r, dk_readback *rb);

#ifdef __cplusplus
}
#endif

#endif
