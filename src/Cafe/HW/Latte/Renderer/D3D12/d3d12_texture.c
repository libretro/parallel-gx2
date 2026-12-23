/* The Direct3D 12 renderer's textures (d3d12_texture.h). C89. */

#include <stdlib.h>
#include <string.h>

#include "d3d12_texture.h"
#include "../latte_format.h"

/* the most one piece of an upload takes of the ring */
#define UPLOAD_PIECE (1u << 20)
#define BARRIERS 32

static bool has_stencil(DXGI_FORMAT f)
{
   return f == DXGI_FORMAT_R24G8_TYPELESS || f == DXGI_FORMAT_R32G8X24_TYPELESS;
}

static uint32_t mip_size(uint32_t v, uint32_t mip)
{
   v >>= mip;
   return v ? v : 1;
}

bool d3d12_texture_make(d3d12_device *d, d3d12_texture *t, enum d3d12_dim dim, DXGI_FORMAT format,
      uint32_t width, uint32_t height, uint32_t depth, uint32_t mips, unsigned flags)
{
   const bool is_depth = dxgi_format_is_depth(format);
   const bool compressed = dxgi_format_block_side(format) > 1;
   D3D12_HEAP_PROPERTIES hp;
   D3D12_RESOURCE_DESC rd;
   uint32_t i, n;
   memset(t, 0, sizeof(*t));
   if (!width || !height || !depth || !mips)
      return false;
   t->made = format;
   if (!(flags & D3D12_TEXTURE_TYPED) && !is_depth && dxgi_format_typeless(format) != DXGI_FORMAT_UNKNOWN)
      t->made = dxgi_format_typeless(format);
   memset(&hp, 0, sizeof(hp));
   hp.Type = D3D12_HEAP_TYPE_DEFAULT;
   memset(&rd, 0, sizeof(rd));
   rd.Dimension = dim == D3D12_DIM_1D ? D3D12_RESOURCE_DIMENSION_TEXTURE1D
      : dim == D3D12_DIM_3D ? D3D12_RESOURCE_DIMENSION_TEXTURE3D : D3D12_RESOURCE_DIMENSION_TEXTURE2D;
   rd.Width = width;
   rd.Height = dim == D3D12_DIM_1D ? 1 : height;
   rd.DepthOrArraySize = (UINT16)depth;
   rd.MipLevels = (UINT16)mips;
   rd.Format = t->made;
   rd.SampleDesc.Count = 1;
   if ((flags & D3D12_TEXTURE_TARGET) && !compressed)
      rd.Flags = is_depth ? D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL : D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
   if (FAILED(ID3D12Device_CreateCommittedResource(d3d12_device_get(d), &hp, D3D12_HEAP_FLAG_NONE, &rd,
         D3D12_RESOURCE_STATE_COMMON, NULL, &IID_ID3D12Resource, (void **)&t->resource)))
   {
      t->resource = NULL;
      return false;
   }
   t->dim = dim;
   t->format = format;
   t->width = width;
   t->height = rd.Height;
   t->depth = depth;
   t->mips = mips;
   t->layers = dim == D3D12_DIM_3D ? 1 : depth;
   t->flags = flags;
   n = t->mips * t->layers;
   t->states = (D3D12_RESOURCE_STATES *)malloc(n * sizeof(*t->states));
   if (!t->states)
   {
      ID3D12Resource_Release(t->resource);
      memset(t, 0, sizeof(*t));
      return false;
   }
   for (i = 0; i < n; i++)
      t->states[i] = D3D12_RESOURCE_STATE_COMMON;
   t->uniform = true;
   for (i = 0; i < D3D12_TEXTURE_VIEWS; i++)
      t->views[i].slot = ~0u;
   return true;
}

static enum d3d12_heap_kind view_heap(uint64_t key)
{
   const unsigned kind = (unsigned)(key & 7) - 1;
   return kind == 0 ? D3D12_HEAP_RTV : kind == 1 ? D3D12_HEAP_DSV : D3D12_HEAP_VIEWS;
}

void d3d12_texture_free(d3d12_device *d, d3d12_texture *t)
{
   unsigned i;
   for (i = 0; i < D3D12_TEXTURE_VIEWS; i++)
      if (t->views[i].key && t->views[i].slot != ~0u)
         d3d12_slot_free(d, view_heap(t->views[i].key), t->views[i].slot);
   if (t->resource)
      d3d12_device_release(d, (IUnknown *)t->resource);
   free(t->states);
   memset(t, 0, sizeof(*t));
}

/* ---- states ---- */

D3D12_RESOURCE_STATES d3d12_texture_state(const d3d12_texture *t, uint32_t mip, uint32_t layer)
{
   return t->states[mip + layer * t->mips];
}

