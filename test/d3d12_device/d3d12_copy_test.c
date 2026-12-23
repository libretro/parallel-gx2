/* The Direct3D 12 renderer's copies by a draw (d3d12_copy.c), read back
 * through the readback pool, as test/d3d11_device checks Direct3D 11's:
 *  - a region's texels between every two of Cemu's formats of one size,
 *    each way, every bit inside and outside it;
 *  - a 3D texture's depth slice as a target and as a source;
 *  - compressed blocks to the integer format of their size and back;
 *  - the surface copy through each depth format, depth to colour and back,
 *    and from a 3D texture's depth slice;
 *  - the blit, point and linear (scaled, between two texels);
 *  - a draw's source left as a shader reads it, its target written;
 *  - every pipeline made with the module.
 * C89. */

#define COBJMACROS
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <d3d12.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

#include "Cafe/HW/Latte/Renderer/D3D12/d3d12_copy.h"
#include "Cafe/HW/Latte/Renderer/dxgi_copy.h"

static d3d12_copy *s_copy;
static d3d12_device *s_d;
static d3d12_readback_pool s_pool;
static int s_failures;
#define CHECK(x) do { if (!(x)) { printf("%s:%d: CHECK(%s)\n", __FILE__, __LINE__, #x); s_failures++; } } while (0)
static uint32_t s_rng = 12345;
static uint32_t next_random(void)
{
   s_rng = s_rng * 1103515245u + 12345u;
   return (s_rng >> 8) ^ (s_rng << 15);
}


/* Rows of blocks of a texture's mip 0 */
static uint32_t up_rows(const d3d12_texture *t)
{
   const unsigned side = dxgi_format_block_side(t->format);
   return (t->height + side - 1) / side;
}

/* An 11- and 10-bit float's NaNs made infinities: a NaN's payload does not
 * pass through the float it is written as (any other value, a denormal or
 * an infinity, does exactly) */
static void no_f11_nans(unsigned char *out, size_t n)
{
   size_t i;
   for (i = 0; i + 4 <= n; i += 4)
   {
      uint32_t v;
      memcpy(&v, out + i, 4);
      if (((v >> 6) & 31) == 31) v &= ~0x3Fu;
      if (((v >> 17) & 31) == 31) v &= ~(0x3Fu << 11);
      if (((v >> 27) & 31) == 31) v &= ~(0x1Fu << 22);
      memcpy(out + i, &v, 4);
   }
}

/* Random texels of @f */
static void random_texels(DXGI_FORMAT f, unsigned char *out, size_t n)
{
   size_t i;
   for (i = 0; i < n; i++)
      out[i] = (unsigned char)next_random();
   if (f == DXGI_FORMAT_R11G11B10_FLOAT)
      no_f11_nans(out, n);
}

/* Mip 0 of slice @slice read back into @out, @bpr octets a row of @rows */
static bool read_rows(d3d12_texture *t, uint32_t slice, unsigned char *out, uint32_t bpr, uint32_t rows)
{
   d3d12_readback r;
   uint32_t pitch, y;
   const unsigned char *p;
   if (!d3d12_readback_start(s_d, &s_pool, &r, t, 0, slice))
      return false;
   p = (const unsigned char *)d3d12_readback_data(s_d, &s_pool, &r, &pitch, true);
   if (!p)
   {
      d3d12_readback_release(&s_pool, &r);
      return false;
   }
   for (y = 0; y < rows; y++)
      memcpy(out + y * bpr, p + y * pitch, bpr);
   d3d12_readback_release(&s_pool, &r);
   return true;
}

