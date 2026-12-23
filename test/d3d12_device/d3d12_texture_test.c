/* The Direct3D 12 renderer's textures (d3d12_texture.c), read back from the
 * GPU through the readback pool:
 *  - every format the renderer maps: each mip of a texture uploaded with
 *    random texels comes back as it went in (a compressed mip smaller than
 *    a block too), and the device takes what d3d12_format_caps says;
 *  - an upload much larger than the upload ring, in pieces; rows further
 *    apart than they are long; a 3D texture's slices each its own;
 *  - every dimension made, its views made once and kept, a full set of
 *    views refusing the next, a 3D texture's depth slice and an array's
 *    layer uploaded and read alone;
 *  - subresource states: one mip of one layer moved alone, the rest left,
 *    a barrier only for what is not there already, all of it from one
 *    state with one; a clear of one mip while another is
 *    sampled leaves the other as it was;
 *  - clears of colour and depth read back; depth uploaded into every depth
 *    format's mips and layers whole, read back, the rows not given zeroed;
 *    copies of a region bit for bit,
 *    within a family and between a compressed format and the integer one
 *    of its block's size;
 *  - the readback pool: a buffer reused for the next read, none made past
 *    its slots.
 * C89. */

#define COBJMACROS
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <d3d12.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "Cafe/HW/Latte/Renderer/D3D12/d3d12_texture.h"
#include "Cafe/HW/Latte/Renderer/latte_format.h"

static int s_fails;
#define TCHECK(x) do { if (!(x)) { printf("%s:%d: CHECK(%s)\n", __FILE__, __LINE__, #x); s_fails++; } } while (0)

static d3d12_device *s_d;
static d3d12_readback_pool s_pool;

static uint32_t s_seed = 777;
static unsigned rnd(unsigned n)
{
   s_seed = s_seed * 1664525u + 1013904223u;
   return (s_seed >> 8) % n;
}

static void fill(unsigned char *p, size_t n)
{
   size_t i;
   for (i = 0; i < n; i++)
      p[i] = (unsigned char)rnd(256);
}

static uint32_t mip_size(uint32_t v, uint32_t mip)
{
   v >>= mip;
   return v ? v : 1;
}

/* @rows rows of @row_bytes of @t's @mip and @slice into @out: false where
 * the read could not be made */
static bool read_rows(d3d12_texture *t, uint32_t mip, uint32_t slice, unsigned char *out, uint32_t row_bytes, uint32_t rows)
{
   d3d12_readback r;
   const unsigned char *m;
   uint32_t pitch = 0, y;
   if (!d3d12_readback_start(s_d, &s_pool, &r, t, mip, slice))
      return false;
   /* not there before the GPU is */
   TCHECK(!d3d12_readback_ready(s_d, &r));
   m = (const unsigned char *)d3d12_readback_data(s_d, &s_pool, &r, &pitch, true);
   if (!m)
   {
      d3d12_readback_release(&s_pool, &r);
      return false;
   }
   for (y = 0; y < rows; y++)
      memcpy(out + (size_t)y * row_bytes, m + (size_t)y * pitch, row_bytes);
   d3d12_readback_release(&s_pool, &r);
   return true;
}

/* A mip's rows of blocks and their length in octets */
static void mip_rows(const d3d12_texture *t, uint32_t mip, uint32_t *row_bytes, uint32_t *rows)
{
   const unsigned side = dxgi_format_block_side(t->format);
   *row_bytes = (mip_size(t->width, mip) + side - 1) / side * dxgi_format_block_bytes(t->format);
   *rows = (mip_size(t->height, mip) + side - 1) / side;
}

