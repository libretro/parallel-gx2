/* The Direct3D 11 renderer's device layer (d3d11_device.h). C89. */

#include <stdlib.h>
#include <string.h>

#include <gfx/shaders/rslc.h>
#include <retro_atomic.h>

#include "d3d11_device.h"
#include "../latte_format.h"

/* (D3D11CalcSubresource is the C++ headers' alone) */
#define D3D11_SUBRESOURCE(mip, slice, mips) ((mip) + (slice) * (mips))

#define D3D11_STATE_SLOTS   512u
#define D3D11_LAYOUT_SLOTS  1024u

struct d3d11_state_slot
{
   uint64_t hash;
   void *desc;          /* a copy of the description, compared on a hit */
   IUnknown *object;
};

struct d3d11_layout_slot
{
   uint64_t hash;
   uint32_t vs;
   uint32_t count;
   D3D11_INPUT_ELEMENT_DESC elements[32];
   char names[32][16];
   ID3D11InputLayout *layout;
};

struct d3d11_ring
{
   ID3D11Buffer *buffer;
   uint32_t size;
   uint32_t head;
};

struct d3d11_device
{
   ID3D11Device *device;
   ID3D11DeviceContext1 *context;
   struct d3d11_ring rings[2];
   struct d3d11_state_slot blend[D3D11_STATE_SLOTS], depth[D3D11_STATE_SLOTS],
         raster[D3D11_STATE_SLOTS], sampler[D3D11_STATE_SLOTS];
   struct d3d11_layout_slot *layouts;
   retro_atomic_int_t next_shader_id; /* shaders are made on any thread */
   uint32_t epoch; /* d3d11_device_forget_bindings */
};

static uint64_t hash_bytes(const void *p, size_t n, uint64_t h)
{
   const unsigned char *b = (const unsigned char *)p;
   size_t i;
   for (i = 0; i < n; i++)
   {
      h ^= b[i];
      h *= 0x100000001b3ull;
   }
   return h;
}

/* ------------------------------------------------------------------ */
/* The device                                                          */
/* ------------------------------------------------------------------ */

static bool ring_make(d3d11_device *d, struct d3d11_ring *r, UINT bind, uint32_t bytes)
{
   D3D11_BUFFER_DESC desc;
   memset(&desc, 0, sizeof(desc));
   desc.ByteWidth = bytes;
   desc.Usage = D3D11_USAGE_DYNAMIC;
   desc.BindFlags = bind;
   desc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
   r->size = bytes;
   r->head = bytes; /* (the first write discards: a buffer's first map) */
   return SUCCEEDED(ID3D11Device_CreateBuffer(d->device, &desc, NULL, &r->buffer));
}

d3d11_device *d3d11_device_new(ID3D11Device *device, ID3D11DeviceContext *context, uint32_t ring_bytes)
{
   D3D11_FEATURE_DATA_D3D11_OPTIONS options;
   d3d11_device *d;
   memset(&options, 0, sizeof(options));
   if (FAILED(ID3D11Device_CheckFeatureSupport(device, D3D11_FEATURE_D3D11_OPTIONS, &options, sizeof(options)))
         || !options.ConstantBufferOffsetting || !options.MapNoOverwriteOnDynamicConstantBuffer)
      return NULL;
   d = (d3d11_device *)calloc(1, sizeof(*d));
   if (!d)
      return NULL;
   d->device = device;
   ID3D11Device_AddRef(device);
   d->layouts = (struct d3d11_layout_slot *)calloc(D3D11_LAYOUT_SLOTS, sizeof(*d->layouts));
   if (!d->layouts
         || FAILED(ID3D11DeviceContext_QueryInterface(context, &IID_ID3D11DeviceContext1, (void **)&d->context))
         || !ring_make(d, &d->rings[D3D11_RING_CONSTANTS], D3D11_BIND_CONSTANT_BUFFER, ring_bytes)
         || !ring_make(d, &d->rings[D3D11_RING_GEOMETRY], D3D11_BIND_VERTEX_BUFFER | D3D11_BIND_INDEX_BUFFER, ring_bytes))
   {
      d3d11_device_free(d);
      return NULL;
   }
   retro_atomic_int_init(&d->next_shader_id, 1);
   return d;
}

static void states_free(struct d3d11_state_slot *slots)
{
   unsigned i;
   for (i = 0; i < D3D11_STATE_SLOTS; i++)
   {
      if (slots[i].object)
         IUnknown_Release(slots[i].object);
      free(slots[i].desc);
   }
}

void d3d11_device_free(d3d11_device *d)
{
   unsigned i;
   if (!d)
      return;
   states_free(d->blend);
   states_free(d->depth);
   states_free(d->raster);
   states_free(d->sampler);
   if (d->layouts)
      for (i = 0; i < D3D11_LAYOUT_SLOTS; i++)
         if (d->layouts[i].layout)
            ID3D11InputLayout_Release(d->layouts[i].layout);
   free(d->layouts);
   for (i = 0; i < 2; i++)
      if (d->rings[i].buffer)
         ID3D11Buffer_Release(d->rings[i].buffer);
   if (d->context)
      ID3D11DeviceContext1_Release(d->context);
   ID3D11Device_Release(d->device);
   free(d);
}

ID3D11Device *d3d11_device_get(d3d11_device *d)
{
   return d->device;
}

ID3D11DeviceContext1 *d3d11_device_context(d3d11_device *d)
{
   return d->context;
}

void d3d11_device_forget_bindings(d3d11_device *d)
{
   d->epoch++;
}

uint32_t d3d11_device_bindings_epoch(const d3d11_device *d)
{
   return d->epoch;
}

/* ------------------------------------------------------------------ */
/* Formats                                                             */
/* ------------------------------------------------------------------ */