static void barrier_put(D3D12_RESOURCE_BARRIER *b, ID3D12Resource *r, UINT sub, D3D12_RESOURCE_STATES from,
      D3D12_RESOURCE_STATES to)
{
   memset(b, 0, sizeof(*b));
   b->Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
   b->Transition.pResource = r;
   b->Transition.Subresource = sub;
   b->Transition.StateBefore = from;
   b->Transition.StateAfter = to;
}

void d3d12_texture_transition(d3d12_device *d, d3d12_texture *t, uint32_t mip, uint32_t mips,
      uint32_t first, uint32_t count, D3D12_RESOURCE_STATES to)
{
   D3D12_RESOURCE_BARRIER bar[BARRIERS];
   const unsigned planes = has_stencil(t->made) ? 2 : 1;
   const uint32_t n = t->mips * t->layers;
   uint32_t m, l, i, put = 0;
   if (!t->resource || mip >= t->mips || first >= t->layers)
      return;
   if (!mips || mip + mips > t->mips)
      mips = t->mips - mip;
   if (!count || first + count > t->layers)
      count = t->layers - first;
   if (t->uniform && t->states[0] == to)
      return;
   if (t->uniform && mip == 0 && mips == t->mips && first == 0 && count == t->layers)
   {
      /* all of it, from one state: one barrier */
      barrier_put(&bar[0], t->resource, D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES, t->states[0], to);
      ID3D12GraphicsCommandList_ResourceBarrier(d3d12_device_list(d), 1, bar);
      t->barriers++;
      for (i = 0; i < n; i++)
         t->states[i] = to;
      return;
   }
   for (l = first; l < first + count; l++)
      for (m = mip; m < mip + mips; m++)
      {
         D3D12_RESOURCE_STATES *s = &t->states[m + l * t->mips];
         unsigned p;
         if (*s == to)
            continue;
         for (p = 0; p < planes; p++)
         {
            if (put == BARRIERS)
            {
               ID3D12GraphicsCommandList_ResourceBarrier(d3d12_device_list(d), put, bar);
               put = 0;
            }
            barrier_put(&bar[put++], t->resource, m + l * t->mips + p * n, *s, to);
            t->barriers++;
         }
         *s = to;
      }
   if (put)
      ID3D12GraphicsCommandList_ResourceBarrier(d3d12_device_list(d), put, bar);
   t->uniform = true;
   for (i = 1; i < n && t->uniform; i++)
      t->uniform = t->states[i] == t->states[0];
}

/* ---- views ---- */

/* A view's key: its kind, mips and slices; 0 is no view */
static uint64_t view_key(unsigned kind, uint32_t mip, uint32_t mips, uint32_t first, uint32_t count, bool stencil,
      DXGI_FORMAT format)
{
   return ((uint64_t)kind + 1) | ((uint64_t)stencil << 3) | ((uint64_t)(mip & 0xFF) << 4)
         | ((uint64_t)(mips & 0xFF) << 12) | ((uint64_t)(first & 0xFFFF) << 20) | ((uint64_t)(count & 0xFFFF) << 36)
         | ((uint64_t)(format & 0xFF) << 52);
}

/* The view of @key kept with the texture (its handle), or the free place
 * for it in @place */
static D3D12_CPU_DESCRIPTOR_HANDLE view_find(d3d12_device *d, d3d12_texture *t, uint64_t key, int *place)
{
   D3D12_CPU_DESCRIPTOR_HANDLE none;
   unsigned i;
   none.ptr = 0;
   *place = -1;
   for (i = 0; i < D3D12_TEXTURE_VIEWS; i++)
   {
      if (t->views[i].key == key)
         return d3d12_slot_cpu(d, view_heap(key), t->views[i].slot);
      if (!t->views[i].key && *place < 0)
         *place = (int)i;
   }
   return none;
}

/* A slot of @key's heap taken for the view at @place: its handle, ptr 0
 * where the heap is full */
static D3D12_CPU_DESCRIPTOR_HANDLE view_take(d3d12_device *d, d3d12_texture *t, uint64_t key, int place)
{
   D3D12_CPU_DESCRIPTOR_HANDLE h;
   const uint32_t slot = d3d12_slot_alloc(d, view_heap(key));
   h.ptr = 0;
   if (slot == ~0u)
      return h;
   t->views[place].key = key;
   t->views[place].slot = slot;
   return d3d12_slot_cpu(d, view_heap(key), slot);
}

static bool is_array(const d3d12_texture *t)
{
   return t->dim == D3D12_DIM_2D_ARRAY || t->dim == D3D12_DIM_CUBE || t->dim == D3D12_DIM_CUBE_ARRAY || t->depth > 1;
}

D3D12_CPU_DESCRIPTOR_HANDLE d3d12_texture_rtv(d3d12_device *d, d3d12_texture *t, uint32_t mip, uint32_t first, uint32_t count)
{
   return d3d12_texture_rtv_as(d, t, mip, first, count, DXGI_FORMAT_UNKNOWN);
}