static void test_copy_texels(void)
{
   /* Cemu's host formats of each texel size */
   static const DXGI_FORMAT formats[] = {
      DXGI_FORMAT_R8_UNORM, DXGI_FORMAT_R8_SNORM, DXGI_FORMAT_R8_UINT,
      DXGI_FORMAT_R8G8_UNORM, DXGI_FORMAT_R8G8_SNORM, DXGI_FORMAT_R16_UNORM, DXGI_FORMAT_R16_SNORM,
      DXGI_FORMAT_R16_UINT, DXGI_FORMAT_R16_FLOAT, DXGI_FORMAT_B5G6R5_UNORM, DXGI_FORMAT_B5G5R5A1_UNORM,
      DXGI_FORMAT_R8G8B8A8_UNORM, DXGI_FORMAT_R8G8B8A8_SNORM, DXGI_FORMAT_R8G8B8A8_UINT, DXGI_FORMAT_R8G8B8A8_SINT,
      DXGI_FORMAT_R8G8B8A8_UNORM_SRGB, DXGI_FORMAT_R10G10B10A2_UNORM, DXGI_FORMAT_R16G16_UNORM,
      DXGI_FORMAT_R16G16_FLOAT, DXGI_FORMAT_R32_FLOAT, DXGI_FORMAT_R32_UINT, DXGI_FORMAT_R11G11B10_FLOAT,
      DXGI_FORMAT_R16G16B16A16_UNORM, DXGI_FORMAT_R16G16B16A16_SNORM, DXGI_FORMAT_R16G16B16A16_UINT,
      DXGI_FORMAT_R16G16B16A16_FLOAT, DXGI_FORMAT_R32G32_FLOAT, DXGI_FORMAT_R32G32_UINT,
      DXGI_FORMAT_R32G32B32A32_FLOAT, DXGI_FORMAT_R32G32B32A32_UINT };
   const unsigned n = sizeof(formats) / sizeof(formats[0]);
   unsigned a, b, pairs = 0, drawn = 0, bad = 0;
   for (a = 0; a < n; a++)
      for (b = 0; b < n; b++)
      {
         const DXGI_FORMAT fa = formats[a], fb = formats[b];
         const unsigned bytes = dxgi_format_block_bytes(fa);
         unsigned char src[8 * 8 * 16], dst[8 * 8 * 16], got[8 * 8 * 16];
         d3d12_texture ts, td;
         unsigned x, y;
         bool same;
         if (bytes != dxgi_format_block_bytes(fb))
            continue;
         CHECK(dxgi_copy_can(fa, fb));
         if (!d3d12_texture_make(s_d, &ts, D3D12_DIM_2D_ARRAY, fa, 8, 8, 2, 1, D3D12_TEXTURE_TARGET))
            continue;
         if (!d3d12_texture_make(s_d, &td, D3D12_DIM_2D_ARRAY, fb, 8, 8, 2, 1, D3D12_TEXTURE_TARGET))
         {
            d3d12_texture_free(s_d, &ts);
            continue;
         }
         random_texels(fa, src, 8 * 8 * bytes);
         random_texels(fb, dst, 8 * 8 * bytes);
         if (fb == DXGI_FORMAT_R11G11B10_FLOAT)
            no_f11_nans(src, 8 * 8 * bytes);
         d3d12_texture_upload(s_d, &ts, 0, 1, src, 8 * bytes, 8 * bytes * up_rows(&ts));
         d3d12_texture_upload(s_d, &td, 0, 1, dst, 8 * bytes, 8 * bytes * up_rows(&td));
         /* 4 x 5 texels of slice 1 at (2, 1) to slice 1's (3, 2) */
         pairs++;
         drawn += dxgi_format_typeless(fa) == DXGI_FORMAT_UNKNOWN || dxgi_format_typeless(fa) != dxgi_format_typeless(fb);
         if (!d3d12_copy_texels(s_copy, &td, 0, 1, 3, 2, &ts, 0, 1, 2, 1, 4, 5) || !read_rows(&td, 1, got, 8 * bytes, 8))
         {
            printf("FAIL: copy %d -> %d not made\n", (int)fa, (int)fb);
            s_failures++;
            goto next;
         }
         same = true;
         for (y = 0; y < 8; y++)
            for (x = 0; x < 8; x++)
            {
               const bool in = x >= 3 && x < 7 && y >= 2 && y < 7;
               const unsigned char *want = in ? src + ((y - 1) * 8 + (x - 1)) * bytes : dst + (y * 8 + x) * bytes;
               if (memcmp(got + (y * 8 + x) * bytes, want, bytes))
                  same = false;
            }
         if (!same)
         {
            if (bad++ < 6)
               printf("FAIL: copy %d -> %d moved other bits\n", (int)fa, (int)fb);
            s_failures++;
         }
      next:
         d3d12_texture_free(s_d, &ts);
         d3d12_texture_free(s_d, &td);
      }
   printf("d3d12: %u copies of texels between formats of one size (%u drawn across families), %u differing\n",
         pairs, drawn, bad);
   CHECK(pairs > 150 && drawn > 80);
}