DXGI_FORMAT d3d11_format_from_vk(unsigned vk)
{
   switch (vk)
   {
      case 4:   return DXGI_FORMAT_B5G6R5_UNORM;      /* R5G6B5_UNORM_PACK16: R high */
      case 8:   return DXGI_FORMAT_B5G5R5A1_UNORM;    /* A1R5G5B5_UNORM_PACK16 */
      case 9:   return DXGI_FORMAT_R8_UNORM;
      case 10:  return DXGI_FORMAT_R8_SNORM;
      case 13:  return DXGI_FORMAT_R8_UINT;
      case 16:  return DXGI_FORMAT_R8G8_UNORM;
      case 17:  return DXGI_FORMAT_R8G8_SNORM;
      case 37:  return DXGI_FORMAT_R8G8B8A8_UNORM;
      case 38:  return DXGI_FORMAT_R8G8B8A8_SNORM;
      case 41:  return DXGI_FORMAT_R8G8B8A8_UINT;
      case 42:  return DXGI_FORMAT_R8G8B8A8_SINT;
      case 43:  return DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
      case 64:  return DXGI_FORMAT_R10G10B10A2_UNORM;  /* A2B10G10R10_UNORM_PACK32: R low */
      case 70:  return DXGI_FORMAT_R16_UNORM;
      case 71:  return DXGI_FORMAT_R16_SNORM;
      case 74:  return DXGI_FORMAT_R16_UINT;
      case 76:  return DXGI_FORMAT_R16_FLOAT;
      case 77:  return DXGI_FORMAT_R16G16_UNORM;
      case 83:  return DXGI_FORMAT_R16G16_FLOAT;
      case 91:  return DXGI_FORMAT_R16G16B16A16_UNORM;
      case 92:  return DXGI_FORMAT_R16G16B16A16_SNORM;
      case 95:  return DXGI_FORMAT_R16G16B16A16_UINT;
      case 97:  return DXGI_FORMAT_R16G16B16A16_FLOAT;
      case 98:  return DXGI_FORMAT_R32_UINT;
      case 100: return DXGI_FORMAT_R32_FLOAT;
      case 101: return DXGI_FORMAT_R32G32_UINT;
      case 103: return DXGI_FORMAT_R32G32_FLOAT;
      case 107: return DXGI_FORMAT_R32G32B32A32_UINT;
      case 109: return DXGI_FORMAT_R32G32B32A32_FLOAT;
      case 122: return DXGI_FORMAT_R11G11B10_FLOAT;    /* B10G11R11_UFLOAT_PACK32: R low */
      case 124: return DXGI_FORMAT_R16_TYPELESS;       /* D16_UNORM */
      case 126: return DXGI_FORMAT_R32_TYPELESS;       /* D32_SFLOAT */
      case 129: return DXGI_FORMAT_R24G8_TYPELESS;     /* D24_UNORM_S8_UINT */
      case 130: return DXGI_FORMAT_R32G8X24_TYPELESS;  /* D32_SFLOAT_S8_UINT */
      case 133: return DXGI_FORMAT_BC1_UNORM;
      case 134: return DXGI_FORMAT_BC1_UNORM_SRGB;
      case 135: return DXGI_FORMAT_BC2_UNORM;
      case 136: return DXGI_FORMAT_BC2_UNORM_SRGB;
      case 137: return DXGI_FORMAT_BC3_UNORM;
      case 138: return DXGI_FORMAT_BC3_UNORM_SRGB;
      case 139: return DXGI_FORMAT_BC4_UNORM;
      case 140: return DXGI_FORMAT_BC4_SNORM;
      case 141: return DXGI_FORMAT_BC5_UNORM;
      case 142: return DXGI_FORMAT_BC5_SNORM;
      default:  return DXGI_FORMAT_UNKNOWN; /* the 4-bit, 5-5-5-1 and signed 10-bit layouts Direct3D lays out otherwise */
   }
}

static bool d3d11_format_takes(d3d11_device *d, DXGI_FORMAT f, UINT needs)
{
   UINT support = 0;
   return SUCCEEDED(ID3D11Device_CheckFormatSupport(d->device, f, &support)) && (support & needs) == needs;
}

uint32_t d3d11_format_caps(d3d11_device *d)
{
   const UINT sample = D3D11_FORMAT_SUPPORT_TEXTURE2D | D3D11_FORMAT_SUPPORT_SHADER_SAMPLE;
   uint32_t caps = 0;
   if (d3d11_format_takes(d, DXGI_FORMAT_D24_UNORM_S8_UINT, D3D11_FORMAT_SUPPORT_DEPTH_STENCIL))
      caps |= LATTE_CAP_D24_UNORM_S8_UINT;
   if (d3d11_format_takes(d, DXGI_FORMAT_B5G6R5_UNORM, sample))
      caps |= LATTE_CAP_R5G6B5_UNORM_PACK;
   if (d3d11_format_takes(d, DXGI_FORMAT_B5G5R5A1_UNORM, sample))
      caps |= LATTE_CAP_A1R5G5B5_UNORM_PACK;
   /* both spellings of each, as a texture may arrive as either */
   if (d3d11_format_takes(d, DXGI_FORMAT_BC1_UNORM, sample) && d3d11_format_takes(d, DXGI_FORMAT_BC1_UNORM_SRGB, sample))
      caps |= LATTE_CAP_BC1;
   if (d3d11_format_takes(d, DXGI_FORMAT_BC2_UNORM, sample) && d3d11_format_takes(d, DXGI_FORMAT_BC2_UNORM_SRGB, sample))
      caps |= LATTE_CAP_BC2;
   if (d3d11_format_takes(d, DXGI_FORMAT_BC3_UNORM, sample) && d3d11_format_takes(d, DXGI_FORMAT_BC3_UNORM_SRGB, sample))
      caps |= LATTE_CAP_BC3;
   if (d3d11_format_takes(d, DXGI_FORMAT_BC4_UNORM, sample) && d3d11_format_takes(d, DXGI_FORMAT_BC4_SNORM, sample))
      caps |= LATTE_CAP_BC4;
   if (d3d11_format_takes(d, DXGI_FORMAT_BC5_UNORM, sample) && d3d11_format_takes(d, DXGI_FORMAT_BC5_SNORM, sample))
      caps |= LATTE_CAP_BC5;
   return caps;
}