D3D12_CPU_DESCRIPTOR_HANDLE d3d12_texture_rtv_as(d3d12_device *d, d3d12_texture *t, uint32_t mip, uint32_t first,
      uint32_t count, DXGI_FORMAT format)
{
   const uint64_t key = view_key(0, mip, 1, first, count, false, format);
   D3D12_RENDER_TARGET_VIEW_DESC desc;
   D3D12_CPU_DESCRIPTOR_HANDLE h;
   int place;
   h = view_find(d, t, key, &place);
   if (h.ptr || place < 0 || dxgi_format_is_depth(t->format) || !(t->flags & D3D12_TEXTURE_TARGET))
      return h;
   memset(&desc, 0, sizeof(desc));
   desc.Format = format != DXGI_FORMAT_UNKNOWN ? format : t->format;
   switch (t->dim)
   {
      case D3D12_DIM_1D:
         desc.ViewDimension = D3D12_RTV_DIMENSION_TEXTURE1DARRAY;
         desc.Texture1DArray.MipSlice = mip;
         desc.Texture1DArray.FirstArraySlice = first;
         desc.Texture1DArray.ArraySize = count;
         break;
      case D3D12_DIM_3D:
         desc.ViewDimension = D3D12_RTV_DIMENSION_TEXTURE3D;
         desc.Texture3D.MipSlice = mip;
         desc.Texture3D.FirstWSlice = first;
         desc.Texture3D.WSize = count;
         break;
      default:
         desc.ViewDimension = D3D12_RTV_DIMENSION_TEXTURE2DARRAY;
         desc.Texture2DArray.MipSlice = mip;
         desc.Texture2DArray.FirstArraySlice = first;
         desc.Texture2DArray.ArraySize = count;
         break;
   }
   h = view_take(d, t, key, place);
   if (h.ptr)
      ID3D12Device_CreateRenderTargetView(d3d12_device_get(d), t->resource, &desc, h);
   return h;
}

D3D12_CPU_DESCRIPTOR_HANDLE d3d12_texture_dsv(d3d12_device *d, d3d12_texture *t, uint32_t mip, uint32_t first, uint32_t count)
{
   const uint64_t key = view_key(1, mip, 1, first, count, false, DXGI_FORMAT_UNKNOWN);
   D3D12_DEPTH_STENCIL_VIEW_DESC desc;
   D3D12_CPU_DESCRIPTOR_HANDLE h;
   int place;
   h = view_find(d, t, key, &place);
   if (h.ptr || place < 0 || !dxgi_format_is_depth(t->format) || !(t->flags & D3D12_TEXTURE_TARGET))
      return h;
   memset(&desc, 0, sizeof(desc));
   desc.Format = dxgi_format_depth_view(t->format);
   desc.ViewDimension = D3D12_DSV_DIMENSION_TEXTURE2DARRAY;
   desc.Texture2DArray.MipSlice = mip;
   desc.Texture2DArray.FirstArraySlice = first;
   desc.Texture2DArray.ArraySize = count;
   h = view_take(d, t, key, place);
   if (h.ptr)
      ID3D12Device_CreateDepthStencilView(d3d12_device_get(d), t->resource, &desc, h);
   return h;
}

D3D12_CPU_DESCRIPTOR_HANDLE d3d12_texture_srv(d3d12_device *d, d3d12_texture *t, uint32_t mip, uint32_t mips,
      uint32_t first, uint32_t count, bool stencil)
{
   const uint64_t key = view_key(2, mip, mips, first, count, stencil, DXGI_FORMAT_UNKNOWN);
   D3D12_SHADER_RESOURCE_VIEW_DESC desc;
   D3D12_CPU_DESCRIPTOR_HANDLE h;
   const UINT levels = mips ? mips : (UINT)-1;
   const UINT plane = stencil && has_stencil(t->made) ? 1 : 0;
   int place;
   h = view_find(d, t, key, &place);
   if (h.ptr || place < 0)
      return h;
   memset(&desc, 0, sizeof(desc));
   desc.Format = dxgi_format_shader_view(t->format, stencil);
   desc.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
   switch (t->dim)
   {
      case D3D12_DIM_1D:
         desc.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE1DARRAY;
         desc.Texture1DArray.MostDetailedMip = mip;
         desc.Texture1DArray.MipLevels = levels;
         desc.Texture1DArray.FirstArraySlice = first;
         desc.Texture1DArray.ArraySize = count;
         break;
      case D3D12_DIM_3D:
         desc.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE3D;
         desc.Texture3D.MostDetailedMip = mip;
         desc.Texture3D.MipLevels = levels;
         break;
      case D3D12_DIM_CUBE:
         desc.ViewDimension = D3D12_SRV_DIMENSION_TEXTURECUBE;
         desc.TextureCube.MostDetailedMip = mip;
         desc.TextureCube.MipLevels = levels;
         break;
      case D3D12_DIM_CUBE_ARRAY:
         desc.ViewDimension = D3D12_SRV_DIMENSION_TEXTURECUBEARRAY;
         desc.TextureCubeArray.MostDetailedMip = mip;
         desc.TextureCubeArray.MipLevels = levels;
         desc.TextureCubeArray.First2DArrayFace = first;
         desc.TextureCubeArray.NumCubes = count / 6;
         break;
      default:
         if (is_array(t))
         {
            desc.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2DARRAY;
            desc.Texture2DArray.MostDetailedMip = mip;
            desc.Texture2DArray.MipLevels = levels;
            desc.Texture2DArray.FirstArraySlice = first;
            desc.Texture2DArray.ArraySize = count;
            desc.Texture2DArray.PlaneSlice = plane;
         }
         else
         {
            desc.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
            desc.Texture2D.MostDetailedMip = mip;
            desc.Texture2D.MipLevels = levels;
            desc.Texture2D.PlaneSlice = plane;
         }
         break;
   }
   h = view_take(d, t, key, place);
   if (h.ptr)
      ID3D12Device_CreateShaderResourceView(d3d12_device_get(d), t->resource, &desc, h);
   return h;
}