/* A 3D texture's depth slice as a target and a source: 2D integer texels
 * into slice 2 of a 3D one of another family, and from it into a 2D one of
 * a third, through the draw each way */
static void test_copy_3d(void)
{
   d3d12_texture a, v, b;
   unsigned char in[8 * 8 * 4], got[8 * 8 * 4], other[8 * 8 * 4 * 4];
   bool ok = true;
   CHECK(d3d12_texture_make(s_d, &a, D3D12_DIM_2D, DXGI_FORMAT_R32_UINT, 8, 8, 1, 1, D3D12_TEXTURE_TARGET));
   CHECK(d3d12_texture_make(s_d, &v, D3D12_DIM_3D, DXGI_FORMAT_R8G8B8A8_UNORM, 8, 8, 4, 1, D3D12_TEXTURE_TARGET));
   CHECK(d3d12_texture_make(s_d, &b, D3D12_DIM_2D, DXGI_FORMAT_R16G16_FLOAT, 8, 8, 1, 1, D3D12_TEXTURE_TARGET));
   random_texels(DXGI_FORMAT_R32_UINT, in, sizeof(in));
   random_texels(DXGI_FORMAT_R8G8B8A8_UNORM, other, sizeof(other));
   d3d12_texture_upload(s_d, &a, 0, 0, in, 32, 32 * up_rows(&a));
   /* the other slices hold something else, which must stay out */
   d3d12_texture_upload(s_d, &v, 0, 1, other, 32, 32 * up_rows(&v));
   d3d12_texture_upload(s_d, &v, 0, 3, other + 256, 32, 32 * up_rows(&v));
   ok &= d3d12_copy_texels(s_copy, &v, 0, 2, 0, 0, &a, 0, 0, 0, 0, 8, 8);
   /* the source read as a shader reads it, the target written */
   CHECK(d3d12_texture_state(&a, 0, 0) == D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE
         && d3d12_texture_state(&v, 0, 0) == D3D12_RESOURCE_STATE_RENDER_TARGET);
   ok &= d3d12_copy_texels(s_copy, &b, 0, 0, 0, 0, &v, 0, 2, 0, 0, 8, 8);
   ok &= read_rows(&b, 0, got, 32, 8);
   if (!ok || memcmp(got, in, sizeof(in)))
   {
      printf("FAIL: texels through a 3D texture's slice changed\n");
      s_failures++;
   }
   else
      printf("d3d12: texels copied into a 3D texture's slice and out of it, across families\n");
   d3d12_texture_free(s_d, &a);
   d3d12_texture_free(s_d, &v);
   d3d12_texture_free(s_d, &b);
}