DXGI_FORMAT d3d11_format_typeless(DXGI_FORMAT f)
{
   switch (f)
   {
      case DXGI_FORMAT_R8_UNORM: case DXGI_FORMAT_R8_SNORM: case DXGI_FORMAT_R8_UINT: case DXGI_FORMAT_R8_SINT:
         return DXGI_FORMAT_R8_TYPELESS;
      case DXGI_FORMAT_R8G8_UNORM: case DXGI_FORMAT_R8G8_SNORM: case DXGI_FORMAT_R8G8_UINT: case DXGI_FORMAT_R8G8_SINT:
         return DXGI_FORMAT_R8G8_TYPELESS;
      case DXGI_FORMAT_R8G8B8A8_UNORM: case DXGI_FORMAT_R8G8B8A8_SNORM: case DXGI_FORMAT_R8G8B8A8_UINT:
      case DXGI_FORMAT_R8G8B8A8_SINT: case DXGI_FORMAT_R8G8B8A8_UNORM_SRGB:
         return DXGI_FORMAT_R8G8B8A8_TYPELESS;
      case DXGI_FORMAT_R10G10B10A2_UNORM: case DXGI_FORMAT_R10G10B10A2_UINT:
         return DXGI_FORMAT_R10G10B10A2_TYPELESS;
      case DXGI_FORMAT_R16_UNORM: case DXGI_FORMAT_R16_SNORM: case DXGI_FORMAT_R16_UINT: case DXGI_FORMAT_R16_SINT:
      case DXGI_FORMAT_R16_FLOAT:
         return DXGI_FORMAT_R16_TYPELESS;
      case DXGI_FORMAT_R16G16_UNORM: case DXGI_FORMAT_R16G16_SNORM: case DXGI_FORMAT_R16G16_UINT:
      case DXGI_FORMAT_R16G16_SINT: case DXGI_FORMAT_R16G16_FLOAT:
         return DXGI_FORMAT_R16G16_TYPELESS;
      case DXGI_FORMAT_R16G16B16A16_UNORM: case DXGI_FORMAT_R16G16B16A16_SNORM: case DXGI_FORMAT_R16G16B16A16_UINT:
      case DXGI_FORMAT_R16G16B16A16_SINT: case DXGI_FORMAT_R16G16B16A16_FLOAT:
         return DXGI_FORMAT_R16G16B16A16_TYPELESS;
      case DXGI_FORMAT_R32_UINT: case DXGI_FORMAT_R32_SINT: case DXGI_FORMAT_R32_FLOAT:
         return DXGI_FORMAT_R32_TYPELESS;
      case DXGI_FORMAT_R32G32_UINT: case DXGI_FORMAT_R32G32_SINT: case DXGI_FORMAT_R32G32_FLOAT:
         return DXGI_FORMAT_R32G32_TYPELESS;
      case DXGI_FORMAT_R32G32B32A32_UINT: case DXGI_FORMAT_R32G32B32A32_SINT: case DXGI_FORMAT_R32G32B32A32_FLOAT:
         return DXGI_FORMAT_R32G32B32A32_TYPELESS;
      case DXGI_FORMAT_BC1_UNORM: case DXGI_FORMAT_BC1_UNORM_SRGB: return DXGI_FORMAT_BC1_TYPELESS;
      case DXGI_FORMAT_BC2_UNORM: case DXGI_FORMAT_BC2_UNORM_SRGB: return DXGI_FORMAT_BC2_TYPELESS;
      case DXGI_FORMAT_BC3_UNORM: case DXGI_FORMAT_BC3_UNORM_SRGB: return DXGI_FORMAT_BC3_TYPELESS;
      case DXGI_FORMAT_BC4_UNORM: case DXGI_FORMAT_BC4_SNORM: return DXGI_FORMAT_BC4_TYPELESS;
      case DXGI_FORMAT_BC5_UNORM: case DXGI_FORMAT_BC5_SNORM: return DXGI_FORMAT_BC5_TYPELESS;
      default:
         return DXGI_FORMAT_UNKNOWN;
   }
}

bool d3d11_format_is_depth(DXGI_FORMAT f)
{
   return f == DXGI_FORMAT_R16_TYPELESS || f == DXGI_FORMAT_R32_TYPELESS
         || f == DXGI_FORMAT_R24G8_TYPELESS || f == DXGI_FORMAT_R32G8X24_TYPELESS;
}

DXGI_FORMAT d3d11_format_depth_view(DXGI_FORMAT f)
{
   switch (f)
   {
      case DXGI_FORMAT_R16_TYPELESS:      return DXGI_FORMAT_D16_UNORM;
      case DXGI_FORMAT_R32_TYPELESS:      return DXGI_FORMAT_D32_FLOAT;
      case DXGI_FORMAT_R24G8_TYPELESS:    return DXGI_FORMAT_D24_UNORM_S8_UINT;
      case DXGI_FORMAT_R32G8X24_TYPELESS: return DXGI_FORMAT_D32_FLOAT_S8X24_UINT;
      default:                            return DXGI_FORMAT_UNKNOWN;
   }
}

DXGI_FORMAT d3d11_format_shader_view(DXGI_FORMAT f, bool stencil)
{
   switch (f)
   {
      case DXGI_FORMAT_R16_TYPELESS:      return DXGI_FORMAT_R16_UNORM;
      case DXGI_FORMAT_R32_TYPELESS:      return DXGI_FORMAT_R32_FLOAT;
      case DXGI_FORMAT_R24G8_TYPELESS:
         return stencil ? DXGI_FORMAT_X24_TYPELESS_G8_UINT : DXGI_FORMAT_R24_UNORM_X8_TYPELESS;
      case DXGI_FORMAT_R32G8X24_TYPELESS:
         return stencil ? DXGI_FORMAT_X32_TYPELESS_G8X24_UINT : DXGI_FORMAT_R32_FLOAT_X8X24_TYPELESS;
      default:                            return f;
   }
}

unsigned d3d11_format_block_side(DXGI_FORMAT f)
{
   return (f >= DXGI_FORMAT_BC1_TYPELESS && f <= DXGI_FORMAT_BC5_SNORM) ? 4 : 1;
}

unsigned d3d11_format_block_bytes(DXGI_FORMAT f)
{
   switch (f)
   {
      case DXGI_FORMAT_R32G32B32A32_FLOAT: case DXGI_FORMAT_R32G32B32A32_UINT:
      case DXGI_FORMAT_BC2_UNORM: case DXGI_FORMAT_BC2_UNORM_SRGB:
      case DXGI_FORMAT_BC3_UNORM: case DXGI_FORMAT_BC3_UNORM_SRGB:
      case DXGI_FORMAT_BC5_UNORM: case DXGI_FORMAT_BC5_SNORM:
         return 16;
      case DXGI_FORMAT_R16G16B16A16_FLOAT: case DXGI_FORMAT_R16G16B16A16_UNORM:
      case DXGI_FORMAT_R16G16B16A16_SNORM: case DXGI_FORMAT_R16G16B16A16_UINT:
      case DXGI_FORMAT_R32G32_FLOAT: case DXGI_FORMAT_R32G32_UINT:
      case DXGI_FORMAT_R32G8X24_TYPELESS:
      case DXGI_FORMAT_BC1_UNORM: case DXGI_FORMAT_BC1_UNORM_SRGB:
      case DXGI_FORMAT_BC4_UNORM: case DXGI_FORMAT_BC4_SNORM:
         return 8;
      case DXGI_FORMAT_R8G8B8A8_UNORM: case DXGI_FORMAT_R8G8B8A8_SNORM:
      case DXGI_FORMAT_R8G8B8A8_UINT: case DXGI_FORMAT_R8G8B8A8_SINT:
      case DXGI_FORMAT_R8G8B8A8_UNORM_SRGB: case DXGI_FORMAT_R10G10B10A2_UNORM:
      case DXGI_FORMAT_R16G16_UNORM: case DXGI_FORMAT_R16G16_FLOAT:
      case DXGI_FORMAT_R32_FLOAT: case DXGI_FORMAT_R32_UINT: case DXGI_FORMAT_R32_TYPELESS:
      case DXGI_FORMAT_R11G11B10_FLOAT: case DXGI_FORMAT_R24G8_TYPELESS:
         return 4;
      case DXGI_FORMAT_R8G8_UNORM: case DXGI_FORMAT_R8G8_SNORM:
      case DXGI_FORMAT_R16_UNORM: case DXGI_FORMAT_R16_SNORM: case DXGI_FORMAT_R16_UINT:
      case DXGI_FORMAT_R16_FLOAT: case DXGI_FORMAT_R16_TYPELESS:
      case DXGI_FORMAT_B5G6R5_UNORM: case DXGI_FORMAT_B5G5R5A1_UNORM:
         return 2;
      case DXGI_FORMAT_R8_UNORM: case DXGI_FORMAT_R8_SNORM: case DXGI_FORMAT_R8_UINT:
         return 1;
      default:
         return 0;
   }
}