D3D12_CPU_DESCRIPTOR_HANDLE d3d12_texture_srv_as(d3d12_device *d, d3d12_texture *t, uint32_t mip, uint32_t first,
      uint32_t count, DXGI_FORMAT format)
{
   const uint64_t key = view_key(3, mip, 1, first, count, false, format);
   D3D12_SHADER_RESOURCE_VIEW_DESC desc;
   D3D12_CPU_DESCRIPTOR_HANDLE h;
   int place;
   h = view_find(d, t, key, &place);
   if (h.ptr || place < 0)
      return h;
   memset(&desc, 0, sizeof(desc));
   desc.Format = format != DXGI_FORMAT_UNKNOWN ? format : dxgi_format_shader_view(t->format, false);
   desc.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
   if (t->dim == D3D12_DIM_3D)
   {
      desc.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE3D;
      desc.Texture3D.MostDetailedMip = mip;
      desc.Texture3D.MipLevels = 1;
   }
   else if (t->dim == D3D12_DIM_1D)
   {
      desc.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE1DARRAY;
      desc.Texture1DArray.MostDetailedMip = mip;
      desc.Texture1DArray.MipLevels = 1;
      desc.Texture1DArray.FirstArraySlice = first;
      desc.Texture1DArray.ArraySize = count;
   }
   else
   {
      desc.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2DARRAY;
      desc.Texture2DArray.MostDetailedMip = mip;
      desc.Texture2DArray.MipLevels = 1;
      desc.Texture2DArray.FirstArraySlice = first;
      desc.Texture2DArray.ArraySize = count;
   }
   h = view_take(d, t, key, place);
   if (h.ptr)
      ID3D12Device_CreateShaderResourceView(d3d12_device_get(d), t->resource, &desc, h);
   return h;
}

/* ---- texels ---- */

/* A plane of a depth texture's mip and layer whole, in one copy (Direct3D
 * copies a depth-stencil subresource only whole): @size octets a texel of
 * the plane's from @at in each of the given texels, @texel octets apart;
 * the rows not given zeroed */
static bool upload_plane(d3d12_device *d, d3d12_texture *t, UINT sub, const unsigned char *src, uint32_t row_pitch,
      uint32_t given, uint32_t texel, uint32_t at, uint32_t size)
{
   D3D12_RESOURCE_DESC desc;
   D3D12_PLACED_SUBRESOURCE_FOOTPRINT fp;
   D3D12_TEXTURE_COPY_LOCATION dst, from;
   UINT rows = 0;
   UINT64 row_size = 0, total = 0;
   d3d12_upload u;
   uint32_t x, y;
   ((void (STDMETHODCALLTYPE *)(ID3D12Resource *, D3D12_RESOURCE_DESC *))(void (*)(void))t->resource->lpVtbl->GetDesc)(
         t->resource, &desc);
   ID3D12Device_GetCopyableFootprints(d3d12_device_get(d), &desc, sub, 1, 0, &fp, &rows, &row_size, &total);
   total = (UINT64)fp.Footprint.RowPitch * rows;
   if (!rows || row_size != (UINT64)fp.Footprint.Width * size || (uint64_t)fp.Footprint.Width * texel > row_pitch
         || total > d3d12_upload_capacity(d))
      return false;
   if (given > rows)
      given = rows;
   if (!d3d12_upload_alloc(d, (uint32_t)total, D3D12_TEXTURE_DATA_PLACEMENT_ALIGNMENT, &u))
   {
      d3d12_device_submit(d);
      if (!d3d12_upload_alloc(d, (uint32_t)total, D3D12_TEXTURE_DATA_PLACEMENT_ALIGNMENT, &u))
         return false;
   }
   for (y = 0; y < rows; y++)
   {
      unsigned char *row = (unsigned char *)u.cpu + (size_t)y * fp.Footprint.RowPitch;
      const unsigned char *in = src + (size_t)y * row_pitch + at;
      if (y >= given)
         memset(row, 0, (size_t)row_size);
      else if (texel == size)
         memcpy(row, in, (size_t)row_size);
      else
         for (x = 0; x < fp.Footprint.Width; x++)
            memcpy(row + (size_t)x * size, in + (size_t)x * texel, size);
   }
   memset(&dst, 0, sizeof(dst));
   dst.pResource = t->resource;
   dst.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
   dst.SubresourceIndex = sub;
   memset(&from, 0, sizeof(from));
   from.pResource = u.buffer;
   from.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
   from.PlacedFootprint = fp;
   from.PlacedFootprint.Offset = u.offset;
   ID3D12GraphicsCommandList_CopyTextureRegion(d3d12_device_list(d), &dst, 0, 0, 0, &from, NULL);
   return true;
}