/* Every mip of @t's @slice uploaded at random and read back */
static int round_trip(d3d12_texture *t, uint32_t slice)
{
   static unsigned char in[512 * 512 * 16], out[512 * 512 * 16];
   uint32_t mip, row_bytes, rows;
   int bad = 0;
   for (mip = 0; mip < t->mips; mip++)
   {
      mip_rows(t, mip, &row_bytes, &rows);
      fill(in, (size_t)row_bytes * rows);
      /* (16-bit floats and 11/10-bit floats: no NaN patterns, which a copy
       * may keep as any NaN) */
      if (t->format == DXGI_FORMAT_R16_FLOAT || t->format == DXGI_FORMAT_R16G16_FLOAT
            || t->format == DXGI_FORMAT_R16G16B16A16_FLOAT || t->format == DXGI_FORMAT_R11G11B10_FLOAT
            || t->format == DXGI_FORMAT_R32_FLOAT || t->format == DXGI_FORMAT_R32G32_FLOAT
            || t->format == DXGI_FORMAT_R32G32B32A32_FLOAT || t->format == DXGI_FORMAT_R32_TYPELESS)
      {
         size_t i;
         for (i = 0; i < (size_t)row_bytes * rows; i++)
            in[i] &= 0x3F;
      }
      if (!d3d12_texture_upload(s_d, t, mip, slice, in, row_bytes, row_bytes * rows))
      {
         bad++;
         continue;
      }
      memset(out, 0xCD, (size_t)row_bytes * rows);
      if (!read_rows(t, mip, slice, out, row_bytes, rows) || memcmp(in, out, (size_t)row_bytes * rows))
         bad++;
   }
   return bad;
}

static void test_formats(void)
{
   unsigned vk, made = 0, bad = 0;
   const uint32_t caps = d3d12_format_caps(s_d);
   for (vk = 0; vk < 200; vk++)
   {
      const DXGI_FORMAT f = dxgi_format_from_vk(vk);
      const bool depth = dxgi_format_is_depth(f);
      d3d12_texture t;
      if (f == DXGI_FORMAT_UNKNOWN)
         continue;
      /* (a depth-stencil format's two planes are not uploaded as one) */
      if (f == DXGI_FORMAT_R24G8_TYPELESS || f == DXGI_FORMAT_R32G8X24_TYPELESS)
      {
         TCHECK(d3d12_texture_make(s_d, &t, D3D12_DIM_2D, f, 8, 8, 1, 3, D3D12_TEXTURE_TARGET));
         TCHECK(d3d12_texture_dsv(s_d, &t, 0, 0, 1).ptr != 0 && d3d12_texture_srv(s_d, &t, 0, 0, 0, 1, true).ptr != 0);
         d3d12_texture_free(s_d, &t);
         made++;
         continue;
      }
      if (!d3d12_texture_make(s_d, &t, D3D12_DIM_2D, f, 8, 8, 1, 3, D3D12_TEXTURE_TARGET))
      {
         printf("FAIL: format %d (vk %u) not made\n", (int)f, vk);
         bad++;
         continue;
      }
      made++;
      if (round_trip(&t, 0))
      {
         printf("FAIL: format %d (vk %u): texels came back otherwise\n", (int)f, vk);
         bad++;
      }
      TCHECK(depth ? d3d12_texture_dsv(s_d, &t, 0, 0, 1).ptr != 0
            : dxgi_format_block_side(f) > 1 || d3d12_texture_rtv(s_d, &t, 0, 0, 1).ptr != 0);
      TCHECK(d3d12_texture_srv(s_d, &t, 0, 0, 0, 1, false).ptr != 0);
      d3d12_texture_free(s_d, &t);
   }
   printf("d3d12: %u formats made and uploaded through every mip, %u wrong; caps %08x\n", made, bad, (unsigned)caps);
   TCHECK(bad == 0 && made > 40);
   /* what Direct3D 12 has to have (feature level 11) */
   TCHECK((caps & (LATTE_CAP_D24_UNORM_S8_UINT | LATTE_CAP_BC1 | LATTE_CAP_BC2 | LATTE_CAP_BC3 | LATTE_CAP_BC4
         | LATTE_CAP_BC5)) == (LATTE_CAP_D24_UNORM_S8_UINT | LATTE_CAP_BC1 | LATTE_CAP_BC2 | LATTE_CAP_BC3
         | LATTE_CAP_BC4 | LATTE_CAP_BC5));
}

/* Rows given further apart than they are long; a 3D texture's slices each
 * their own */
