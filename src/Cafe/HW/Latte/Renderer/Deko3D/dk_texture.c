/* The deko3d renderer's textures (dk_texture.h). C89. */

#include <string.h>

#include "dk_texture.h"
#include "dk_format.h"

#define READBACK_GRANULE 65536u

static DkImageType image_type(enum dk_dim dim)
{
   switch (dim)
   {
      case DK_DIM_1D:         return DkImageType_1D;
      case DK_DIM_2D_ARRAY:   return DkImageType_2DArray;
      case DK_DIM_3D:         return DkImageType_3D;
      case DK_DIM_CUBE_ARRAY: return DkImageType_2DArray;
      default:                return DkImageType_2D;
   }
}

static DkImageType view_type(enum dk_dim dim)
{
   return dim == DK_DIM_CUBE_ARRAY ? DkImageType_CubemapArray : image_type(dim);
}

uint32_t dk_texture_mip_width(const dk_texture *t, uint32_t mip)
{
   uint32_t w = t->width >> mip;
   return w ? w : 1;
}

uint32_t dk_texture_mip_height(const dk_texture *t, uint32_t mip)
{
   uint32_t h = t->height >> mip;
   return h ? h : 1;
}

static uint32_t mip_depth(const dk_texture *t, uint32_t mip)
{
   uint32_t z;
   if (t->dim != DK_DIM_3D)
      return t->depth;
   z = t->depth >> mip;
   return z ? z : 1;
}

bool dk_texture_make(dk_device *d, dk_texture *t, enum dk_dim dim, DkImageFormat format,
      uint32_t width, uint32_t height, uint32_t depth, uint32_t mips)
{
   DkImageLayoutMaker m;
   DkImageLayout layout;
   DkMemBlock block;
   uint32_t offset;
   uint64_t size;
   memset(t, 0, sizeof(*t));
   t->granule = ~0u;
   if (format == DkImageFormat_None || !width || !height || !depth || !mips)
      return false;
   t->format = format;
   t->dim = dim;
   t->width = width;
   t->height = dim == DK_DIM_1D ? 1 : height;
   t->depth = dim == DK_DIM_1D || dim == DK_DIM_2D ? 1 : depth;
   t->mips = mips;
   t->depth_target = dk_format_is_depth(format);
   t->render_target = !dk_format_is_compressed(format) && dim != DK_DIM_1D;
   dkImageLayoutMakerDefaults(&m, dk_device_get(d));
   m.type = image_type(dim);
   m.format = format;
   m.dimensions[0] = t->width;
   m.dimensions[1] = t->height;
   m.dimensions[2] = t->depth;
   m.mipLevels = mips;
   if (t->render_target)
      m.flags |= DkImageFlags_UsageRender;
   /* the 2D engine copies and scales colour texels */
   if (!t->depth_target && !dk_format_is_compressed(format))
      m.flags |= DkImageFlags_Usage2DEngine;
   dkImageLayoutInitialize(&layout, &m);
   size = dkImageLayoutGetSize(&layout);
   if (!size || size > 0xFFFFFFFFu)
      return false;
   t->granule = dk_image_memory(d, (uint32_t)size, dkImageLayoutGetAlignment(&layout), &block, &offset);
   if (t->granule == ~0u)
      return false;
   dkImageInitialize(&t->image, &layout, block, offset);
   t->made = true;
   return true;
}

void dk_texture_free(dk_device *d, dk_texture *t)
{
   if (t->made)
      dk_image_memory_release(d, t->granule);
   memset(t, 0, sizeof(*t));
   t->granule = ~0u;
}