/* A depth texture's mip and layer, its planes whole, from the texels the
 * core decodes: two octets a texel for D16, four for D32 and for D24S8
 * (depth in the low 24 bits, stencil the high octet), eight for D32S8
 * (depth, then stencil), or four for D32S8 with its stencil left as it is */
static bool upload_depth(d3d12_device *d, d3d12_texture *t, uint32_t mip, uint32_t slice,
      const unsigned char *src, uint32_t row_pitch, uint32_t slice_pitch)
{
   const UINT sub = mip + slice * t->mips;
   const UINT stencil = sub + t->mips * t->layers;
   const uint32_t w = mip_size(t->width, mip), given = slice_pitch / row_pitch;
   if (mip >= t->mips || slice >= t->layers)
      return false;
   d3d12_texture_transition(d, t, mip, 1, slice, 1, D3D12_RESOURCE_STATE_COPY_DEST);
   switch (t->made)
   {
      case DXGI_FORMAT_R16_TYPELESS:
         return upload_plane(d, t, sub, src, row_pitch, given, 2, 0, 2);
      case DXGI_FORMAT_R24G8_TYPELESS:
         return upload_plane(d, t, sub, src, row_pitch, given, 4, 0, 4)
               && upload_plane(d, t, stencil, src, row_pitch, given, 4, 3, 1);
      case DXGI_FORMAT_R32G8X24_TYPELESS:
         if (row_pitch < w * 8)
            return upload_plane(d, t, sub, src, row_pitch, given, 4, 0, 4);
         return upload_plane(d, t, sub, src, row_pitch, given, 8, 0, 4)
               && upload_plane(d, t, stencil, src, row_pitch, given, 8, 4, 1);
      default:
         return upload_plane(d, t, sub, src, row_pitch, given, 4, 0, 4);
   }
}