/* ------------------------------------------------------------------ */
/* Textures                                                            */
/* ------------------------------------------------------------------ */

static bool texture_make(d3d11_device *d, d3d11_texture *t, enum d3d11_dim dim, DXGI_FORMAT format,
      uint32_t width, uint32_t height, uint32_t depth, uint32_t mips, uint32_t samples, bool typed)
{
   const bool is_depth = d3d11_format_is_depth(format);
   const bool compressed = d3d11_format_block_side(format) > 1;
   const DXGI_FORMAT family = d3d11_format_typeless(format);
   const DXGI_FORMAT made = family != DXGI_FORMAT_UNKNOWN && !typed ? family : format;
   UINT bind = D3D11_BIND_SHADER_RESOURCE;
   HRESULT hr;
   memset(t, 0, sizeof(*t));
   if (is_depth)
      bind |= D3D11_BIND_DEPTH_STENCIL;
   else if (!compressed)
      bind |= D3D11_BIND_RENDER_TARGET;
   if (!depth)
      depth = 1;
   if (!mips)
      mips = 1;
   if (!samples)
      samples = 1;
   if (dim == D3D11_DIM_1D)
   {
      D3D11_TEXTURE1D_DESC desc;
      memset(&desc, 0, sizeof(desc));
      desc.Width = width;
      desc.MipLevels = mips;
      desc.ArraySize = depth;
      desc.Format = made;
      desc.Usage = D3D11_USAGE_DEFAULT;
      desc.BindFlags = bind;
      hr = ID3D11Device_CreateTexture1D(d->device, &desc, NULL, (ID3D11Texture1D **)&t->resource);
   }
   else if (dim == D3D11_DIM_3D)
   {
      D3D11_TEXTURE3D_DESC desc;
      memset(&desc, 0, sizeof(desc));
      desc.Width = width;
      desc.Height = height;
      desc.Depth = depth;
      desc.MipLevels = mips;
      desc.Format = made;
      desc.Usage = D3D11_USAGE_DEFAULT;
      desc.BindFlags = bind;
      hr = ID3D11Device_CreateTexture3D(d->device, &desc, NULL, (ID3D11Texture3D **)&t->resource);
   }
   else
   {
      D3D11_TEXTURE2D_DESC desc;
      memset(&desc, 0, sizeof(desc));
      desc.Width = width;
      desc.Height = height;
      desc.MipLevels = dim == D3D11_DIM_2D_MS ? 1 : mips;
      desc.ArraySize = depth;
      desc.Format = made;
      desc.SampleDesc.Count = dim == D3D11_DIM_2D_MS ? samples : 1;
      desc.Usage = D3D11_USAGE_DEFAULT;
      desc.BindFlags = bind;
      if ((dim == D3D11_DIM_CUBE || dim == D3D11_DIM_CUBE_ARRAY) && depth % 6 == 0)
         desc.MiscFlags = D3D11_RESOURCE_MISC_TEXTURECUBE;
      hr = ID3D11Device_CreateTexture2D(d->device, &desc, NULL, (ID3D11Texture2D **)&t->resource);
   }
   if (FAILED(hr))
   {
      t->resource = NULL;
      return false;
   }
   t->dim = dim;
   t->format = format;
   t->width = width;
   t->height = height;
   t->depth = depth;
   t->mips = dim == D3D11_DIM_2D_MS ? 1 : mips;
   t->samples = samples;
   t->depth_target = is_depth;
   return true;
}

bool d3d11_texture_make(d3d11_device *d, d3d11_texture *t, enum d3d11_dim dim, DXGI_FORMAT format,
      uint32_t width, uint32_t height, uint32_t depth, uint32_t mips, uint32_t samples)
{
   return texture_make(d, t, dim, format, width, height, depth, mips, samples, false);
}

bool d3d11_texture_make_typed(d3d11_device *d, d3d11_texture *t, enum d3d11_dim dim, DXGI_FORMAT format,
      uint32_t width, uint32_t height, uint32_t depth, uint32_t mips, uint32_t samples)
{
   return texture_make(d, t, dim, format, width, height, depth, mips, samples, true);
}

void d3d11_texture_free(d3d11_texture *t)
{
   unsigned i;
   for (i = 0; i < D3D11_TEXTURE_VIEWS; i++)
      if (t->views[i].view)
         ID3D11View_Release(t->views[i].view);
   if (t->resource)
      ID3D11Resource_Release(t->resource);
   memset(t, 0, sizeof(*t));
}

/* A view's key: its kind, mips and slices; 0 is no view */
static uint64_t view_key(unsigned kind, uint32_t mip, uint32_t mips, uint32_t first, uint32_t count, bool stencil,
      DXGI_FORMAT format)
{
   return ((uint64_t)kind + 1) | ((uint64_t)stencil << 3) | ((uint64_t)(mip & 0xFF) << 4)
         | ((uint64_t)(mips & 0xFF) << 12) | ((uint64_t)(first & 0xFFFF) << 20) | ((uint64_t)(count & 0xFFFF) << 36)
         | ((uint64_t)(format & 0xFF) << 52);
}