static void test_pitch_and_slices(void)
{
   static unsigned char in[16 * 40], want[16 * 32], got[16 * 32];
   d3d12_texture t;
   uint32_t y, z;
   TCHECK(d3d12_texture_make(s_d, &t, D3D12_DIM_2D, DXGI_FORMAT_R8G8B8A8_UNORM, 8, 16, 1, 1, 0));
   fill(in, sizeof(in));
   TCHECK(d3d12_texture_upload(s_d, &t, 0, 0, in, 40, 40 * 16));
   for (y = 0; y < 16; y++)
      memcpy(want + y * 32, in + y * 40, 32);
   TCHECK(read_rows(&t, 0, 0, got, 32, 16) && !memcmp(got, want, sizeof(want)));
   d3d12_texture_free(s_d, &t);
   TCHECK(d3d12_texture_make(s_d, &t, D3D12_DIM_3D, DXGI_FORMAT_R8G8B8A8_UNORM, 8, 4, 4, 2, 0));
   for (z = 0; z < 4; z++)
   {
      memset(in, (int)(z * 40 + 1), 32 * 4);
      TCHECK(d3d12_texture_upload(s_d, &t, 0, z, in, 32, 32 * 4));
   }
   memset(in, 0xEE, 16 * 2);
   TCHECK(d3d12_texture_upload(s_d, &t, 1, 1, in, 16, 16 * 2));
   for (z = 0; z < 4; z++)
      TCHECK(read_rows(&t, 0, z, got, 32, 4) && got[0] == (unsigned char)(z * 40 + 1) && got[127] == got[0]);
   TCHECK(read_rows(&t, 1, 1, got, 16, 2) && got[0] == 0xEE && got[31] == 0xEE);
   d3d12_texture_free(s_d, &t);
}

static void test_large_upload(void)
{
   const uint32_t side = 512;
   d3d12_texture t;
   const uint64_t before = d3d12_device_submit(s_d);
   TCHECK(d3d12_texture_make(s_d, &t, D3D12_DIM_2D, DXGI_FORMAT_R32G32B32A32_UINT, side, side, 1, 1, 0));
   /* 4 MiB through a ring of 64 KiB: submitted as it fills */
   TCHECK(round_trip(&t, 0) == 0);
   TCHECK(d3d12_device_pending(s_d) > before + 16);
   d3d12_texture_free(s_d, &t);
}