bool d3d12_texture_upload(d3d12_device *d, d3d12_texture *t, uint32_t mip, uint32_t slice,
      const void *data, uint32_t row_pitch, uint32_t slice_pitch)
{
   const unsigned side = dxgi_format_block_side(t->format), bytes = dxgi_format_block_bytes(t->format);
   const uint32_t w = mip_size(t->width, mip), h = mip_size(t->height, mip);
   const uint32_t blocks_w = (w + side - 1) / side, blocks_h = (h + side - 1) / side;
   const uint32_t row_bytes = blocks_w * bytes;
   const uint32_t pitch = (row_bytes + D3D12_TEXTURE_DATA_PITCH_ALIGNMENT - 1) & ~(D3D12_TEXTURE_DATA_PITCH_ALIGNMENT - 1);
   const bool is3d = t->dim == D3D12_DIM_3D;
   const unsigned char *src = (const unsigned char *)data;
   D3D12_TEXTURE_COPY_LOCATION dst, from;
   uint32_t rows, done, n, y;
   if (t->resource && row_pitch && dxgi_format_is_depth(t->format))
      return upload_depth(d, t, mip, slice, src, row_pitch, slice_pitch);
   if (!t->resource || !bytes || !row_pitch || mip >= t->mips || slice >= (is3d ? mip_size(t->depth, mip) : t->layers)
         || row_pitch < row_bytes)
      return false;
   rows = slice_pitch / row_pitch;
   if (rows > blocks_h)
      rows = blocks_h;
   d3d12_texture_transition(d, t, mip, 1, is3d ? 0 : slice, 1, D3D12_RESOURCE_STATE_COPY_DEST);
   memset(&dst, 0, sizeof(dst));
   dst.pResource = t->resource;
   dst.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
   dst.SubresourceIndex = is3d ? mip : mip + slice * t->mips;
   for (done = 0; done < rows; done += n)
   {
      d3d12_upload u;
      D3D12_BOX box;
      /* (half the ring at most: the rest for what else the list writes) */
      n = (UPLOAD_PIECE < d3d12_upload_capacity(d) / 2 ? UPLOAD_PIECE : d3d12_upload_capacity(d) / 2) / pitch;
      if (!n)
         n = 1;
      if (n > rows - done)
         n = rows - done;
      if (!d3d12_upload_alloc(d, n * pitch, D3D12_TEXTURE_DATA_PLACEMENT_ALIGNMENT, &u))
      {
         d3d12_device_submit(d);
         if (!d3d12_upload_alloc(d, n * pitch, D3D12_TEXTURE_DATA_PLACEMENT_ALIGNMENT, &u))
            return false;
         /* (the submit moved nothing: the texture's states are the list's) */
      }
      for (y = 0; y < n; y++)
         memcpy((unsigned char *)u.cpu + (size_t)y * pitch, src + (size_t)(done + y) * row_pitch, row_bytes);
      memset(&from, 0, sizeof(from));
      from.pResource = u.buffer;
      from.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
      from.PlacedFootprint.Offset = u.offset;
      from.PlacedFootprint.Footprint.Format = t->made;
      from.PlacedFootprint.Footprint.Width = blocks_w * side;
      from.PlacedFootprint.Footprint.Height = n * side;
      from.PlacedFootprint.Footprint.Depth = 1;
      from.PlacedFootprint.Footprint.RowPitch = pitch;
      /* (a compressed mip smaller than a block: its whole block, as the
       * runtime takes it) */
      box.left = box.top = box.front = 0;
      box.right = blocks_w * side;
      box.bottom = n * side;
      box.back = 1;
      ID3D12GraphicsCommandList_CopyTextureRegion(d3d12_device_list(d), &dst, 0, done * side, is3d ? slice : 0,
            &from, &box);
   }
   return true;
}

void d3d12_texture_clear_color(d3d12_device *d, d3d12_texture *t, uint32_t mip, uint32_t slice, const float rgba[4])
{
   const D3D12_CPU_DESCRIPTOR_HANDLE v = d3d12_texture_rtv(d, t, mip, slice, 1);
   if (!v.ptr)
      return;
   d3d12_texture_transition(d, t, mip, 1, t->dim == D3D12_DIM_3D ? 0 : slice, 1, D3D12_RESOURCE_STATE_RENDER_TARGET);
   ID3D12GraphicsCommandList_ClearRenderTargetView(d3d12_device_list(d), v, rgba, 0, NULL);
}

void d3d12_texture_clear_depth(d3d12_device *d, d3d12_texture *t, uint32_t mip, uint32_t slice,
      bool depth, bool stencil, float depth_value, uint8_t stencil_value)
{
   const D3D12_CPU_DESCRIPTOR_HANDLE v = d3d12_texture_dsv(d, t, mip, slice, 1);
   const D3D12_CLEAR_FLAGS flags = (D3D12_CLEAR_FLAGS)((depth ? D3D12_CLEAR_FLAG_DEPTH : 0)
         | (stencil && has_stencil(t->made) ? D3D12_CLEAR_FLAG_STENCIL : 0));
   if (!v.ptr || !flags)
      return;
   d3d12_texture_transition(d, t, mip, 1, slice, 1, D3D12_RESOURCE_STATE_DEPTH_WRITE);
   ID3D12GraphicsCommandList_ClearDepthStencilView(d3d12_device_list(d), v, flags, depth_value, stencil_value, 0, NULL);
}

void d3d12_texture_copy(d3d12_device *d, d3d12_texture *dst, uint32_t dst_mip, uint32_t dst_slice,
      uint32_t dst_x, uint32_t dst_y, d3d12_texture *src, uint32_t src_mip, uint32_t src_slice,
      uint32_t src_x, uint32_t src_y, uint32_t width, uint32_t height)
{
   const bool src3d = src->dim == D3D12_DIM_3D, dst3d = dst->dim == D3D12_DIM_3D;
   D3D12_TEXTURE_COPY_LOCATION to, from;
   D3D12_BOX box;
   d3d12_texture_transition(d, src, src_mip, 1, src3d ? 0 : src_slice, 1, D3D12_RESOURCE_STATE_COPY_SOURCE);
   d3d12_texture_transition(d, dst, dst_mip, 1, dst3d ? 0 : dst_slice, 1, D3D12_RESOURCE_STATE_COPY_DEST);
   memset(&to, 0, sizeof(to));
   to.pResource = dst->resource;
   to.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
   to.SubresourceIndex = dst3d ? dst_mip : dst_mip + dst_slice * dst->mips;
   memset(&from, 0, sizeof(from));
   from.pResource = src->resource;
   from.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
   from.SubresourceIndex = src3d ? src_mip : src_mip + src_slice * src->mips;
   box.left = src_x;
   box.top = src_y;
   box.front = src3d ? src_slice : 0;
   box.right = src_x + width;
   box.bottom = src_y + height;
   box.back = box.front + 1;
   ID3D12GraphicsCommandList_CopyTextureRegion(d3d12_device_list(d), &to, dst_x, dst_y, dst3d ? dst_slice : 0,
         &from, &box);
}