static void test_copy_blocks(void)
{
   static const struct { DXGI_FORMAT bc, plain; } pairs[] = {
      { DXGI_FORMAT_BC1_UNORM, DXGI_FORMAT_R32G32_UINT }, { DXGI_FORMAT_BC4_UNORM, DXGI_FORMAT_R16G16B16A16_UINT },
      { DXGI_FORMAT_BC3_UNORM, DXGI_FORMAT_R32G32B32A32_UINT }, { DXGI_FORMAT_BC5_SNORM, DXGI_FORMAT_R32G32B32A32_UINT },
      { DXGI_FORMAT_BC2_UNORM_SRGB, DXGI_FORMAT_R32G32B32A32_FLOAT } };
   unsigned i, made = 0;
   for (i = 0; i < sizeof(pairs) / sizeof(pairs[0]); i++)
   {
      const unsigned bytes = dxgi_format_block_bytes(pairs[i].bc);
      unsigned char blocks[4 * 4 * 16], got[4 * 4 * 16], back[4 * 4 * 16];
      d3d12_texture tb, tp, tb2;
      CHECK(dxgi_copy_can(pairs[i].bc, pairs[i].plain) && dxgi_copy_can(pairs[i].plain, pairs[i].bc));
      if (!d3d12_texture_make(s_d, &tb, D3D12_DIM_2D, pairs[i].bc, 16, 16, 1, 1, D3D12_TEXTURE_TARGET))
         continue;
      d3d12_texture_make(s_d, &tp, D3D12_DIM_2D, pairs[i].plain, 4, 4, 1, 1, D3D12_TEXTURE_TARGET);
      d3d12_texture_make(s_d, &tb2, D3D12_DIM_2D, pairs[i].bc, 16, 16, 1, 1, D3D12_TEXTURE_TARGET);
      random_texels(pairs[i].bc, blocks, 4 * 4 * bytes);
      d3d12_texture_upload(s_d, &tb, 0, 0, blocks, 4 * bytes, 4 * bytes * up_rows(&tb));
      /* 16 x 16 texels: 4 x 4 blocks, each one texel of the other */
      CHECK(d3d12_copy_texels(s_copy, &tp, 0, 0, 0, 0, &tb, 0, 0, 0, 0, 16, 16));
      CHECK(d3d12_copy_texels(s_copy, &tb2, 0, 0, 0, 0, &tp, 0, 0, 0, 0, 4, 4));
      if (read_rows(&tp, 0, got, 4 * bytes, 4) && read_rows(&tb2, 0, back, 4 * bytes, 4))
      {
         made++;
         if (memcmp(got, blocks, 4 * 4 * bytes) || memcmp(back, blocks, 4 * 4 * bytes))
         {
            printf("FAIL: blocks of %d through %d changed\n", (int)pairs[i].bc, (int)pairs[i].plain);
            s_failures++;
         }
      }
      d3d12_texture_free(s_d, &tb);
      d3d12_texture_free(s_d, &tp);
      d3d12_texture_free(s_d, &tb2);
   }
   printf("d3d12: %u compressed formats copied to the integer format of their blocks and back\n", made);
   CHECK(made == sizeof(pairs) / sizeof(pairs[0]));
   CHECK(!dxgi_copy_can(DXGI_FORMAT_BC1_UNORM, DXGI_FORMAT_R8G8B8A8_UNORM));
   CHECK(!dxgi_copy_can(DXGI_FORMAT_BC1_UNORM, DXGI_FORMAT_R32G32B32A32_UINT));
}

/* The frontend's picture: a region of a texture scaled into another at a
 * place, the rest of it left as it was; point filtered, each texel a block,
 * linear at the same size the texels themselves */
/* The surface copy from a 3D texture's depth slice */
static void test_copy_surface_3d(void)
{
   d3d12_texture v, c;
   float in[4][8 * 8], got[8 * 8];
   unsigned z, x;
   CHECK(d3d12_texture_make(s_d, &v, D3D12_DIM_3D, DXGI_FORMAT_R32_FLOAT, 8, 8, 4, 1, D3D12_TEXTURE_TARGET));
   CHECK(d3d12_texture_make(s_d, &c, D3D12_DIM_2D, DXGI_FORMAT_R32_FLOAT, 8, 8, 1, 1, D3D12_TEXTURE_TARGET));
   for (z = 0; z < 4; z++)
   {
      for (x = 0; x < 64; x++)
         in[z][x] = (float)(z * 100 + x);
      d3d12_texture_upload(s_d, &v, 0, z, in[z], 32, 32 * 8);
   }
   CHECK(d3d12_copy_surface(s_copy, &c, 0, 0, &v, 0, 2, 8, 8));
   CHECK(read_rows(&c, 0, (unsigned char *)got, 32, 8) && !memcmp(got, in[2], sizeof(got)));
   printf("d3d12: the surface copy from a 3D texture's depth slice\n");
   d3d12_texture_free(s_d, &v);
   d3d12_texture_free(s_d, &c);
}