void dk_texture_view(const dk_texture *t, DkImageView *out, enum dk_dim dim, DkImageFormat format,
      uint32_t first_mip, uint32_t mip_count, uint32_t first_layer, uint32_t layer_count, bool stencil)
{
   dkImageViewDefaults(out, &t->image);
   out->type = view_type(dim);
   if (format != DkImageFormat_None && format != t->format)
      out->format = format;
   out->mipLevelOffset = (uint8_t)first_mip;
   out->mipLevelCount = (uint8_t)mip_count;
   if (t->dim != DK_DIM_3D)
   {
      out->layerOffset = (uint16_t)first_layer;
      out->layerCount = (uint16_t)layer_count;
   }
   if (stencil)
      out->dsSource = DkDsSource_Stencil;
}

/* A view of one mip and layer, as a copy or a target takes it: a 3D one's
 * whole, its slice given by the rectangle */
static void one_view(const dk_texture *t, DkImageView *out, uint32_t mip, uint32_t layer, DkImageFormat format)
{
   const enum dk_dim dim = t->dim == DK_DIM_3D ? DK_DIM_3D : t->dim == DK_DIM_1D ? DK_DIM_1D
      : t->dim == DK_DIM_2D ? DK_DIM_2D : DK_DIM_2D_ARRAY;
   dk_texture_view(t, out, dim, format, mip, 1, layer, 1, false);
}

static void mip_rect(const dk_texture *t, DkImageRect *r, uint32_t mip, uint32_t layer)
{
   r->x = 0;
   r->y = 0;
   r->z = t->dim == DK_DIM_3D ? layer : 0;
   r->width = dk_texture_mip_width(t, mip);
   r->height = dk_texture_mip_height(t, mip);
   r->depth = 1;
}

bool dk_texture_upload(dk_device *d, dk_texture *t, uint32_t mip, uint32_t layer, const void *data,
      uint32_t pitch, uint32_t size)
{
   DkImageView view;
   DkImageRect rect;
   DkCopyBuf src;
   dk_alloc a;
   const unsigned side = dk_format_block_side(t->format);
   const unsigned bytes = dk_format_block_bytes(t->format);
   if (!t->made || mip >= t->mips || layer >= mip_depth(t, mip) || !size)
      return false;
   if (size > dk_data_capacity(d) / 4)
      return false;
   dk_device_reserve(d, size + 256);
   if (!dk_data_alloc(d, size, 256, &a))
      return false;
   memcpy(a.cpu, data, size);
   one_view(t, &view, mip, layer, DkImageFormat_None);
   mip_rect(t, &rect, mip, layer);
   src.addr = a.gpu;
   /* in texels a row, as deko3d counts them */
   src.rowLength = pitch ? pitch / bytes * side : 0;
   src.imageHeight = 0;
   dkCmdBufCopyBufferToImage(dk_device_cmd(d), &src, &view, &rect, 0);
   dk_device_transfer(d);
   return true;
}

/* @t's mip and layer the target (the colour one, or the depth one), the
 * whole of it in the scissor */
static void bind_target(dk_device *d, dk_texture *t, DkImageView *view, uint32_t mip)
{
   DkCmdBuf cmd = dk_device_cmd(d);
   /* depth 0 to 1, its members by place (deko3d's names for the depth
    * range are macros on some compilers) */
   static const DkViewport whole = { 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f };
   DkScissor sc;
   DkViewport vp = whole;
   const DkImageView *color = view;
   sc.x = 0;
   sc.y = 0;
   sc.width = dk_texture_mip_width(t, mip);
   sc.height = dk_texture_mip_height(t, mip);
   vp.width = (float)sc.width;
   vp.height = (float)sc.height;
   if (t->depth_target)
      dkCmdBufBindRenderTargets(cmd, NULL, 0, view);
   else
      dkCmdBufBindRenderTargets(cmd, &color, 1, NULL);
   dkCmdBufSetViewports(cmd, 0, &vp, 1);
   dkCmdBufSetScissors(cmd, 0, &sc, 1);
   /* the renderer's targets and scissor are its to bind again */
   dk_device_forget_bindings(d);
}

