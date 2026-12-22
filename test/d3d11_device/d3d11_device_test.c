/* The Direct3D 11 renderer's device layer (d3d11_device.c) on a runtime:
 * WARP on Windows, the device's own with D3D11_TEST_HARDWARE (DXVK under
 * wine).
 *  - every format the renderer maps is made, and texels uploaded come back
 *    as they went in (copied through a staging texture);
 *  - clears, the state caches (one object a description), the rings
 *    wrapping with what they hold intact;
 *  - stages compiled by rslc from Vulkan's GLSL drawn, with and without a
 *    geometry stage: what Vulkan draws at the top is at the top, the colour
 *    read from constants bound at a ring offset.
 * C89. */

#define COBJMACROS
#include <windows.h>
#include <initguid.h>
#include <d3d11.h>
#include <d3d11_1.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "Cafe/HW/Latte/Renderer/D3D11/d3d11_device.h"

static int s_failures;
#define CHECK(x) do { if (!(x)) { printf("%s:%d: CHECK(%s)\n", __FILE__, __LINE__, #x); s_failures++; } } while (0)

static ID3D11Device *s_dev;
static ID3D11DeviceContext *s_ctx;
static d3d11_device *s_d;

/* The texels of one 2D texture's mip 0, slice 0 (@w x @h, @bpp octets
 * each) into @out, through a staging copy */
static bool read_back(d3d11_texture *t, unsigned w, unsigned h, unsigned bytes_per_row, unsigned rows, unsigned char *out)
{
   D3D11_TEXTURE2D_DESC desc;
   ID3D11Texture2D *staging = NULL;
   D3D11_MAPPED_SUBRESOURCE m;
   unsigned y;
   ID3D11Texture2D_GetDesc((ID3D11Texture2D *)t->resource, &desc);
   desc.Width = w;
   desc.Height = h;
   desc.MipLevels = 1;
   desc.ArraySize = 1;
   desc.Usage = D3D11_USAGE_STAGING;
   desc.BindFlags = 0;
   desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
   desc.MiscFlags = 0;
   if (FAILED(ID3D11Device_CreateTexture2D(s_dev, &desc, NULL, &staging)))
      return false;
   ID3D11DeviceContext_CopySubresourceRegion(s_ctx, (ID3D11Resource *)staging, 0, 0, 0, 0, t->resource, 0, NULL);
   if (FAILED(ID3D11DeviceContext_Map(s_ctx, (ID3D11Resource *)staging, 0, D3D11_MAP_READ, 0, &m)))
   {
      ID3D11Texture2D_Release(staging);
      return false;
   }
   for (y = 0; y < rows; y++)
      memcpy(out + y * bytes_per_row, (unsigned char *)m.pData + y * m.RowPitch, bytes_per_row);
   ID3D11DeviceContext_Unmap(s_ctx, (ID3D11Resource *)staging, 0);
   ID3D11Texture2D_Release(staging);
   return true;
}