static void test_copy_blit(void)
{
   d3d12_texture src, dst;
   uint32_t in[8 * 4], out[16 * 16];
   static const float black[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
   unsigned x, y, wrong = 0;
   if (!d3d12_texture_make(s_d, &src, D3D12_DIM_2D, DXGI_FORMAT_R8G8B8A8_UNORM, 8, 4, 1, 1, D3D12_TEXTURE_TARGET))
   {
      CHECK(0);
      return;
   }
   d3d12_texture_make(s_d, &dst, D3D12_DIM_2D, DXGI_FORMAT_R8G8B8A8_UNORM, 16, 16, 1, 1, D3D12_TEXTURE_TARGET);
   /* the left half the region, the right half outside it */
   for (y = 0; y < 4; y++)
      for (x = 0; x < 8; x++)
         in[y * 8 + x] = x < 4 ? (0xFF000000u | (y << 20) | (x << 4) | 0x0F) : 0xFF00FF00u;
   d3d12_texture_upload(s_d, &src, 0, 0, in, 8 * 4, 8 * 4 * 4);
   d3d12_texture_clear_color(s_d, &dst, 0, 0, black);
   CHECK(d3d12_copy_blit(s_copy, &dst, 4, 2, 8, 8, &src, 4, 4, false));
   CHECK(read_rows(&dst, 0, (unsigned char *)out, 16 * 4, 16));
   for (y = 0; y < 16; y++)
      for (x = 0; x < 16; x++)
      {
         const bool inside = x >= 4 && x < 12 && y >= 2 && y < 10;
         const uint32_t want = inside ? in[((y - 2) / 2) * 8 + (x - 4) / 2] : 0xFF000000u;
         wrong += out[y * 16 + x] != want;
      }
   CHECK(wrong == 0);
   /* linear at the region's own size: its texels */
   CHECK(d3d12_copy_blit(s_copy, &dst, 0, 0, 4, 4, &src, 4, 4, true));
   CHECK(read_rows(&dst, 0, (unsigned char *)out, 16 * 4, 16));
   for (y = 0, wrong = 0; y < 4; y++)
      for (x = 0; x < 4; x++)
         wrong += out[y * 16 + x] != in[y * 8 + x];
   CHECK(wrong == 0);
   CHECK(!d3d12_copy_blit(s_copy, &dst, 0, 0, 0, 4, &src, 4, 4, true));
   /* linear at twice the size: between two texels, neither */
   CHECK(d3d12_copy_blit(s_copy, &dst, 0, 0, 8, 8, &src, 4, 4, true));
   CHECK(read_rows(&dst, 0, (unsigned char *)out, 16 * 4, 16));
   CHECK(out[2] != in[0] && out[2] != in[1] && (out[2] & 0xFF) > (in[0] & 0xFF) && (out[2] & 0xFF) < (in[1] & 0xFF));
   CHECK(d3d12_copy_blit(s_copy, &dst, 0, 0, 8, 8, &src, 4, 4, false));
   CHECK(read_rows(&dst, 0, (unsigned char *)out, 16 * 4, 16));
   CHECK(out[2] == in[1]);
   printf("d3d12: a region blitted scaled into place, point and linear\n");
   d3d12_texture_free(s_d, &src);
   d3d12_texture_free(s_d, &dst);
}

static void test_copy_surface(void)
{
   /* depth formats, the colour one of their depth, and the steps a depth
    * value is held in (0: a float's) */
   static const struct { DXGI_FORMAT depth, colour; double unit; } kinds[] = {
      { DXGI_FORMAT_R32_TYPELESS, DXGI_FORMAT_R32_FLOAT, 0.0 },
      { DXGI_FORMAT_R16_TYPELESS, DXGI_FORMAT_R16_UNORM, 65535.0 },
      { DXGI_FORMAT_R32G8X24_TYPELESS, DXGI_FORMAT_R32_FLOAT, 0.0 },
      { DXGI_FORMAT_R24G8_TYPELESS, DXGI_FORMAT_R32_FLOAT, 16777215.0 } };
   unsigned i, x, done = 0;
   for (i = 0; i < sizeof(kinds) / sizeof(kinds[0]); i++)
   {
      d3d12_texture td, tc, tr;
      float in[8 * 8], out[8 * 8];
      uint16_t in16[8 * 8], out16[8 * 8];
      const bool unorm16 = kinds[i].colour == DXGI_FORMAT_R16_UNORM;
      const float cleared = 0.3125f;
      float want;
      bool ok = true;
      if (!d3d12_texture_make(s_d, &td, D3D12_DIM_2D, kinds[i].depth, 8, 8, 1, 1, D3D12_TEXTURE_TARGET))
         continue;
      d3d12_texture_make(s_d, &tc, D3D12_DIM_2D, kinds[i].colour, 8, 8, 1, 1, D3D12_TEXTURE_TARGET);
      d3d12_texture_make(s_d, &tr, D3D12_DIM_2D, kinds[i].colour, 8, 8, 1, 1, D3D12_TEXTURE_TARGET);
      /* a cleared depth into colour's red */
      d3d12_texture_clear_depth(s_d, &td, 0, 0, true, true, cleared, 0x5A);
      CHECK(d3d12_copy_surface(s_copy, &tc, 0, 0, &td, 0, 0, 8, 8));
      want = kinds[i].unit > 0.0 ? (float)(floor(cleared * kinds[i].unit + 0.5) / kinds[i].unit) : cleared;
      if (unorm16)
      {
         ok &= read_rows(&tc, 0, (unsigned char *)out16, 16, 8);
         for (x = 0; x < 64; x++)
            ok &= out16[x] == (uint16_t)(cleared * 65535.0f + 0.5f);
      }
      else
      {
         ok &= read_rows(&tc, 0, (unsigned char *)out, 32, 8);
         for (x = 0; x < 64; x++)
            ok &= out[x] == want;
      }
      /* colour's red into depth and back: what the depth format holds */
      for (x = 0; x < 64; x++)
      {
         in16[x] = (uint16_t)(next_random() & 0xFFFF);
         in[x] = (float)(next_random() % 1000001) / 1000000.0f;
      }
      d3d12_texture_upload(s_d, &tc, 0, 0, unorm16 ? (const void *)in16 : (const void *)in, unorm16 ? 16 : 32,
            (unorm16 ? 16 : 32) * up_rows(&tc));
      CHECK(d3d12_copy_surface(s_copy, &td, 0, 0, &tc, 0, 0, 8, 8));
      CHECK(d3d12_copy_surface(s_copy, &tr, 0, 0, &td, 0, 0, 8, 8));
      if (unorm16)
      {
         ok &= read_rows(&tr, 0, (unsigned char *)out16, 16, 8);
         ok &= memcmp(out16, in16, sizeof(in16)) == 0;
      }
      else
      {
         ok &= read_rows(&tr, 0, (unsigned char *)out, 32, 8);
         for (x = 0; x < 64; x++)
         {
            want = kinds[i].unit > 0.0 ? (float)(floor(in[x] * kinds[i].unit + 0.5) / kinds[i].unit) : in[x];
            if (fabs(out[x] - want) > (kinds[i].unit > 0.0 ? 1.0 / kinds[i].unit : 0.0))
               ok = false;
         }
      }
      if (!ok)
      {
         printf("FAIL: surface copy through depth %d\n", (int)kinds[i].depth);
         s_failures++;
      }
      done++;
      d3d12_texture_free(s_d, &td);
      d3d12_texture_free(s_d, &tc);
      d3d12_texture_free(s_d, &tr);
   }
   printf("d3d12: %u depth formats copied to colour and back as the surface copy does\n", done);
   CHECK(done == sizeof(kinds) / sizeof(kinds[0]));
}


int d3d12_copy_tests(d3d12_device *d)
{
   char err[512];
   s_d = d;
   d3d12_readback_pool_init(&s_pool);
   s_copy = d3d12_copy_new(s_d, err, sizeof(err));
   if (!s_copy)
   {
      printf("FAIL: d3d12_copy_new: %s\n", err);
      return 1;
   }
   /* the raw views, colour and depth formats: each stage's pipelines */
   printf("d3d12: %u copy pipelines made with the module\n", (unsigned)d3d12_copy_pipelines(s_copy));
   CHECK(d3d12_copy_pipelines(s_copy) > 60);
   test_copy_texels();
   test_copy_3d();
   test_copy_blocks();
   test_copy_surface();
   test_copy_surface_3d();
   test_copy_blit();
   {
      /* a copy's draw leaves the list without what was bound */
      const uint32_t epoch = d3d12_device_epoch(s_d);
      d3d12_texture a, b;
      CHECK(d3d12_texture_make(s_d, &a, D3D12_DIM_2D, DXGI_FORMAT_R32_UINT, 4, 4, 1, 1, D3D12_TEXTURE_TARGET));
      CHECK(d3d12_texture_make(s_d, &b, D3D12_DIM_2D, DXGI_FORMAT_R8G8B8A8_UNORM, 4, 4, 1, 1, D3D12_TEXTURE_TARGET));
      CHECK(d3d12_copy_texels(s_copy, &b, 0, 0, 0, 0, &a, 0, 0, 0, 0, 4, 4));
      CHECK(d3d12_device_epoch(s_d) != epoch);
      d3d12_texture_free(s_d, &a);
      d3d12_texture_free(s_d, &b);
   }
   d3d12_copy_free(s_copy);
   s_copy = NULL;
   d3d12_readback_pool_free(s_d, &s_pool);
   d3d12_device_wait(s_d, d3d12_device_submit(s_d));
   return s_failures;
}