/* ---- formats ---- */

static bool format_takes(d3d12_device *d, DXGI_FORMAT f, D3D12_FORMAT_SUPPORT1 needs)
{
   D3D12_FEATURE_DATA_FORMAT_SUPPORT fs;
   memset(&fs, 0, sizeof(fs));
   fs.Format = f;
   return SUCCEEDED(ID3D12Device_CheckFeatureSupport(d3d12_device_get(d), D3D12_FEATURE_FORMAT_SUPPORT, &fs, sizeof(fs)))
         && (fs.Support1 & needs) == needs;
}

uint32_t d3d12_format_caps(d3d12_device *d)
{
   const D3D12_FORMAT_SUPPORT1 sample = (D3D12_FORMAT_SUPPORT1)(D3D12_FORMAT_SUPPORT1_TEXTURE2D
         | D3D12_FORMAT_SUPPORT1_SHADER_SAMPLE);
   uint32_t caps = 0;
   if (format_takes(d, DXGI_FORMAT_D24_UNORM_S8_UINT, D3D12_FORMAT_SUPPORT1_DEPTH_STENCIL))
      caps |= LATTE_CAP_D24_UNORM_S8_UINT;
   if (format_takes(d, DXGI_FORMAT_B5G6R5_UNORM, sample))
      caps |= LATTE_CAP_R5G6B5_UNORM_PACK;
   if (format_takes(d, DXGI_FORMAT_B5G5R5A1_UNORM, sample))
      caps |= LATTE_CAP_A1R5G5B5_UNORM_PACK;
   /* both spellings of each, as a texture may arrive as either */
   if (format_takes(d, DXGI_FORMAT_BC1_UNORM, sample) && format_takes(d, DXGI_FORMAT_BC1_UNORM_SRGB, sample))
      caps |= LATTE_CAP_BC1;
   if (format_takes(d, DXGI_FORMAT_BC2_UNORM, sample) && format_takes(d, DXGI_FORMAT_BC2_UNORM_SRGB, sample))
      caps |= LATTE_CAP_BC2;
   if (format_takes(d, DXGI_FORMAT_BC3_UNORM, sample) && format_takes(d, DXGI_FORMAT_BC3_UNORM_SRGB, sample))
      caps |= LATTE_CAP_BC3;
   if (format_takes(d, DXGI_FORMAT_BC4_UNORM, sample) && format_takes(d, DXGI_FORMAT_BC4_SNORM, sample))
      caps |= LATTE_CAP_BC4;
   if (format_takes(d, DXGI_FORMAT_BC5_UNORM, sample) && format_takes(d, DXGI_FORMAT_BC5_SNORM, sample))
      caps |= LATTE_CAP_BC5;
   return caps;
}

/* ---- reads ---- */

void d3d12_readback_pool_init(d3d12_readback_pool *p)
{
   memset(p, 0, sizeof(*p));
}

void d3d12_readback_pool_free(d3d12_device *d, d3d12_readback_pool *p)
{
   unsigned i;
   for (i = 0; i < D3D12_READBACKS; i++)
      if (p->slots[i].buffer)
         d3d12_device_release(d, (IUnknown *)p->slots[i].buffer);
   memset(p, 0, sizeof(*p));
}

/* A free slot with room for @size: one that has it, else an empty one or
 * the smallest free one made anew. -1 where all are taken. */