/* The view of @key kept with the texture, or the free place for it in @place */
static ID3D11View *view_find(d3d11_texture *t, uint64_t key, int *place)
{
   unsigned i;
   *place = -1;
   for (i = 0; i < D3D11_TEXTURE_VIEWS; i++)
   {
      if (t->views[i].key == key)
         return t->views[i].view;
      if (!t->views[i].view && *place < 0)
         *place = (int)i;
   }
   return NULL;
}

static bool is_array(const d3d11_texture *t)
{
   return t->dim == D3D11_DIM_2D_ARRAY || t->dim == D3D11_DIM_CUBE || t->dim == D3D11_DIM_CUBE_ARRAY
         || (t->dim == D3D11_DIM_1D && t->depth > 1) || (t->dim == D3D11_DIM_2D_MS && t->depth > 1)
         || (t->dim == D3D11_DIM_2D && t->depth > 1);
}

ID3D11RenderTargetView *d3d11_texture_rtv(d3d11_device *d, d3d11_texture *t, uint32_t mip, uint32_t first, uint32_t count)
{
   return d3d11_texture_rtv_as(d, t, mip, first, count, DXGI_FORMAT_UNKNOWN);
}

ID3D11RenderTargetView *d3d11_texture_rtv_as(d3d11_device *d, d3d11_texture *t, uint32_t mip, uint32_t first,
      uint32_t count, DXGI_FORMAT format)
{
   const uint64_t key = view_key(0, mip, 1, first, count, false, format);
   D3D11_RENDER_TARGET_VIEW_DESC desc;
   ID3D11RenderTargetView *v;
   int place;
   v = (ID3D11RenderTargetView *)view_find(t, key, &place);
   if (v || place < 0 || t->depth_target)
      return v;
   memset(&desc, 0, sizeof(desc));
   desc.Format = format != DXGI_FORMAT_UNKNOWN ? format : t->format;
   switch (t->dim)
   {
      case D3D11_DIM_1D:
         desc.ViewDimension = D3D11_RTV_DIMENSION_TEXTURE1DARRAY;
         desc.Texture1DArray.MipSlice = mip;
         desc.Texture1DArray.FirstArraySlice = first;
         desc.Texture1DArray.ArraySize = count;
         break;
      case D3D11_DIM_3D:
         desc.ViewDimension = D3D11_RTV_DIMENSION_TEXTURE3D;
         desc.Texture3D.MipSlice = mip;
         desc.Texture3D.FirstWSlice = first;
         desc.Texture3D.WSize = count;
         break;
      case D3D11_DIM_2D_MS:
         desc.ViewDimension = D3D11_RTV_DIMENSION_TEXTURE2DMSARRAY;
         desc.Texture2DMSArray.FirstArraySlice = first;
         desc.Texture2DMSArray.ArraySize = count;
         break;
      default:
         desc.ViewDimension = D3D11_RTV_DIMENSION_TEXTURE2DARRAY;
         desc.Texture2DArray.MipSlice = mip;
         desc.Texture2DArray.FirstArraySlice = first;
         desc.Texture2DArray.ArraySize = count;
         break;
   }
   if (FAILED(ID3D11Device_CreateRenderTargetView(d->device, t->resource, &desc, &v)))
      return NULL;
   t->views[place].key = key;
   t->views[place].view = (ID3D11View *)v;
   return v;
}

ID3D11DepthStencilView *d3d11_texture_dsv(d3d11_device *d, d3d11_texture *t, uint32_t mip, uint32_t first, uint32_t count)
{
   const uint64_t key = view_key(1, mip, 1, first, count, false, DXGI_FORMAT_UNKNOWN);
   D3D11_DEPTH_STENCIL_VIEW_DESC desc;
   ID3D11DepthStencilView *v;
   int place;
   v = (ID3D11DepthStencilView *)view_find(t, key, &place);
   if (v || place < 0 || !t->depth_target)
      return v;
   memset(&desc, 0, sizeof(desc));
   desc.Format = d3d11_format_depth_view(t->format);
   if (t->dim == D3D11_DIM_2D_MS)
   {
      desc.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2DMSARRAY;
      desc.Texture2DMSArray.FirstArraySlice = first;
      desc.Texture2DMSArray.ArraySize = count;
   }
   else
   {
      desc.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2DARRAY;
      desc.Texture2DArray.MipSlice = mip;
      desc.Texture2DArray.FirstArraySlice = first;
      desc.Texture2DArray.ArraySize = count;
   }
   if (FAILED(ID3D11Device_CreateDepthStencilView(d->device, t->resource, &desc, &v)))
      return NULL;
   t->views[place].key = key;
   t->views[place].view = (ID3D11View *)v;
   return v;
}

ID3D11ShaderResourceView *d3d11_texture_srv(d3d11_device *d, d3d11_texture *t, uint32_t mip, uint32_t mips,
      uint32_t first, uint32_t count, bool stencil)
{
   const uint64_t key = view_key(2, mip, mips, first, count, stencil, DXGI_FORMAT_UNKNOWN);
   D3D11_SHADER_RESOURCE_VIEW_DESC desc;
   ID3D11ShaderResourceView *v;
   const UINT levels = mips ? mips : (UINT)-1;
   int place;
   v = (ID3D11ShaderResourceView *)view_find(t, key, &place);
   if (v || place < 0)
      return v;
   memset(&desc, 0, sizeof(desc));
   desc.Format = d3d11_format_shader_view(t->format, stencil);
   switch (t->dim)
   {
      case D3D11_DIM_1D:
         desc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE1DARRAY;
         desc.Texture1DArray.MostDetailedMip = mip;
         desc.Texture1DArray.MipLevels = levels;
         desc.Texture1DArray.FirstArraySlice = first;
         desc.Texture1DArray.ArraySize = count;
         break;
      case D3D11_DIM_3D:
         desc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE3D;
         desc.Texture3D.MostDetailedMip = mip;
         desc.Texture3D.MipLevels = levels;
         break;
      case D3D11_DIM_CUBE:
         desc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURECUBE;
         desc.TextureCube.MostDetailedMip = mip;
         desc.TextureCube.MipLevels = levels;
         break;
      case D3D11_DIM_CUBE_ARRAY:
         desc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURECUBEARRAY;
         desc.TextureCubeArray.MostDetailedMip = mip;
         desc.TextureCubeArray.MipLevels = levels;
         desc.TextureCubeArray.First2DArrayFace = first;
         desc.TextureCubeArray.NumCubes = count / 6;
         break;
      case D3D11_DIM_2D_MS:
         desc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2DMSARRAY;
         desc.Texture2DMSArray.FirstArraySlice = first;
         desc.Texture2DMSArray.ArraySize = count;
         break;
      default:
         if (is_array(t) || t->dim == D3D11_DIM_2D_ARRAY)
         {
            desc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2DARRAY;
            desc.Texture2DArray.MostDetailedMip = mip;
            desc.Texture2DArray.MipLevels = levels;
            desc.Texture2DArray.FirstArraySlice = first;
            desc.Texture2DArray.ArraySize = count;
         }
         else
         {
            desc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
            desc.Texture2D.MostDetailedMip = mip;
            desc.Texture2D.MipLevels = levels;
         }
         break;
   }
   if (FAILED(ID3D11Device_CreateShaderResourceView(d->device, t->resource, &desc, &v)))
      return NULL;
   t->views[place].key = key;
   t->views[place].view = (ID3D11View *)v;
   return v;
}