static void test_dims(void)
{
   static const struct { enum d3d12_dim dim; uint32_t w, h, depth; } dims[] = {
      { D3D12_DIM_1D, 64, 1, 3 }, { D3D12_DIM_2D, 32, 16, 1 }, { D3D12_DIM_2D_ARRAY, 16, 16, 4 },
      { D3D12_DIM_3D, 16, 16, 8 }, { D3D12_DIM_CUBE, 16, 16, 6 }, { D3D12_DIM_CUBE_ARRAY, 8, 8, 12 } };
   unsigned i;
   for (i = 0; i < sizeof(dims) / sizeof(dims[0]); i++)
   {
      d3d12_texture t;
      D3D12_CPU_DESCRIPTOR_HANDLE a, b;
      const uint32_t last = dims[i].dim == D3D12_DIM_3D ? 3 : dims[i].depth - 1;
      if (!d3d12_texture_make(s_d, &t, dims[i].dim, DXGI_FORMAT_R8G8B8A8_UNORM, dims[i].w, dims[i].h, dims[i].depth, 2,
            D3D12_TEXTURE_TARGET))
      {
         printf("FAIL: dimension %u not made\n", i);
         s_fails++;
         continue;
      }
      TCHECK(t.made == DXGI_FORMAT_R8G8B8A8_TYPELESS);
      a = d3d12_texture_srv(s_d, &t, 0, 0, 0, dims[i].dim == D3D12_DIM_3D ? 1 : dims[i].depth, false);
      b = d3d12_texture_srv(s_d, &t, 0, 0, 0, dims[i].dim == D3D12_DIM_3D ? 1 : dims[i].depth, false);
      TCHECK(a.ptr != 0 && a.ptr == b.ptr);
      b = d3d12_texture_srv(s_d, &t, 1, 1, 0, dims[i].dim == D3D12_DIM_3D ? 1 : dims[i].depth, false);
      TCHECK(b.ptr != 0 && b.ptr != a.ptr);
      TCHECK(d3d12_texture_rtv(s_d, &t, 1, last, 1).ptr != 0);
      TCHECK(d3d12_texture_srv_as(s_d, &t, 0, 0, 1, DXGI_FORMAT_R8G8B8A8_UINT).ptr != 0);
      TCHECK(d3d12_texture_rtv_as(s_d, &t, 0, 0, 1, DXGI_FORMAT_R8G8B8A8_UINT).ptr != 0);
      /* the last slice or layer of mip 1 alone */
      TCHECK(round_trip(&t, last) == 0);
      d3d12_texture_free(s_d, &t);
   }
   {
      /* a full set of views: the next refused, none taken from the heap */
      d3d12_texture t;
      uint32_t k;
      TCHECK(d3d12_texture_make(s_d, &t, D3D12_DIM_2D_ARRAY, DXGI_FORMAT_R8G8B8A8_UNORM, 8, 8, 20, 1, D3D12_TEXTURE_TARGET));
      for (k = 0; k < D3D12_TEXTURE_VIEWS; k++)
         TCHECK(d3d12_texture_rtv(s_d, &t, 0, k, 1).ptr != 0);
      TCHECK(d3d12_texture_rtv(s_d, &t, 0, D3D12_TEXTURE_VIEWS, 1).ptr == 0);
      /* a depth view of a colour texture, a target's of one made without */
      TCHECK(d3d12_texture_dsv(s_d, &t, 0, 0, 1).ptr == 0);
      d3d12_texture_free(s_d, &t);
      TCHECK(d3d12_texture_make(s_d, &t, D3D12_DIM_2D, DXGI_FORMAT_R8G8B8A8_UNORM, 8, 8, 1, 1, 0));
      TCHECK(d3d12_texture_rtv(s_d, &t, 0, 0, 1).ptr == 0);
      d3d12_texture_free(s_d, &t);
   }
}

