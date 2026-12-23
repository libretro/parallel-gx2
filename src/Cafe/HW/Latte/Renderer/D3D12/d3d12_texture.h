/* The Direct3D 12 renderer's textures. C89.
 *
 * Textures in the default heap, made in their family's typeless format
 * (dxgi_format_typeless) so that a view can be of any format of it, with
 * the state of every subresource followed: the renderer draws into one mip
 * while it samples another, so a texture is moved a range of mips and
 * slices at a time (d3d12_texture_transition), one barrier for all of it
 * where all of it is in one state. Views - a render target's, a depth
 * target's, a shader's - are descriptors in the device's CPU heaps, made
 * the first time and kept with the texture. Texels go in through the upload
 * ring in pieces of rows, any size; clears and copies are recorded on the
 * device's list; reads of a mip and slice go to readback buffers from a
 * pool, ready once the GPU has reached them. All of it on the thread that
 * records, as d3d12_device. */

#ifndef CEMU_D3D12_TEXTURE_H
#define CEMU_D3D12_TEXTURE_H

#include "d3d12_device.h"
#include "../dxgi_format.h"

#ifdef __cplusplus
extern "C" {
#endif

enum d3d12_dim
{
   D3D12_DIM_1D = 0,
   D3D12_DIM_2D,
   D3D12_DIM_2D_ARRAY,
   D3D12_DIM_3D,
   D3D12_DIM_CUBE,
   D3D12_DIM_CUBE_ARRAY
};

#define D3D12_TEXTURE_VIEWS 16

/* how a texture is made */
#define D3D12_TEXTURE_TARGET 1u   /* a render target (a depth one for a depth format) */
#define D3D12_TEXTURE_TYPED  2u   /* in its own format, not its family's typeless one (a texture the frontend views) */

typedef struct d3d12_texture
{
   ID3D12Resource *resource;
   enum d3d12_dim dim;
   DXGI_FORMAT format;          /* as asked for (typeless for depth) */
   DXGI_FORMAT made;            /* what the resource is: the family's typeless format, or format */
   uint32_t width, height, depth; /* depth: slices of a 3D texture, layers of the others */
   uint32_t mips, layers;       /* layers: 1 for a 3D texture */
   unsigned flags;
   /* the state of each subresource (mip + layer * mips); uniform where all
    * are in states[0] */
   D3D12_RESOURCE_STATES *states;
   bool uniform;
   uint32_t barriers;           /* barriers recorded for it, for the tests */
   /* views made as they are asked for, kept with the texture */
   struct
   {
      uint64_t key;
      uint32_t slot;
   } views[D3D12_TEXTURE_VIEWS];
} d3d12_texture;

/* A texture of @dim, @format (a typed one, or a depth format's typeless one
 * as dxgi_format_from_vk names it), @width x @height x @depth with @mips,
 * made as @flags say, in the common state. False on failure, @t then empty. */
bool d3d12_texture_make(d3d12_device *d, d3d12_texture *t, enum d3d12_dim dim, DXGI_FORMAT format,
      uint32_t width, uint32_t height, uint32_t depth, uint32_t mips, unsigned flags);
/* Its views given back, the resource let go of once the GPU is done with
 * what was recorded so far */
void d3d12_texture_free(d3d12_device *d, d3d12_texture *t);

/* @mips mips from @mip of @count slices or layers from @first (all mips or
 * layers where 0) moved to @to, with the barriers on the list being
 * recorded; nothing where they are there already */
void d3d12_texture_transition(d3d12_device *d, d3d12_texture *t, uint32_t mip, uint32_t mips,
      uint32_t first, uint32_t count, D3D12_RESOURCE_STATES to);
/* The state of one subresource */
D3D12_RESOURCE_STATES d3d12_texture_state(const d3d12_texture *t, uint32_t mip, uint32_t layer);

/* Its views of one mip and @first + @count slices or layers: a render
 * target's, a depth target's, a shader's (all mips from @mip when @mips is
 * 0; the stencil of a depth format when @stencil). Made the first time and
 * kept; ptr 0 on failure or when the texture's views are all taken. */
D3D12_CPU_DESCRIPTOR_HANDLE d3d12_texture_rtv(d3d12_device *d, d3d12_texture *t, uint32_t mip, uint32_t first, uint32_t count);
D3D12_CPU_DESCRIPTOR_HANDLE d3d12_texture_dsv(d3d12_device *d, d3d12_texture *t, uint32_t mip, uint32_t first, uint32_t count);
D3D12_CPU_DESCRIPTOR_HANDLE d3d12_texture_srv(d3d12_device *d, d3d12_texture *t, uint32_t mip, uint32_t mips,
      uint32_t first, uint32_t count, bool stencil);
/* The same typed as @format, another of the texture's family (its own when
 * DXGI_FORMAT_UNKNOWN); a shader's of one mip of the slices as a 2D array,
 * or of a 3D texture's depth slices */
D3D12_CPU_DESCRIPTOR_HANDLE d3d12_texture_rtv_as(d3d12_device *d, d3d12_texture *t, uint32_t mip, uint32_t first,
      uint32_t count, DXGI_FORMAT format);
D3D12_CPU_DESCRIPTOR_HANDLE d3d12_texture_srv_as(d3d12_device *d, d3d12_texture *t, uint32_t mip, uint32_t first,
      uint32_t count, DXGI_FORMAT format);

/* Texels into one mip of one slice or layer: @slice_pitch / @row_pitch rows
 * of @row_pitch octets (rows of blocks of a compressed format), through the
 * upload ring a piece of rows at a time (submitting what was recorded where
 * the ring has no room). A depth texture's planes go in whole, each in one
 * piece, from texels as the core decodes them: two octets for D16, four
 * for D32 and D24S8 (stencil the high octet), eight for D32S8 (depth, then
 * stencil; four, depth alone, leaves its stencil). False where nothing
 * could be put in. */
bool d3d12_texture_upload(d3d12_device *d, d3d12_texture *t, uint32_t mip, uint32_t slice,
      const void *data, uint32_t row_pitch, uint32_t slice_pitch);
void d3d12_texture_clear_color(d3d12_device *d, d3d12_texture *t, uint32_t mip, uint32_t slice, const float rgba[4]);
void d3d12_texture_clear_depth(d3d12_device *d, d3d12_texture *t, uint32_t mip, uint32_t slice,
      bool depth, bool stencil, float depth_value, uint8_t stencil_value);
/* A region of one texture's mip and slice to another's, of one family (or
 * a compressed format and the integer one of its block's size) */
void d3d12_texture_copy(d3d12_device *d, d3d12_texture *dst, uint32_t dst_mip, uint32_t dst_slice,
      uint32_t dst_x, uint32_t dst_y, d3d12_texture *src, uint32_t src_mip, uint32_t src_slice,
      uint32_t src_x, uint32_t src_y, uint32_t width, uint32_t height);

/* What the device takes of the host formats latte_format_choose picks
 * among (LATTE_CAP_*), as d3d11_format_caps */
uint32_t d3d12_format_caps(d3d12_device *d);

/* ---- reads ---- */

#define D3D12_READBACKS 32

typedef struct d3d12_readback_pool
{
   struct
   {
      ID3D12Resource *buffer;
      const unsigned char *mem;
      uint64_t size;
      bool busy;
   } slots[D3D12_READBACKS];
   uint32_t made;               /* buffers made so far, for the tests */
} d3d12_readback_pool;

typedef struct d3d12_readback
{
   int slot;                    /* -1: none */
   uint64_t fence;              /* there once the GPU has reached it */
   uint32_t row_pitch, rows;
   uint64_t offset;
} d3d12_readback;

void d3d12_readback_pool_init(d3d12_readback_pool *p);
void d3d12_readback_pool_free(d3d12_device *d, d3d12_readback_pool *p);
/* A read of @t's @mip and @slice (a 3D texture's depth slice) started:
 * recorded, into a buffer of the pool large enough (made where none is
 * free, rounded up). False where the pool has no slot. */
bool d3d12_readback_start(d3d12_device *d, d3d12_readback_pool *p, d3d12_readback *r, d3d12_texture *t,
      uint32_t mip, uint32_t slice);
bool d3d12_readback_ready(d3d12_device *d, const d3d12_readback *r);
/* Its rows, @row_pitch octets apart: NULL while it is not ready, unless
 * @wait (the guest reading what it must have now), which submits where the
 * read is still being recorded and waits for it */
const void *d3d12_readback_data(d3d12_device *d, d3d12_readback_pool *p, d3d12_readback *r, uint32_t *row_pitch, bool wait);
void d3d12_readback_release(d3d12_readback_pool *p, d3d12_readback *r);

#ifdef __cplusplus
}
#endif

#endif