ID3D11ShaderResourceView *d3d11_texture_srv_as(d3d11_device *d, d3d11_texture *t, uint32_t mip, uint32_t first,
      uint32_t count, DXGI_FORMAT format)
{
   const uint64_t key = view_key(3, mip, 1, first, count, false, format);
   D3D11_SHADER_RESOURCE_VIEW_DESC desc;
   ID3D11ShaderResourceView *v;
   int place;
   v = (ID3D11ShaderResourceView *)view_find(t, key, &place);
   if (v || place < 0)
      return v;
   memset(&desc, 0, sizeof(desc));
   desc.Format = format != DXGI_FORMAT_UNKNOWN ? format : d3d11_format_shader_view(t->format, false);
   if (t->dim == D3D11_DIM_3D)
   {
      desc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE3D;
      desc.Texture3D.MostDetailedMip = mip;
      desc.Texture3D.MipLevels = 1;
   }
   else if (t->dim == D3D11_DIM_2D_MS)
   {
      desc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2DMSARRAY;
      desc.Texture2DMSArray.FirstArraySlice = first;
      desc.Texture2DMSArray.ArraySize = count;
   }
   else if (t->dim == D3D11_DIM_1D)
   {
      desc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE1DARRAY;
      desc.Texture1DArray.MostDetailedMip = mip;
      desc.Texture1DArray.MipLevels = 1;
      desc.Texture1DArray.FirstArraySlice = first;
      desc.Texture1DArray.ArraySize = count;
   }
   else
   {
      desc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2DARRAY;
      desc.Texture2DArray.MostDetailedMip = mip;
      desc.Texture2DArray.MipLevels = 1;
      desc.Texture2DArray.FirstArraySlice = first;
      desc.Texture2DArray.ArraySize = count;
   }
   if (FAILED(ID3D11Device_CreateShaderResourceView(d->device, t->resource, &desc, &v)))
      return NULL;
   t->views[place].key = key;
   t->views[place].view = (ID3D11View *)v;
   return v;
}

void d3d11_texture_upload(d3d11_device *d, d3d11_texture *t, uint32_t mip, uint32_t slice,
      const void *data, uint32_t row_pitch, uint32_t slice_pitch)
{
   if (t->dim == D3D11_DIM_3D)
   {
      /* one depth slice of the mip */
      D3D11_BOX box;
      uint32_t w = t->width >> mip, h = t->height >> mip;
      box.left = 0;
      box.top = 0;
      box.front = slice;
      box.right = w ? w : 1;
      box.bottom = h ? h : 1;
      box.back = slice + 1;
      ID3D11DeviceContext1_UpdateSubresource(d->context, t->resource, mip, &box, data, row_pitch, slice_pitch);
      return;
   }
   ID3D11DeviceContext1_UpdateSubresource(d->context, t->resource, D3D11_SUBRESOURCE(mip, slice, t->mips),
         NULL, data, row_pitch, slice_pitch);
}

void d3d11_texture_clear_color(d3d11_device *d, d3d11_texture *t, uint32_t mip, uint32_t slice, const float rgba[4])
{
   ID3D11RenderTargetView *v = d3d11_texture_rtv(d, t, mip, slice, 1);
   if (v)
      ID3D11DeviceContext1_ClearRenderTargetView(d->context, v, rgba);
}

void d3d11_texture_clear_depth(d3d11_device *d, d3d11_texture *t, uint32_t mip, uint32_t slice,
      bool depth, bool stencil, float depth_value, uint8_t stencil_value)
{
   ID3D11DepthStencilView *v = d3d11_texture_dsv(d, t, mip, slice, 1);
   UINT flags = (depth ? D3D11_CLEAR_DEPTH : 0) | (stencil ? D3D11_CLEAR_STENCIL : 0);
   if (v && flags)
      ID3D11DeviceContext1_ClearDepthStencilView(d->context, v, flags, depth_value, stencil_value);
}

void d3d11_texture_copy(d3d11_device *d, d3d11_texture *dst, uint32_t dst_mip, uint32_t dst_slice,
      uint32_t dst_x, uint32_t dst_y, d3d11_texture *src, uint32_t src_mip, uint32_t src_slice,
      uint32_t src_x, uint32_t src_y, uint32_t width, uint32_t height)
{
   D3D11_BOX box;
   const bool src3d = src->dim == D3D11_DIM_3D, dst3d = dst->dim == D3D11_DIM_3D;
   box.left = src_x;
   box.top = src_y;
   box.front = src3d ? src_slice : 0;
   box.right = src_x + width;
   box.bottom = src_y + height;
   box.back = box.front + 1;
   ID3D11DeviceContext1_CopySubresourceRegion(d->context,
         dst->resource, dst3d ? dst_mip : D3D11_SUBRESOURCE(dst_mip, dst_slice, dst->mips),
         dst_x, dst_y, dst3d ? dst_slice : 0,
         src->resource, src3d ? src_mip : D3D11_SUBRESOURCE(src_mip, src_slice, src->mips), &box);
}

/* ------------------------------------------------------------------ */
/* The upload rings                                                    */
/* ------------------------------------------------------------------ */

bool d3d11_ring_write(d3d11_device *d, enum d3d11_ring_kind kind, const void *data, uint32_t size,
      uint32_t align, ID3D11Buffer **buffer, uint32_t *offset)
{
   struct d3d11_ring *r = &d->rings[kind];
   D3D11_MAPPED_SUBRESOURCE mapped;
   D3D11_MAP mode = D3D11_MAP_WRITE_NO_OVERWRITE;
   uint32_t at;
   if (!align)
      align = 1;
   at = (r->head + align - 1) / align * align;
   if (size > r->size)
      return false;
   if (at + size > r->size || at < r->head)
   {
      /* full: from the front again, the driver renaming what is in flight */
      at = 0;
      mode = D3D11_MAP_WRITE_DISCARD;
   }
   if (FAILED(ID3D11DeviceContext1_Map(d->context, (ID3D11Resource *)r->buffer, 0, mode, 0, &mapped)))
      return false;
   memcpy((unsigned char *)mapped.pData + at, data, size);
   ID3D11DeviceContext1_Unmap(d->context, (ID3D11Resource *)r->buffer, 0);
   r->head = at + size;
   *buffer = r->buffer;
   *offset = at;
   return true;
}