static void test_states(void)
{
   static const float red[4] = { 1.f, 0.f, 0.f, 1.f };
   unsigned char want[8 * 8 * 4], got[8 * 8 * 4];
   d3d12_texture t;
   uint32_t m, l, others = 0;
   TCHECK(d3d12_texture_make(s_d, &t, D3D12_DIM_2D_ARRAY, DXGI_FORMAT_R8G8B8A8_UNORM, 8, 8, 3, 4, D3D12_TEXTURE_TARGET));
   if (!t.resource)
      return;
   TCHECK(t.uniform && d3d12_texture_state(&t, 0, 0) == D3D12_RESOURCE_STATE_COMMON);
   /* everything sampled, then mip 1 of layer 2 a target alone */
   d3d12_texture_transition(s_d, &t, 0, 0, 0, 0, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
   TCHECK(t.uniform && d3d12_texture_state(&t, 3, 2) == D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
   TCHECK(t.barriers == 1);
   d3d12_texture_transition(s_d, &t, 1, 1, 2, 1, D3D12_RESOURCE_STATE_RENDER_TARGET);
   TCHECK(!t.uniform && d3d12_texture_state(&t, 1, 2) == D3D12_RESOURCE_STATE_RENDER_TARGET && t.barriers == 2);
   /* a range partly there already: barriers only for what is not */
   d3d12_texture_transition(s_d, &t, 0, 2, 2, 1, D3D12_RESOURCE_STATE_RENDER_TARGET);
   TCHECK(t.barriers == 3);
   d3d12_texture_transition(s_d, &t, 0, 2, 2, 1, D3D12_RESOURCE_STATE_RENDER_TARGET);
   TCHECK(t.barriers == 3);
   d3d12_texture_transition(s_d, &t, 0, 1, 2, 1, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
   for (l = 0; l < 3; l++)
      for (m = 0; m < 4; m++)
         if (!(m == 1 && l == 2))
            others += d3d12_texture_state(&t, m, l) != D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
   TCHECK(others == 0);
   /* mip 0 of layer 1 known, mip 1 of it cleared: mip 0 as it was */
   fill(want, sizeof(want));
   TCHECK(d3d12_texture_upload(s_d, &t, 0, 1, want, 32, sizeof(want)));
   d3d12_texture_transition(s_d, &t, 0, 1, 1, 1, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
   d3d12_texture_clear_color(s_d, &t, 1, 1, red);
   TCHECK(d3d12_texture_state(&t, 1, 1) == D3D12_RESOURCE_STATE_RENDER_TARGET
         && d3d12_texture_state(&t, 0, 1) == D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
   TCHECK(read_rows(&t, 0, 1, got, 32, 8) && !memcmp(got, want, sizeof(want)));
   TCHECK(read_rows(&t, 1, 1, got, 16, 4) && got[0] == 255 && got[1] == 0 && got[3] == 255 && got[15 * 4 - 4] == 255);
   /* all of it back to one state: a barrier for each subresource not there
    * (all but the two just read) */
   others = t.barriers;
   d3d12_texture_transition(s_d, &t, 0, 0, 0, 0, D3D12_RESOURCE_STATE_COPY_SOURCE);
   TCHECK(t.uniform && d3d12_texture_state(&t, 2, 1) == D3D12_RESOURCE_STATE_COPY_SOURCE && t.barriers == others + 10);
   /* and from one state, one barrier */
   d3d12_texture_transition(s_d, &t, 0, 0, 0, 0, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
   TCHECK(t.barriers == others + 11);
   d3d12_texture_free(s_d, &t);
}

static void test_clears(void)
{
   static const float c[4] = { 0.f, 0.5f, 1.f, 0.25f };
   static const DXGI_FORMAT depths[] = { DXGI_FORMAT_R16_TYPELESS, DXGI_FORMAT_R32_TYPELESS, DXGI_FORMAT_R24G8_TYPELESS };
   unsigned char px[8 * 8 * 4];
   d3d12_texture t;
   unsigned i;
   TCHECK(d3d12_texture_make(s_d, &t, D3D12_DIM_2D, DXGI_FORMAT_R8G8B8A8_UNORM, 8, 8, 1, 1, D3D12_TEXTURE_TARGET));
   d3d12_texture_clear_color(s_d, &t, 0, 0, c);
   TCHECK(read_rows(&t, 0, 0, px, 32, 8));
   TCHECK(px[0] == 0 && (px[1] == 127 || px[1] == 128) && px[2] == 255 && (px[3] == 63 || px[3] == 64)
         && !memcmp(px, px + 31 * 4, 4) && !memcmp(px, px + 63 * 4, 4));
   d3d12_texture_free(s_d, &t);
   for (i = 0; i < 3; i++)
   {
      TCHECK(d3d12_texture_make(s_d, &t, D3D12_DIM_2D, depths[i], 8, 8, 1, 1, D3D12_TEXTURE_TARGET));
      d3d12_texture_clear_depth(s_d, &t, 0, 0, true, true, 0.25f, 0x5A);
      TCHECK(d3d12_texture_state(&t, 0, 0) == D3D12_RESOURCE_STATE_DEPTH_WRITE);
      if (depths[i] == DXGI_FORMAT_R32_TYPELESS)
      {
         float v = 0.f;
         TCHECK(read_rows(&t, 0, 0, px, 32, 8));
         memcpy(&v, px + 36, 4);
         TCHECK(v == 0.25f);
      }
      else if (depths[i] == DXGI_FORMAT_R16_TYPELESS)
      {
         uint16_t v = 0;
         TCHECK(read_rows(&t, 0, 0, px, 16, 8));
         memcpy(&v, px + 18, 2);
         TCHECK(v == 16384 || v == 16383);
      }
      d3d12_texture_free(s_d, &t);
   }
}

/* @t's stencil plane of @mip and @layer, @w x @h octets, into @out */
static bool read_stencil(d3d12_texture *t, uint32_t mip, uint32_t layer, unsigned char *out, uint32_t w, uint32_t h)
{
   const UINT sub = mip + layer * t->mips + t->mips * t->layers;
   D3D12_RESOURCE_DESC desc;
   D3D12_PLACED_SUBRESOURCE_FOOTPRINT fp;
   D3D12_TEXTURE_COPY_LOCATION to, from;
   D3D12_HEAP_PROPERTIES hp;
   D3D12_RESOURCE_DESC rd;
   ID3D12Resource *rb = NULL;
   unsigned char *m = NULL;
   UINT rows = 0;
   UINT64 row_size = 0, total = 0;
   uint32_t y;
   ((void (STDMETHODCALLTYPE *)(ID3D12Resource *, D3D12_RESOURCE_DESC *))(void (*)(void))t->resource->lpVtbl->GetDesc)(
         t->resource, &desc);
   ID3D12Device_GetCopyableFootprints(d3d12_device_get(s_d), &desc, sub, 1, 0, &fp, &rows, &row_size, &total);
   fp.Offset = 0;
   memset(&hp, 0, sizeof(hp));
   hp.Type = D3D12_HEAP_TYPE_READBACK;
   memset(&rd, 0, sizeof(rd));
   rd.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
   rd.Width = total;
   rd.Height = 1;
   rd.DepthOrArraySize = 1;
   rd.MipLevels = 1;
   rd.SampleDesc.Count = 1;
   rd.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
   if (FAILED(ID3D12Device_CreateCommittedResource(d3d12_device_get(s_d), &hp, D3D12_HEAP_FLAG_NONE, &rd,
         D3D12_RESOURCE_STATE_COPY_DEST, NULL, &IID_ID3D12Resource, (void **)&rb)))
      return false;
   d3d12_texture_transition(s_d, t, mip, 1, layer, 1, D3D12_RESOURCE_STATE_COPY_SOURCE);
   memset(&to, 0, sizeof(to));
   to.pResource = rb;
   to.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
   to.PlacedFootprint = fp;
   memset(&from, 0, sizeof(from));
   from.pResource = t->resource;
   from.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
   from.SubresourceIndex = sub;
   ID3D12GraphicsCommandList_CopyTextureRegion(d3d12_device_list(s_d), &to, 0, 0, 0, &from, NULL);
   d3d12_device_wait(s_d, d3d12_device_submit(s_d));
   if (FAILED(ID3D12Resource_Map(rb, 0, NULL, (void **)&m)))
   {
      ID3D12Resource_Release(rb);
      return false;
   }
   for (y = 0; y < h; y++)
      memcpy(out + y * w, m + (size_t)y * fp.Footprint.RowPitch, w);
   ID3D12Resource_Unmap(rb, 0, NULL);
   ID3D12Resource_Release(rb);
   return true;
}

/* Depth uploaded into every depth format from the texels the core decodes
 * (D32S8 both as depth and stencil and as depth alone), each mip and layer
 * of an array whole: the depth read back as it went in (the bits a format
 * keeps), the stencil too where it is given and as it was where it is not,
 * the rows not given zeroed */
static void test_depth_uploads(void)
{
   static const struct { DXGI_FORMAT f; uint32_t texel, keep, stencil_at; } kinds[] = {
      { DXGI_FORMAT_R16_TYPELESS, 2, 0xFFFFu, 0 },
      { DXGI_FORMAT_R32_TYPELESS, 4, 0xFFFFFFFFu, 0 },
      { DXGI_FORMAT_R24G8_TYPELESS, 4, 0xFFFFFFu, 3 },
      { DXGI_FORMAT_R32G8X24_TYPELESS, 8, 0xFFFFFFFFu, 4 },
      { DXGI_FORMAT_R32G8X24_TYPELESS, 4, 0xFFFFFFFFu, 0 } };
   static unsigned char in[32 * 16 * 8], got[32 * 16 * 4], st[32 * 16];
   unsigned i, bad = 0, checked = 0, stencils = 0;
   for (i = 0; i < sizeof(kinds) / sizeof(kinds[0]); i++)
   {
      const uint32_t texel = kinds[i].texel, keep = kinds[i].keep;
      const uint32_t bytes = kinds[i].f == DXGI_FORMAT_R16_TYPELESS ? 2 : 4;
      const bool two_planes = kinds[i].f == DXGI_FORMAT_R24G8_TYPELESS || kinds[i].f == DXGI_FORMAT_R32G8X24_TYPELESS;
      const bool float_depth = kinds[i].f == DXGI_FORMAT_R32_TYPELESS || kinds[i].f == DXGI_FORMAT_R32G8X24_TYPELESS;
      d3d12_texture t;
      uint32_t mip, layer, x;
      TCHECK(d3d12_texture_make(s_d, &t, D3D12_DIM_2D_ARRAY, kinds[i].f, 32, 16, 2, 3, D3D12_TEXTURE_TARGET));
      /* the stencil set first: what an upload without one leaves */
      for (layer = 0; layer < 2; layer++)
         for (mip = 0; mip < 3; mip++)
            d3d12_texture_clear_depth(s_d, &t, mip, layer, true, two_planes, 1.0f, 0x5A);
      for (layer = 0; layer < 2; layer++)
         for (mip = 0; mip < 3; mip++)
         {
            const uint32_t w = mip_size(32, mip), h = mip_size(16, mip);
            /* the last rows given only for the first mip of the second layer */
            const uint32_t given = layer && !mip ? h - 3 : h;
            fill(in, sizeof(in));
            /* (floats in [0, 1]: no NaN patterns or negatives) */
            if (float_depth)
               for (x = 0; x < w * h; x++)
               {
                  const float f = (float)rnd(1u << 20) / (float)(1u << 20);
                  memcpy(in + x * texel, &f, 4);
               }
            if (!d3d12_texture_upload(s_d, &t, mip, layer, in, w * texel, w * texel * given))
            {
               printf("FAIL: depth format %d (%u octets) mip %u layer %u not uploaded\n", (int)kinds[i].f, texel, mip, layer);
               bad++;
               continue;
            }
            memset(got, 0xCD, sizeof(got));
            if (!read_rows(&t, mip, layer, got, w * bytes, h))
            {
               bad++;
               continue;
            }
            for (x = 0; x < w * h; x++)
            {
               uint32_t a = 0, b = 0;
               memcpy(&a, in + x * texel, bytes);
               memcpy(&b, got + x * bytes, bytes);
               if (x >= w * given)
                  a = 0;
               if ((a & keep) != (b & keep))
               {
                  if (bad < 4)
                     printf("FAIL: depth format %d mip %u layer %u texel %u: %08x, read %08x\n", (int)kinds[i].f, mip, layer, x,
                           (unsigned)a, (unsigned)b);
                  bad++;
                  break;
               }
            }
            if (two_planes)
            {
               memset(st, 0xCD, sizeof(st));
               if (!read_stencil(&t, mip, layer, st, w, h))
                  bad++;
               else
                  for (x = 0; x < w * h; x++)
                  {
                     const unsigned char want = !kinds[i].stencil_at ? 0x5A
                        : x >= w * given ? 0 : in[x * texel + kinds[i].stencil_at];
                     if (st[x] != want)
                     {
                        if (bad < 4)
                           printf("FAIL: depth format %d (%u octets) mip %u layer %u stencil %u: %02x, want %02x\n",
                                 (int)kinds[i].f, texel, mip, layer, x, st[x], want);
                        bad++;
                        break;
                     }
                  }
               stencils++;
            }
            checked++;
         }
      d3d12_texture_free(s_d, &t);
   }
   printf("d3d12: %u depth uploads read back (%u with their stencil), %u wrong\n", checked, stencils, bad);
   TCHECK(bad == 0 && checked == 30 && stencils == 18);
}

static void test_copies(void)
{
   static unsigned char a[32 * 32 * 4], b[32 * 32 * 4], got[32 * 32 * 4];
   d3d12_texture s, t;
   uint32_t x, y, bad = 0;
   TCHECK(d3d12_texture_make(s_d, &s, D3D12_DIM_2D, DXGI_FORMAT_R8G8B8A8_UNORM, 32, 32, 1, 1, 0));
   TCHECK(d3d12_texture_make(s_d, &t, D3D12_DIM_2D, DXGI_FORMAT_R8G8B8A8_UINT, 32, 32, 2, 1, 0));
   fill(a, sizeof(a));
   fill(b, sizeof(b));
   TCHECK(d3d12_texture_upload(s_d, &s, 0, 0, a, 128, sizeof(a)));
   TCHECK(d3d12_texture_upload(s_d, &t, 0, 1, b, 128, sizeof(b)));
   /* 10 x 7 from (3, 5) to (20, 9) of layer 1 */
   d3d12_texture_copy(s_d, &t, 0, 1, 20, 9, &s, 0, 0, 3, 5, 10, 7);
   TCHECK(read_rows(&t, 0, 1, got, 128, 32));
   for (y = 0; y < 32; y++)
      for (x = 0; x < 32; x++)
      {
         const bool inside = x >= 20 && x < 30 && y >= 9 && y < 16;
         const unsigned char *w = inside ? a + ((y - 9 + 5) * 32 + (x - 20 + 3)) * 4 : b + (y * 32 + x) * 4;
         bad += memcmp(got + (y * 32 + x) * 4, w, 4) != 0;
      }
   TCHECK(bad == 0);
   d3d12_texture_free(s_d, &s);
   d3d12_texture_free(s_d, &t);
   /* BC1's 8-octet blocks to R32G32_UINT texels and back */
   TCHECK(d3d12_texture_make(s_d, &s, D3D12_DIM_2D, DXGI_FORMAT_BC1_UNORM, 32, 32, 1, 1, 0));
   TCHECK(d3d12_texture_make(s_d, &t, D3D12_DIM_2D, DXGI_FORMAT_R32G32_UINT, 8, 8, 1, 1, 0));
   fill(a, 8 * 8 * 8);
   TCHECK(d3d12_texture_upload(s_d, &s, 0, 0, a, 64, 8 * 64));
   d3d12_texture_copy(s_d, &t, 0, 0, 0, 0, &s, 0, 0, 0, 0, 32, 32);
   TCHECK(read_rows(&t, 0, 0, got, 64, 8) && !memcmp(got, a, 8 * 64));
   d3d12_texture_free(s_d, &s);
   d3d12_texture_free(s_d, &t);
}

static void test_pool(void)
{
   d3d12_readback r[D3D12_READBACKS + 1];
   d3d12_texture t;
   uint32_t made, i, pitch;
   unsigned char px[64];
   TCHECK(d3d12_texture_make(s_d, &t, D3D12_DIM_2D, DXGI_FORMAT_R8G8B8A8_UNORM, 4, 4, 1, 1, 0));
   /* one read, then another of the same size: the same buffer */
   TCHECK(read_rows(&t, 0, 0, px, 16, 4));
   made = s_pool.made;
   TCHECK(read_rows(&t, 0, 0, px, 16, 4));
   TCHECK(s_pool.made == made);
   /* every slot taken: the next refused */
   for (i = 0; i < D3D12_READBACKS; i++)
      TCHECK(d3d12_readback_start(s_d, &s_pool, &r[i], &t, 0, 0));
   TCHECK(!d3d12_readback_start(s_d, &s_pool, &r[D3D12_READBACKS], &t, 0, 0));
   /* not ready unasked: nothing submitted, nothing waited for */
   TCHECK(d3d12_readback_data(s_d, &s_pool, &r[0], &pitch, false) == NULL);
   for (i = 0; i < D3D12_READBACKS; i++)
      d3d12_readback_release(&s_pool, &r[i]);
   d3d12_device_wait(s_d, d3d12_device_submit(s_d));
   d3d12_texture_free(s_d, &t);
}

int d3d12_texture_tests(d3d12_device *d)
{
   s_d = d;
   d3d12_readback_pool_init(&s_pool);
   test_formats();
   test_pitch_and_slices();
   test_large_upload();
   test_dims();
   test_states();
   test_clears();
   test_depth_uploads();
   test_copies();
   test_pool();
   d3d12_readback_pool_free(s_d, &s_pool);
   d3d12_device_wait(s_d, d3d12_device_submit(s_d));
   return s_fails;
}