static int readback_slot(d3d12_device *d, d3d12_readback_pool *p, uint64_t size)
{
   D3D12_HEAP_PROPERTIES hp;
   D3D12_RESOURCE_DESC rd;
   uint64_t cap = 65536;
   int i, best = -1;
   for (i = 0; i < D3D12_READBACKS; i++)
      if (!p->slots[i].busy && p->slots[i].buffer && p->slots[i].size >= size
            && (best < 0 || p->slots[i].size < p->slots[best].size))
         best = i;
   if (best >= 0)
      return best;
   for (i = 0; i < D3D12_READBACKS; i++)
      if (!p->slots[i].busy && (best < 0 || !p->slots[i].buffer
               || (p->slots[best].buffer && p->slots[i].size < p->slots[best].size)))
         best = i;
   if (best < 0)
      return -1;
   if (p->slots[best].buffer)
      d3d12_device_release(d, (IUnknown *)p->slots[best].buffer);
   memset(&p->slots[best], 0, sizeof(p->slots[best]));
   while (cap < size)
      cap *= 2;
   memset(&hp, 0, sizeof(hp));
   hp.Type = D3D12_HEAP_TYPE_READBACK;
   memset(&rd, 0, sizeof(rd));
   rd.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
   rd.Width = cap;
   rd.Height = 1;
   rd.DepthOrArraySize = 1;
   rd.MipLevels = 1;
   rd.SampleDesc.Count = 1;
   rd.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
   if (FAILED(ID3D12Device_CreateCommittedResource(d3d12_device_get(d), &hp, D3D12_HEAP_FLAG_NONE, &rd,
         D3D12_RESOURCE_STATE_COPY_DEST, NULL, &IID_ID3D12Resource, (void **)&p->slots[best].buffer)))
   {
      p->slots[best].buffer = NULL;
      return -1;
   }
   if (FAILED(ID3D12Resource_Map(p->slots[best].buffer, 0, NULL, (void **)&p->slots[best].mem)))
   {
      ID3D12Resource_Release(p->slots[best].buffer);
      memset(&p->slots[best], 0, sizeof(p->slots[best]));
      return -1;
   }
   p->slots[best].size = cap;
   p->made++;
   return best;
}

bool d3d12_readback_start(d3d12_device *d, d3d12_readback_pool *p, d3d12_readback *r, d3d12_texture *t,
      uint32_t mip, uint32_t slice)
{
   const bool is3d = t->dim == D3D12_DIM_3D;
   D3D12_RESOURCE_DESC desc;
   D3D12_PLACED_SUBRESOURCE_FOOTPRINT fp;
   D3D12_TEXTURE_COPY_LOCATION to, from;
   D3D12_BOX box;
   UINT rows = 0;
   UINT64 row_size = 0, total = 0;
   const UINT sub = is3d ? mip : mip + slice * t->mips;
   int slot;
   r->slot = -1;
   if (!t->resource || mip >= t->mips || slice >= (is3d ? mip_size(t->depth, mip) : t->layers))
      return false;
   ((void (STDMETHODCALLTYPE *)(ID3D12Resource *, D3D12_RESOURCE_DESC *))(void (*)(void))t->resource->lpVtbl->GetDesc)(
         t->resource, &desc);
   ID3D12Device_GetCopyableFootprints(d3d12_device_get(d), &desc, sub, 1, 0, &fp, &rows, &row_size, &total);
   /* (one depth slice of a 3D texture's mip) */
   fp.Footprint.Depth = 1;
   total = (UINT64)fp.Footprint.RowPitch * rows;
   slot = readback_slot(d, p, total);
   if (slot < 0)
      return false;
   d3d12_texture_transition(d, t, mip, 1, is3d ? 0 : slice, 1, D3D12_RESOURCE_STATE_COPY_SOURCE);
   fp.Offset = 0;
   memset(&to, 0, sizeof(to));
   to.pResource = p->slots[slot].buffer;
   to.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
   to.PlacedFootprint = fp;
   memset(&from, 0, sizeof(from));
   from.pResource = t->resource;
   from.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
   from.SubresourceIndex = sub;
   box.left = box.top = 0;
   box.right = fp.Footprint.Width;
   box.bottom = fp.Footprint.Height;
   box.front = is3d ? slice : 0;
   box.back = box.front + 1;
   ID3D12GraphicsCommandList_CopyTextureRegion(d3d12_device_list(d), &to, 0, 0, 0, &from, &box);
   p->slots[slot].busy = true;
   r->slot = slot;
   r->fence = d3d12_device_pending(d);
   r->row_pitch = fp.Footprint.RowPitch;
   r->rows = rows;
   r->offset = 0;
   return true;
}

bool d3d12_readback_ready(d3d12_device *d, const d3d12_readback *r)
{
   return r->slot >= 0 && d3d12_device_completed(d) >= r->fence;
}

const void *d3d12_readback_data(d3d12_device *d, d3d12_readback_pool *p, d3d12_readback *r, uint32_t *row_pitch, bool wait)
{
   if (r->slot < 0)
      return NULL;
   if (!d3d12_readback_ready(d, r))
   {
      if (!wait)
         return NULL;
      if (r->fence == d3d12_device_pending(d))
         d3d12_device_submit(d);
      d3d12_device_wait(d, r->fence);
      if (!d3d12_readback_ready(d, r))
         return NULL;
   }
   *row_pitch = r->row_pitch;
   return p->slots[r->slot].mem + r->offset;
}

void d3d12_readback_release(d3d12_readback_pool *p, d3d12_readback *r)
{
   if (r->slot >= 0 && r->slot < D3D12_READBACKS)
      p->slots[r->slot].busy = false;
   r->slot = -1;
}