static void test_formats(void)
{
   /* the Vulkan formats Cemu chooses (VulkanRenderer::GetTextureFormatInfoVK) */
   static const unsigned vk[] = { 4, 8, 9, 10, 13, 16, 17, 37, 38, 41, 42, 43, 64, 70, 71, 74, 76, 77, 83,
      91, 92, 95, 97, 98, 100, 101, 103, 107, 109, 122, 124, 126, 129, 130,
      133, 134, 135, 136, 137, 138, 139, 140, 141, 142 };
   /* and those Direct3D lays out otherwise: the renderer decodes them to
    * another */
   static const unsigned none[] = { 1, 2, 6, 59 };
   unsigned i, made = 0, round = 0;
   for (i = 0; i < sizeof(none) / sizeof(none[0]); i++)
      CHECK(d3d11_format_from_vk(none[i]) == DXGI_FORMAT_UNKNOWN);
   for (i = 0; i < sizeof(vk) / sizeof(vk[0]); i++)
   {
      const DXGI_FORMAT f = d3d11_format_from_vk(vk[i]);
      const unsigned side = d3d11_format_block_side(f), bytes = d3d11_format_block_bytes(f);
      d3d11_texture t;
      unsigned char in[8 * 8 * 16], out[8 * 8 * 16];
      unsigned k, row, rows;
      CHECK(f != DXGI_FORMAT_UNKNOWN && bytes != 0);
      if (!d3d11_texture_make(s_d, &t, D3D11_DIM_2D, f, 8, 8, 1, 1, 1))
      {
         printf("FAIL: format %u (DXGI %d) not made\n", vk[i], (int)f);
         s_failures++;
         continue;
      }
      made++;
      if (t.depth_target)
      {
         CHECK(d3d11_texture_dsv(s_d, &t, 0, 0, 1) != NULL);
         CHECK(d3d11_texture_srv(s_d, &t, 0, 1, 0, 1, false) != NULL);
         /* the same view asked again: the one kept */
         CHECK(d3d11_texture_dsv(s_d, &t, 0, 0, 1) == d3d11_texture_dsv(s_d, &t, 0, 0, 1));
         d3d11_texture_free(&t);
         continue;
      }
      CHECK(d3d11_texture_srv(s_d, &t, 0, 1, 0, 1, false) != NULL);
      if (side == 1)
         CHECK(d3d11_texture_rtv(s_d, &t, 0, 0, 1) != NULL);
      /* texels in and back out: the format's own layout, untouched */
      row = (8 / side) * bytes;
      rows = 8 / side;
      for (k = 0; k < row * rows; k++)
         in[k] = (unsigned char)(k * 7 + vk[i]);
      d3d11_texture_upload(s_d, &t, 0, 0, in, row, row * rows);
      if (read_back(&t, 8, 8, row, rows, out))
      {
         if (!memcmp(in, out, row * rows))
            round++;
         else
         {
            printf("FAIL: format %u (DXGI %d) did not come back as it went in\n", vk[i], (int)f);
            s_failures++;
         }
      }
      d3d11_texture_free(&t);
   }
   printf("d3d11: %u formats made, %u read back as written\n", made, round);
}

static void test_clear_and_states(void)
{
   d3d11_texture t;
   unsigned char px[8 * 8 * 4];
   static const float rgba[4] = { 1.f, 0.f, 0.5f, 1.f };
   D3D11_BLEND_DESC b1, b2;
   D3D11_SAMPLER_DESC sd;
   CHECK(d3d11_texture_make(s_d, &t, D3D11_DIM_2D, DXGI_FORMAT_R8G8B8A8_UNORM, 8, 8, 1, 1, 1));
   d3d11_texture_clear_color(s_d, &t, 0, 0, rgba);
   CHECK(read_back(&t, 8, 8, 32, 8, px));
   CHECK(px[0] == 255 && px[1] == 0 && (px[2] == 127 || px[2] == 128) && px[3] == 255);
   CHECK(px[sizeof(px) - 4] == 255);
   d3d11_texture_free(&t);

   memset(&b1, 0, sizeof(b1));
   b1.RenderTarget[0].RenderTargetWriteMask = 0xF;
   b2 = b1;
   b2.RenderTarget[0].BlendEnable = TRUE;
   b2.RenderTarget[0].SrcBlend = D3D11_BLEND_SRC_ALPHA;
   b2.RenderTarget[0].DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
   b2.RenderTarget[0].BlendOp = D3D11_BLEND_OP_ADD;
   b2.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE;
   b2.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_ZERO;
   b2.RenderTarget[0].BlendOpAlpha = D3D11_BLEND_OP_ADD;
   CHECK(d3d11_blend(s_d, &b1) != NULL);
   CHECK(d3d11_blend(s_d, &b1) == d3d11_blend(s_d, &b1));
   CHECK(d3d11_blend(s_d, &b2) != NULL && d3d11_blend(s_d, &b2) != d3d11_blend(s_d, &b1));
   memset(&sd, 0, sizeof(sd));
   sd.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
   sd.AddressU = sd.AddressV = sd.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
   sd.MaxLOD = D3D11_FLOAT32_MAX;
   CHECK(d3d11_sampler(s_d, &sd) != NULL && d3d11_sampler(s_d, &sd) == d3d11_sampler(s_d, &sd));
   /* a description Direct3D refuses: none, and the next good one still made */
   sd.MaxAnisotropy = 1000;
   sd.Filter = D3D11_FILTER_ANISOTROPIC;
   CHECK(d3d11_sampler(s_d, &sd) == NULL);
}