/* ------------------------------------------------------------------ */
/* State objects                                                       */
/* ------------------------------------------------------------------ */

enum state_kind { STATE_BLEND, STATE_DEPTH, STATE_RASTER, STATE_SAMPLER };

static IUnknown *state_get(d3d11_device *d, struct d3d11_state_slot *table, enum state_kind kind,
      const void *desc, size_t size)
{
   const uint64_t h = hash_bytes(desc, size, 0xcbf29ce484222325ull);
   uint32_t i = (uint32_t)(h >> 23) & (D3D11_STATE_SLOTS - 1);
   unsigned probes;
   for (probes = 0; probes < D3D11_STATE_SLOTS; probes++, i = (i + 1) & (D3D11_STATE_SLOTS - 1))
   {
      struct d3d11_state_slot *s = &table[i];
      HRESULT hr = E_FAIL;
      if (s->object)
      {
         if (s->hash == h && !memcmp(s->desc, desc, size))
            return s->object;
         continue;
      }
      /* (made with the device: the copy of a description is the only memory) */
      s->desc = malloc(size);
      if (!s->desc)
         return NULL;
      memcpy(s->desc, desc, size);
      switch (kind)
      {
         case STATE_BLEND:
            hr = ID3D11Device_CreateBlendState(d->device, (const D3D11_BLEND_DESC *)desc, (ID3D11BlendState **)&s->object);
            break;
         case STATE_DEPTH:
            hr = ID3D11Device_CreateDepthStencilState(d->device, (const D3D11_DEPTH_STENCIL_DESC *)desc, (ID3D11DepthStencilState **)&s->object);
            break;
         case STATE_RASTER:
            hr = ID3D11Device_CreateRasterizerState(d->device, (const D3D11_RASTERIZER_DESC *)desc, (ID3D11RasterizerState **)&s->object);
            break;
         case STATE_SAMPLER:
            hr = ID3D11Device_CreateSamplerState(d->device, (const D3D11_SAMPLER_DESC *)desc, (ID3D11SamplerState **)&s->object);
            break;
      }
      if (FAILED(hr))
      {
         free(s->desc);
         s->desc = NULL;
         s->object = NULL;
         return NULL;
      }
      s->hash = h;
      return s->object;
   }
   return NULL; /* (every place taken) */
}

ID3D11BlendState *d3d11_blend(d3d11_device *d, const D3D11_BLEND_DESC *desc)
{
   return (ID3D11BlendState *)state_get(d, d->blend, STATE_BLEND, desc, sizeof(*desc));
}

ID3D11DepthStencilState *d3d11_depth(d3d11_device *d, const D3D11_DEPTH_STENCIL_DESC *desc)
{
   return (ID3D11DepthStencilState *)state_get(d, d->depth, STATE_DEPTH, desc, sizeof(*desc));
}

ID3D11RasterizerState *d3d11_raster(d3d11_device *d, const D3D11_RASTERIZER_DESC *desc)
{
   return (ID3D11RasterizerState *)state_get(d, d->raster, STATE_RASTER, desc, sizeof(*desc));
}

ID3D11SamplerState *d3d11_sampler(d3d11_device *d, const D3D11_SAMPLER_DESC *desc)
{
   return (ID3D11SamplerState *)state_get(d, d->sampler, STATE_SAMPLER, desc, sizeof(*desc));
}

/* ------------------------------------------------------------------ */
/* Shaders                                                             */
/* ------------------------------------------------------------------ */

/* @glsl with clip space's y turned as Direct3D has it: a vertex stage's
 * main wrapped in one that turns gl_Position, a geometry stage's vertices
 * turned as they are emitted. Into @out (room for @cap), its length. */
static size_t flip_y(enum d3d11_stage stage, const char *glsl, size_t len, char *out, size_t cap)
{
   static const char vs_head[] = "#define main cemu_d3d11_main\n";
   static const char vs_tail[] = "\n#undef main\nvoid main()\n{\n   cemu_d3d11_main();\n   gl_Position.y = -gl_Position.y;\n}\n";
   static const char gs_head[] = "#define EmitVertex() { gl_Position.y = -gl_Position.y; EmitVertex(); }\n";
   const char *head = stage == D3D11_STAGE_GEOMETRY ? gs_head : vs_head;
   const char *tail = stage == D3D11_STAGE_GEOMETRY ? "" : vs_tail;
   const size_t head_len = strlen(head), tail_len = strlen(tail);
   size_t version_end = 0, n;
   /* after the #version line, which must come first */
   if (len >= 8 && !memcmp(glsl, "#version", 8))
   {
      while (version_end < len && glsl[version_end] != '\n')
         version_end++;
      if (version_end < len)
         version_end++;
   }
   n = len + head_len + tail_len;
   if (n > cap)
      return 0;
   memcpy(out, glsl, version_end);
   memcpy(out + version_end, head, head_len);
   memcpy(out + version_end + head_len, glsl + version_end, len - version_end);
   memcpy(out + head_len + len, tail, tail_len);
   return n;
}

bool d3d11_shader_from_bytecode(d3d11_device *d, d3d11_shader *s, enum d3d11_stage stage,
      const void *bytecode, uint32_t len)
{
   HRESULT hr;
   memset(s, 0, sizeof(*s));
   s->stage = stage;
   switch (stage)
   {
      case D3D11_STAGE_VERTEX:
         hr = ID3D11Device_CreateVertexShader(d->device, bytecode, len, NULL, (ID3D11VertexShader **)&s->shader);
         break;
      case D3D11_STAGE_PIXEL:
         hr = ID3D11Device_CreatePixelShader(d->device, bytecode, len, NULL, (ID3D11PixelShader **)&s->shader);
         break;
      default:
         hr = ID3D11Device_CreateGeometryShader(d->device, bytecode, len, NULL, (ID3D11GeometryShader **)&s->shader);
         break;
   }
   if (FAILED(hr))
   {
      s->shader = NULL;
      return false;
   }
   if (stage == D3D11_STAGE_VERTEX)
   {
      /* kept: an input layout is made against it */
      s->bytecode = malloc(len);
      if (!s->bytecode)
      {
         d3d11_shader_free(s);
         return false;
      }
      memcpy(s->bytecode, bytecode, len);
      s->bytecode_len = len;
   }
   s->id = (uint32_t)retro_atomic_fetch_add_int(&d->next_shader_id, 1);
   return true;
}