void dk_texture_clear_color(dk_device *d, dk_texture *t, uint32_t mip, uint32_t layer, const float rgba[4])
{
   DkImageView view;
   if (!t->made || !t->render_target || t->depth_target || mip >= t->mips || layer >= mip_depth(t, mip))
      return;
   one_view(t, &view, mip, layer, DkImageFormat_None);
   bind_target(d, t, &view, mip);
   dkCmdBufClearColor(dk_device_cmd(d), 0, DkColorMask_RGBA, rgba);
   dk_device_transfer(d);
}

void dk_texture_clear_depth(dk_device *d, dk_texture *t, uint32_t mip, uint32_t layer, bool depth, bool stencil,
      float depth_value, uint8_t stencil_value)
{
   DkImageView view;
   if (!t->made || !t->depth_target || mip >= t->mips || layer >= mip_depth(t, mip) || (!depth && !stencil))
      return;
   one_view(t, &view, mip, layer, DkImageFormat_None);
   bind_target(d, t, &view, mip);
   /* the depth test's state is what writes the depth: the renderer's, set
    * again at its next draw */
   dkCmdBufClearDepthStencil(dk_device_cmd(d), depth, depth_value,
         (uint8_t)(stencil && dk_format_has_stencil(t->format) ? 0xFF : 0), stencil_value);
   dk_device_transfer(d);
}

bool dk_texture_copy(dk_device *d, dk_texture *dst, uint32_t dst_mip, uint32_t dst_layer, uint32_t dst_x, uint32_t dst_y,
      dk_texture *src, uint32_t src_mip, uint32_t src_layer, uint32_t src_x, uint32_t src_y,
      uint32_t width, uint32_t height)
{
   DkImageView sv, dv;
   DkImageRect sr, dr;
   DkImageFormat format = DkImageFormat_None;
   if (!dst->made || !src->made || dst_mip >= dst->mips || src_mip >= src->mips)
      return false;
   if (dst->format != src->format)
   {
      /* texels of a size: copied raw, both viewed so */
      if (dk_format_block_bytes(dst->format) != dk_format_block_bytes(src->format)
            || dk_format_block_side(dst->format) != dk_format_block_side(src->format)
            || (format = dk_format_raw(dst->format)) == DkImageFormat_None
            || dk_format_raw(src->format) == DkImageFormat_None)
         return false;
   }
   one_view(src, &sv, src_mip, src_layer, format);
   one_view(dst, &dv, dst_mip, dst_layer, format);
   sr.x = src_x;
   sr.y = src_y;
   sr.z = src->dim == DK_DIM_3D ? src_layer : 0;
   sr.width = width;
   sr.height = height;
   sr.depth = 1;
   dr.x = dst_x;
   dr.y = dst_y;
   dr.z = dst->dim == DK_DIM_3D ? dst_layer : 0;
   dr.width = width;
   dr.height = height;
   dr.depth = 1;
   dkCmdBufCopyImage(dk_device_cmd(d), &sv, &sr, &dv, &dr, 0);
   dk_device_transfer(d);
   return true;
}

void dk_texture_blit(dk_device *d, dk_texture *dst, uint32_t dst_x, uint32_t dst_y, uint32_t dst_w, uint32_t dst_h,
      dk_texture *src, uint32_t src_mip, uint32_t src_layer, uint32_t src_w, uint32_t src_h, bool linear)
{
   DkImageView sv, dv;
   DkImageRect sr, dr;
   if (!dst->made || !src->made || !dst_w || !dst_h || !src_w || !src_h)
      return;
   one_view(src, &sv, src_mip, src_layer, DkImageFormat_None);
   one_view(dst, &dv, 0, 0, DkImageFormat_None);
   sr.x = 0;
   sr.y = 0;
   sr.z = 0;
   sr.width = src_w;
   sr.height = src_h;
   sr.depth = 1;
   dr.x = dst_x;
   dr.y = dst_y;
   dr.z = 0;
   dr.width = dst_w;
   dr.height = dst_h;
   dr.depth = 1;
   dkCmdBufBlitImage(dk_device_cmd(d), &sv, &sr, &dv, &dr,
         (linear ? DkBlitFlag_FilterLinear : DkBlitFlag_FilterNearest) | DkBlitFlag_ModeBlit, 0);
   dk_device_transfer(d);
}