static void test_rings(void)
{
   /* 600 writes of 1000 octets through a 64 KiB ring: it wraps nine times,
    * and the last write is where it says, as written */
   unsigned char data[1000], back[1000];
   ID3D11Buffer *buffer = NULL, *staging = NULL;
   uint32_t offset = 0, last = 0;
   D3D11_BUFFER_DESC desc;
   D3D11_MAPPED_SUBRESOURCE m;
   D3D11_BOX box;
   int i, wraps = 0;
   for (i = 0; i < 600; i++)
   {
      memset(data, i & 0xFF, sizeof(data));
      CHECK(d3d11_ring_write(s_d, D3D11_RING_GEOMETRY, data, sizeof(data), 4, &buffer, &offset));
      CHECK(offset % 4 == 0);
      if (i && offset < last)
         wraps++;
      last = offset;
   }
   CHECK(wraps >= 8);
   /* larger than the ring: refused */
   {
      static unsigned char big[70000];
      CHECK(!d3d11_ring_write(s_d, D3D11_RING_GEOMETRY, big, sizeof(big), 4, &buffer, &offset));
   }
   memset(&desc, 0, sizeof(desc));
   desc.ByteWidth = sizeof(back);
   desc.Usage = D3D11_USAGE_STAGING;
   desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
   CHECK(SUCCEEDED(ID3D11Device_CreateBuffer(s_dev, &desc, NULL, &staging)));
   box.left = last;
   box.right = last + sizeof(back);
   box.top = box.front = 0;
   box.bottom = box.back = 1;
   ID3D11DeviceContext_CopySubresourceRegion(s_ctx, (ID3D11Resource *)staging, 0, 0, 0, 0, (ID3D11Resource *)buffer, 0, &box);
   if (SUCCEEDED(ID3D11DeviceContext_Map(s_ctx, (ID3D11Resource *)staging, 0, D3D11_MAP_READ, 0, &m)))
   {
      memcpy(back, m.pData, sizeof(back));
      ID3D11DeviceContext_Unmap(s_ctx, (ID3D11Resource *)staging, 0);
   }
   memset(data, 599 & 0xFF, sizeof(data));
   CHECK(!memcmp(back, data, sizeof(back)));
   ID3D11Buffer_Release(staging);
   /* constants: at 256-octet offsets */
   CHECK(d3d11_ring_write(s_d, D3D11_RING_CONSTANTS, data, 16, 256, &buffer, &offset));
   CHECK(d3d11_ring_write(s_d, D3D11_RING_CONSTANTS, data, 16, 256, &buffer, &offset));
   CHECK(offset % 256 == 0 && offset >= 256);
}

/* A vertex stage as the decompiler writes it for Vulkan: y down in clip
 * space, a uniform block at a binding */
static const char s_vs[] =
   "#version 450\n"
   "layout(location = 0) in vec2 pos;\n"
   "layout(location = 0) out vec4 v_colour;\n"
   "layout(binding = 1, std140) uniform Colour { vec4 c; } u;\n"
   "void main()\n"
   "{\n"
   "   gl_Position = vec4(pos, 0.5, 1.0);\n"
   "   v_colour = u.c;\n"
   "}\n";
static const char s_ps[] =
   "#version 450\n"
   "layout(location = 0) in vec4 v_colour;\n"
   "layout(location = 0) out vec4 o;\n"
   "void main()\n"
   "{\n"
   "   o = v_colour;\n"
   "}\n";