/* rslc's allocator for a scratch: the bytecode into its room, which a
 * compile asks for once; from the heap should it ask again while lent */
static void *scratch_alloc(void *ud, size_t len)
{
   d3d11_shader_scratch *sc = (d3d11_shader_scratch *)ud;
   void *p;
   if (sc->blob_lent)
      return malloc(len);
   if (sc->blob_cap < len)
   {
      p = realloc(sc->blob, len);
      if (!p)
         return NULL;
      sc->blob = p;
      sc->blob_cap = len;
      sc->grown++;
   }
   sc->blob_lent = true;
   return sc->blob;
}

static void scratch_free(void *ud, void *p)
{
   d3d11_shader_scratch *sc = (d3d11_shader_scratch *)ud;
   if (sc->blob_lent && p == sc->blob)
      sc->blob_lent = false;
   else
      free(p);
}

/* @sc's room for @n bytes, @room one of its own */
static bool scratch_room(d3d11_shader_scratch *sc, void **room, size_t *cap, size_t n)
{
   void *p;
   if (*cap >= n)
      return true;
   p = realloc(*room, n);
   if (!p)
      return false;
   *room = p;
   *cap = n;
   sc->grown++;
   return true;
}

void d3d11_shader_scratch_free(d3d11_shader_scratch *sc)
{
   free(sc->src);
   free(sc->arena);
   free(sc->blob);
   memset(sc, 0, sizeof(*sc));
}

bool d3d11_shader_make_in(d3d11_device *d, d3d11_shader *s, enum d3d11_stage stage, bool flip,
      const char *glsl, size_t len, d3d11_shader_scratch *sc, char *err, size_t err_cap)
{
   struct rslc_opts opts;
   struct rslc_result res;
   const char *src = glsl;
   size_t src_len = len;
   bool ok;
   static const enum rslc_stage stages[3] = { RSLC_STAGE_VERTEX, RSLC_STAGE_FRAGMENT, RSLC_STAGE_GEOMETRY };
   memset(s, 0, sizeof(*s));
   if (flip && stage != D3D11_STAGE_PIXEL)
   {
      if (!scratch_room(sc, (void **)&sc->src, &sc->src_cap, len + 256))
         return false;
      src_len = flip_y(stage, glsl, len, sc->src, sc->src_cap);
      if (!src_len)
         return false;
      src = sc->src;
   }
   if (!sc->arena_len && !scratch_room(sc, &sc->arena, &sc->arena_len, D3D11_SHADER_ARENA))
      return false;
   for (;;)
   {
      memset(&opts, 0, sizeof(opts));
      memset(&res, 0, sizeof(res));
      opts.dst = RSLC_DST_DXBC;
      opts.version = 50;
      opts.dx_link_by_location = true;
      opts.err = err;
      opts.err_cap = err_cap;
      opts.arena = sc->arena;
      opts.arena_len = sc->arena_len;
      opts.alloc = scratch_alloc;
      opts.free_fn = scratch_free;
      opts.ud = sc;
      if (err && err_cap)
         err[0] = '\0';
      ok = rslc_compile(src, src_len, stages[stage], &opts, &res);
      if (ok)
         break;
      sc->blob_lent = false;
      /* out of the arena: twice the room, the compile made again */
      if (!err || !strstr(err, "caller arena") || sc->arena_len >= D3D11_SHADER_ARENA_MAX
            || !scratch_room(sc, &sc->arena, &sc->arena_len, sc->arena_len * 2))
         return false;
   }
   ok = d3d11_shader_from_bytecode(d, s, stage, res.spirv, (uint32_t)(res.spirv_len * 4));
   if (!ok && err && err_cap)
   {
      strncpy(err, "Direct3D 11 refused the bytecode rslc made", err_cap - 1);
      err[err_cap - 1] = '\0';
   }
   rslc_result_free(&res, &opts);
   sc->blob_lent = false;
   return ok;
}

bool d3d11_shader_make(d3d11_device *d, d3d11_shader *s, enum d3d11_stage stage, bool flip,
      const char *glsl, size_t len, char *err, size_t err_cap)
{
   d3d11_shader_scratch sc;
   bool ok;
   memset(&sc, 0, sizeof(sc));
   ok = d3d11_shader_make_in(d, s, stage, flip, glsl, len, &sc, err, err_cap);
   d3d11_shader_scratch_free(&sc);
   return ok;
}

void d3d11_shader_free(d3d11_shader *s)
{
   if (s->shader)
      ID3D11DeviceChild_Release(s->shader);
   free(s->bytecode);
   memset(s, 0, sizeof(*s));
}

ID3D11InputLayout *d3d11_input_layout(d3d11_device *d, const d3d11_shader *vs,
      const D3D11_INPUT_ELEMENT_DESC *elements, uint32_t count)
{
   uint64_t h = 0xcbf29ce484222325ull ^ vs->id;
   uint32_t i, k, probes;
   if (count > 32)
      return NULL;
   for (k = 0; k < count; k++)
   {
      h = hash_bytes(elements[k].SemanticName, strlen(elements[k].SemanticName), h);
      h = hash_bytes(&elements[k].SemanticIndex, sizeof(*elements) - sizeof(elements[k].SemanticName), h);
   }
   i = (uint32_t)(h >> 22) & (D3D11_LAYOUT_SLOTS - 1);
   for (probes = 0; probes < D3D11_LAYOUT_SLOTS; probes++, i = (i + 1) & (D3D11_LAYOUT_SLOTS - 1))
   {
      struct d3d11_layout_slot *s = &d->layouts[i];
      if (s->layout)
      {
         if (s->hash == h && s->vs == vs->id && s->count == count)
            return s->layout;
         continue;
      }
      /* (the names copied: the caller's may not outlive the call) */
      for (k = 0; k < count; k++)
      {
         s->elements[k] = elements[k];
         strncpy(s->names[k], elements[k].SemanticName, sizeof(s->names[k]) - 1);
         s->names[k][sizeof(s->names[k]) - 1] = '\0';
         s->elements[k].SemanticName = s->names[k];
      }
      if (FAILED(ID3D11Device_CreateInputLayout(d->device, s->elements, count, vs->bytecode, vs->bytecode_len, &s->layout)))
      {
         s->layout = NULL;
         return NULL;
      }
      s->hash = h;
      s->vs = vs->id;
      s->count = count;
      return s->layout;
   }
   return NULL;
}