bool dk_readbacks_init(dk_device *d, dk_readbacks *r, uint32_t size)
{
   memset(r, 0, sizeof(*r));
   size = (size + READBACK_GRANULE - 1) / READBACK_GRANULE * READBACK_GRANULE;
   r->block = dk_device_block(d, size, DkMemBlockFlags_CpuUncached | DkMemBlockFlags_GpuCached);
   if (!r->block || !granule_heap_init(&r->heap, size / READBACK_GRANULE))
   {
      dk_readbacks_free(r);
      return false;
   }
   r->cpu = (unsigned char *)dkMemBlockGetCpuAddr(r->block);
   r->gpu = dkMemBlockGetGpuAddr(r->block);
   return true;
}

void dk_readbacks_free(dk_readbacks *r)
{
   if (r->block)
      dkMemBlockDestroy(r->block);
   granule_heap_free(&r->heap);
   memset(r, 0, sizeof(*r));
}

bool dk_readback_start(dk_device *d, dk_readbacks *r, dk_readback *rb, dk_texture *t, uint32_t mip, uint32_t layer)
{
   DkImageView view;
   DkImageRect rect;
   DkCopyBuf dst;
   const unsigned side = dk_format_block_side(t->format);
   const uint32_t w = (dk_texture_mip_width(t, mip) + side - 1) / side;
   const uint32_t h = (dk_texture_mip_height(t, mip) + side - 1) / side;
   uint32_t g;
   memset(rb, 0, sizeof(*rb));
   if (!r->block || !t->made || mip >= t->mips)
      return false;
   rb->pitch = w * dk_format_block_bytes(t->format);
   rb->size = rb->pitch * h;
   g = granule_heap_reserve(&r->heap, (rb->size + READBACK_GRANULE - 1) / READBACK_GRANULE);
   if (g == ~0u)
      return false;
   rb->offset = g * READBACK_GRANULE;
   one_view(t, &view, mip, layer, DkImageFormat_None);
   mip_rect(t, &rect, mip, layer);
   dst.addr = r->gpu + rb->offset;
   dst.rowLength = 0;
   dst.imageHeight = 0;
   /* after what was drawn into it */
   dkCmdBufBarrier(dk_device_cmd(d), DkBarrier_Full, 0);
   dkCmdBufCopyImageToBuffer(dk_device_cmd(d), &view, &rect, &dst, 0);
   rb->value = dk_device_retire(d);
   rb->started = true;
   return true;
}

bool dk_readback_ready(dk_device *d, const dk_readback *rb)
{
   return rb->started && dk_device_completed(d) >= rb->value;
}

const void *dk_readback_data(dk_device *d, dk_readbacks *r, dk_readback *rb, uint32_t *pitch, bool wait)
{
   if (!rb->started)
      return NULL;
   if (!dk_readback_ready(d, rb))
   {
      if (!wait)
         return NULL;
      /* the read still in the list being recorded: submitted first */
      dk_device_submit(d);
      dk_device_wait(d, rb->value);
   }
   *pitch = rb->pitch;
   return r->cpu + rb->offset;
}

void dk_readback_release(dk_device *d, dk_readbacks *r, dk_readback *rb)
{
   if (rb->started)
   {
      /* no later than the GPU is done writing it */
      if (!dk_readback_ready(d, rb))
         dk_device_wait(d, rb->value);
      granule_heap_release(&r->heap, rb->offset / READBACK_GRANULE);
   }
   memset(rb, 0, sizeof(*rb));
}