/* a geometry stage between them that passes each triangle on */
static const char s_gs[] =
   "#version 450\n"
   "layout(triangles) in;\n"
   "layout(triangle_strip, max_vertices = 3) out;\n"
   "layout(location = 0) in vec4 g_in[];\n"
   "layout(location = 0) out vec4 g_out;\n"
   "void main()\n"
   "{\n"
   "   int i;\n"
   "   for (i = 0; i < 3; i++)\n"
   "   {\n"
   "      gl_Position = gl_in[i].gl_Position;\n"
   "      g_out = g_in[i];\n"
   "      EmitVertex();\n"
   "   }\n"
   "   EndPrimitive();\n"
   "}\n";

static void draw_and_check(const d3d11_shader *vs, const d3d11_shader *gs, const d3d11_shader *ps, const char *what)
{
   /* a triangle over Vulkan's top half: y from -1 (the top) to 0 */
   static const float tri[6] = { -3.f, -1.f, 3.f, -1.f, 0.f, 0.f };
   static const float colour[4] = { 0.f, 1.f, 0.f, 1.f };
   static const float black[4] = { 0.f, 0.f, 0.f, 0.f };
   D3D11_INPUT_ELEMENT_DESC el;
   ID3D11InputLayout *layout;
   ID3D11Buffer *vb = NULL, *cb = NULL;
   uint32_t vb_off = 0, cb_off = 0;
   UINT stride = 8, first, num = 16;
   ID3D11DeviceContext1 *c = d3d11_device_context(s_d);
   d3d11_texture rt;
   ID3D11RenderTargetView *rtv;
   D3D11_VIEWPORT vp;
   D3D11_RASTERIZER_DESC rd;
   unsigned char px[8 * 8 * 4];
   memset(&el, 0, sizeof(el));
   el.SemanticName = "TEXCOORD";
   el.SemanticIndex = 0;
   el.Format = DXGI_FORMAT_R32G32_FLOAT;
   layout = d3d11_input_layout(s_d, vs, &el, 1);
   CHECK(layout != NULL);
   CHECK(d3d11_input_layout(s_d, vs, &el, 1) == layout);
   CHECK(d3d11_texture_make(s_d, &rt, D3D11_DIM_2D, DXGI_FORMAT_R8G8B8A8_UNORM, 8, 8, 1, 1, 1));
   rtv = d3d11_texture_rtv(s_d, &rt, 0, 0, 1);
   ID3D11DeviceContext1_ClearRenderTargetView(c, rtv, black);
   CHECK(d3d11_ring_write(s_d, D3D11_RING_GEOMETRY, tri, sizeof(tri), 4, &vb, &vb_off));
   /* (a write ahead of the colour: it is not at the ring's front) */
   CHECK(d3d11_ring_write(s_d, D3D11_RING_CONSTANTS, black, sizeof(black), 256, &cb, &cb_off));
   CHECK(d3d11_ring_write(s_d, D3D11_RING_CONSTANTS, colour, sizeof(colour), 256, &cb, &cb_off));
   CHECK(cb_off != 0);
   first = cb_off / 16;
   ID3D11DeviceContext1_IASetInputLayout(c, layout);
   ID3D11DeviceContext1_IASetPrimitiveTopology(c, D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
   ID3D11DeviceContext1_IASetVertexBuffers(c, 0, 1, &vb, &stride, &vb_off);
   ID3D11DeviceContext1_VSSetShader(c, (ID3D11VertexShader *)vs->shader, NULL, 0);
   ID3D11DeviceContext1_GSSetShader(c, gs ? (ID3D11GeometryShader *)gs->shader : NULL, NULL, 0);
   ID3D11DeviceContext1_PSSetShader(c, (ID3D11PixelShader *)ps->shader, NULL, 0);
   ID3D11DeviceContext1_VSSetConstantBuffers1(c, 1, 1, &cb, &first, &num);
   memset(&rd, 0, sizeof(rd));
   rd.FillMode = D3D11_FILL_SOLID;
   rd.CullMode = D3D11_CULL_NONE;
   rd.DepthClipEnable = TRUE;
   ID3D11DeviceContext1_RSSetState(c, d3d11_raster(s_d, &rd));
   vp.TopLeftX = vp.TopLeftY = 0.f;
   vp.Width = vp.Height = 8.f;
   vp.MinDepth = 0.f;
   vp.MaxDepth = 1.f;
   ID3D11DeviceContext1_RSSetViewports(c, 1, &vp);
   ID3D11DeviceContext1_OMSetRenderTargets(c, 1, &rtv, NULL);
   ID3D11DeviceContext1_Draw(c, 3, 0);
   ID3D11DeviceContext1_OMSetRenderTargets(c, 0, NULL, NULL);
   CHECK(read_back(&rt, 8, 8, 32, 8, px));
   {
      /* the top row green, the bottom one black */
      const int top = px[1] == 255 && px[0] == 0 && px[2] == 0;
      const int bottom = px[7 * 32 + 1] == 0;
      printf("d3d11: drawn %s: top %s, bottom %s\n", what, top ? "green" : "NOT green", bottom ? "black" : "NOT black");
      CHECK(top && bottom);
   }
   d3d11_texture_free(&rt);
}

static void test_shaders(void)
{
   d3d11_shader vs, vs_for_gs, ps, gs;
   char err[256];
   err[0] = '\0';
   CHECK(d3d11_shader_make(s_d, &vs, D3D11_STAGE_VERTEX, true, s_vs, sizeof(s_vs) - 1, err, sizeof(err)));
   /* the same in front of a geometry stage, which turns y instead */
   CHECK(d3d11_shader_make(s_d, &vs_for_gs, D3D11_STAGE_VERTEX, false, s_vs, sizeof(s_vs) - 1, err, sizeof(err)));
   if (err[0])
      printf("rslc: %s\n", err);
   CHECK(d3d11_shader_make(s_d, &ps, D3D11_STAGE_PIXEL, false, s_ps, sizeof(s_ps) - 1, err, sizeof(err)));
   if (!vs.shader || !ps.shader)
      return;
   CHECK(vs.bytecode != NULL && vs.id != 0);
   draw_and_check(&vs, NULL, &ps, "with a vertex stage");
   err[0] = '\0';
   if (d3d11_shader_make(s_d, &gs, D3D11_STAGE_GEOMETRY, true, s_gs, sizeof(s_gs) - 1, err, sizeof(err)))
   {
      draw_and_check(&vs_for_gs, &gs, &ps, "through a geometry stage");
      d3d11_shader_free(&gs);
   }
   else
   {
      printf("FAIL: geometry stage: %s\n", err);
      s_failures++;
   }
   /* a stage rslc refuses: a message, nothing made */
   err[0] = '\0';
   {
      static const char bad[] = "#version 450\nvoid main() { undeclared = 1; }\n";
      CHECK(!d3d11_shader_make(s_d, &gs, D3D11_STAGE_PIXEL, false, bad, sizeof(bad) - 1, err, sizeof(err)));
   }
   CHECK(err[0] != '\0' && gs.shader == NULL);
   d3d11_shader_free(&vs);
   d3d11_shader_free(&vs_for_gs);
   d3d11_shader_free(&ps);
}

int main(void)
{
   const int hardware = getenv("D3D11_TEST_HARDWARE") != NULL;
   D3D_FEATURE_LEVEL want = D3D_FEATURE_LEVEL_11_1, got;
   if (FAILED(D3D11CreateDevice(NULL, hardware ? D3D_DRIVER_TYPE_HARDWARE : D3D_DRIVER_TYPE_WARP, NULL, 0, &want, 1,
         D3D11_SDK_VERSION, &s_dev, &got, &s_ctx)))
   {
      printf("FAIL: no Direct3D 11.1 device\n");
      return 1;
   }
   s_d = d3d11_device_new(s_dev, s_ctx, 65536);
   CHECK(s_d != NULL);
   if (s_d)
   {
      test_formats();
      test_clear_and_states();
      test_rings();
      test_shaders();
      d3d11_device_free(s_d);
   }
   ID3D11DeviceContext_Release(s_ctx);
   ID3D11Device_Release(s_dev);
   printf(s_failures ? "d3d11_device_test: %d failure(s)\n" : "d3d11_device_test: all passed\n", s_failures);
   return s_failures ? 1 : 0;
}
