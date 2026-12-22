/* The Direct3D 11 renderer's device layer (d3d11_device.c) on a runtime:
 * WARP on Windows, the device's own with D3D11_TEST_HARDWARE (DXVK under
 * wine).
 *  - every format the renderer maps is made, and texels uploaded come back
 *    as they went in (copied through a staging texture);
 *  - clears, the state caches (one object a description), the rings
 *    wrapping with what they hold intact;
 *  - stages compiled by rslc from Vulkan's GLSL drawn, with and without a
 *    geometry stage: what Vulkan draws at the top is at the top, the colour
 *    read from constants bound at a ring offset;
 *  - the state translation (d3d11_state.c): every blend factor, op,
 *    comparison, stencil op, filter and address mode makes a state object
 *    the runtime takes; every vertex format an input layout, at the odd
 *    offsets Latte's attributes have; the front face as culling finds it;
 *    clip space's y up (Cemu's, OpenGL's) drawn at the top unturned.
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
#include "Cafe/HW/Latte/Renderer/D3D11/d3d11_state.h"
#include "Cafe/HW/Latte/Renderer/latte_format.h"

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
   /* the Vulkan formats Cemu chooses among (latte_format_choose) */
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

/* ------------------------------------------------------------------ */
/* State translation                                                   */
/* ------------------------------------------------------------------ */

static void test_state_objects(void)
{
   static const VkBlendFactor factors[] = { VK_BLEND_FACTOR_ZERO, VK_BLEND_FACTOR_ONE, VK_BLEND_FACTOR_SRC_COLOR,
      VK_BLEND_FACTOR_ONE_MINUS_SRC_COLOR, VK_BLEND_FACTOR_DST_COLOR, VK_BLEND_FACTOR_ONE_MINUS_DST_COLOR,
      VK_BLEND_FACTOR_SRC_ALPHA, VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA, VK_BLEND_FACTOR_DST_ALPHA,
      VK_BLEND_FACTOR_ONE_MINUS_DST_ALPHA, VK_BLEND_FACTOR_CONSTANT_COLOR, VK_BLEND_FACTOR_ONE_MINUS_CONSTANT_COLOR,
      VK_BLEND_FACTOR_CONSTANT_ALPHA, VK_BLEND_FACTOR_ONE_MINUS_CONSTANT_ALPHA, VK_BLEND_FACTOR_SRC_ALPHA_SATURATE,
      VK_BLEND_FACTOR_SRC1_COLOR, VK_BLEND_FACTOR_ONE_MINUS_SRC1_COLOR, VK_BLEND_FACTOR_SRC1_ALPHA,
      VK_BLEND_FACTOR_ONE_MINUS_SRC1_ALPHA };
   static const VkBlendOp ops[] = { VK_BLEND_OP_ADD, VK_BLEND_OP_SUBTRACT, VK_BLEND_OP_REVERSE_SUBTRACT,
      VK_BLEND_OP_MIN, VK_BLEND_OP_MAX };
   static const VkSamplerAddressMode modes[] = { VK_SAMPLER_ADDRESS_MODE_REPEAT, VK_SAMPLER_ADDRESS_MODE_MIRRORED_REPEAT,
      VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE, VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER,
      VK_SAMPLER_ADDRESS_MODE_MIRROR_CLAMP_TO_EDGE };
   unsigned i, j, k, made = 0, refused = 0;
   VkPipelineColorBlendAttachmentState att[8];
   D3D11_BLEND_DESC bd;
   d3d11_vk_depth ds;
   D3D11_DEPTH_STENCIL_DESC dd;
   D3D11_RASTERIZER_DESC rd;
   VkSamplerCreateInfo si;
   D3D11_SAMPLER_DESC sd;
   static const float border[4] = { 0.f, 0.f, 0.f, 1.f };
   /* every factor in a colour and an alpha slot, every op */
   for (i = 0; i < sizeof(factors) / sizeof(factors[0]); i++)
      for (j = 0; j < sizeof(ops) / sizeof(ops[0]); j++)
      {
         memset(att, 0, sizeof(att));
         for (k = 0; k < 8; k++)
         {
            att[k].blendEnable = k < 2;
            att[k].srcColorBlendFactor = factors[i];
            att[k].dstColorBlendFactor = factors[(i + k + 1) % (sizeof(factors) / sizeof(factors[0]))];
            att[k].srcAlphaBlendFactor = factors[i];
            att[k].dstAlphaBlendFactor = factors[(i + 3) % (sizeof(factors) / sizeof(factors[0]))];
            att[k].colorBlendOp = ops[j];
            att[k].alphaBlendOp = ops[(j + 1) % 5];
            att[k].colorWriteMask = 0xF;
         }
         /* (dual source on the first target alone, as Direct3D allows it) */
         if (factors[i] >= VK_BLEND_FACTOR_SRC1_COLOR)
            for (k = 1; k < 8; k++)
               att[k].blendEnable = VK_FALSE;
         d3d11_blend_desc(&bd, att, (i & 1) != 0);
         if (d3d11_blend(s_d, &bd))
            made++;
         else
         {
            refused++;
            printf("FAIL: blend factor %d op %d refused\n", (int)factors[i], (int)ops[j]);
         }
      }
   /* every comparison and stencil op */
   for (i = 0; i <= VK_COMPARE_OP_ALWAYS; i++)
      for (j = 0; j <= VK_STENCIL_OP_DECREMENT_AND_WRAP; j++)
      {
         memset(&ds, 0, sizeof(ds));
         ds.depth_test = (i & 1) != 0;
         ds.depth_write = (j & 1) != 0;
         ds.depth_op = (VkCompareOp)i;
         ds.stencil_test = VK_TRUE;
         ds.front_fail = ds.back_pass = (VkStencilOp)j;
         ds.front_pass = ds.back_depth_fail = (VkStencilOp)((j + 1) % 8);
         ds.front_depth_fail = ds.back_fail = (VkStencilOp)((j + 2) % 8);
         ds.front_op = ds.back_op = (VkCompareOp)((i + j) % 8);
         d3d11_depth_desc(&dd, &ds, 0xFF, 0x0F);
         if (d3d11_depth(s_d, &dd))
            made++;
         else
            refused++;
      }
   /* rasterizer: cull, winding, bias, clip */
   for (i = 0; i < 16; i++)
   {
      memset(&ds, 0, sizeof(ds));
      ds.cull = (VkCullModeFlags)(i & 3);
      ds.front = (i & 4) ? VK_FRONT_FACE_COUNTER_CLOCKWISE : VK_FRONT_FACE_CLOCKWISE;
      d3d11_raster_desc(&rd, &ds, (i & 8) != 0, (i & 1) != 0, 3.f, 1.5f, 0.f, (i & 2) != 0, false);
      CHECK(rd.FrontCounterClockwise == (((i & 4) != 0) != ((i & 8) != 0)));
      if (d3d11_raster(s_d, &rd))
         made++;
      else
         refused++;
   }
   /* samplers: filters, address modes, comparison, anisotropy */
   for (i = 0; i < 64; i++)
   {
      memset(&si, 0, sizeof(si));
      si.magFilter = (i & 1) ? VK_FILTER_LINEAR : VK_FILTER_NEAREST;
      si.minFilter = (i & 2) ? VK_FILTER_LINEAR : VK_FILTER_NEAREST;
      si.mipmapMode = (i & 4) ? VK_SAMPLER_MIPMAP_MODE_LINEAR : VK_SAMPLER_MIPMAP_MODE_NEAREST;
      si.compareEnable = (i & 8) != 0;
      si.compareOp = (VkCompareOp)(i % 8);
      si.anisotropyEnable = (i & 16) != 0;
      si.maxAnisotropy = (i & 32) ? 64.f : 8.f; /* past Direct3D's 16 too */
      si.addressModeU = modes[i % 5];
      si.addressModeV = modes[(i / 5) % 5];
      si.addressModeW = modes[(i / 25) % 5];
      si.mipLodBias = -0.5f;
      si.maxLod = 15.f;
      d3d11_sampler_desc(&sd, &si, border);
      if (d3d11_sampler(s_d, &sd))
         made++;
      else
      {
         refused++;
         printf("FAIL: sampler %u refused\n", i);
      }
   }
   printf("d3d11: %u state objects made from Vulkan's terms, %u refused\n", made, refused);
   CHECK(refused == 0);
}

/* A vertex stage reading one attribute as the decompiler does: raw integers */
static const char s_vs_attr[] =
   "#version 450\n"
   "layout(location = 0) in uvec4 attr;\n"
   "void main()\n"
   "{\n"
   "   gl_Position = vec4(attr) * 0.0;\n"
   "}\n";

static void test_vertex_formats(void)
{
   static const VkFormat formats[] = { VK_FORMAT_R8_UINT, VK_FORMAT_R8G8_UINT, VK_FORMAT_R8G8B8_UINT,
      VK_FORMAT_R8G8B8A8_UINT, VK_FORMAT_R16_UINT, VK_FORMAT_R16G16_UINT, VK_FORMAT_R16G16B16_UINT,
      VK_FORMAT_R16G16B16A16_UINT, VK_FORMAT_R32_UINT, VK_FORMAT_R32G32_UINT, VK_FORMAT_R32G32B32_UINT,
      VK_FORMAT_R32G32B32A32_UINT };
   static const uint32_t offsets[] = { 0, 4, 8, 12, 16, 20, 24, 28 };
   d3d11_shader vs;
   char err[256];
   unsigned i, o, made = 0, refused = 0;
   CHECK(d3d11_vertex_format(VK_FORMAT_UNDEFINED) == DXGI_FORMAT_UNKNOWN);
   if (!d3d11_shader_make(s_d, &vs, D3D11_STAGE_VERTEX, false, s_vs_attr, sizeof(s_vs_attr) - 1, err, sizeof(err)))
   {
      printf("FAIL: rslc: %s\n", err);
      s_failures++;
      return;
   }
   for (i = 0; i < sizeof(formats) / sizeof(formats[0]); i++)
      for (o = 0; o < sizeof(offsets) / sizeof(offsets[0]); o++)
      {
         VkVertexInputBindingDescription b;
         VkVertexInputAttributeDescription a;
         D3D11_INPUT_ELEMENT_DESC el[32];
         uint32_t n;
         b.binding = 3;
         b.stride = 64;
         b.inputRate = (o & 1) ? VK_VERTEX_INPUT_RATE_INSTANCE : VK_VERTEX_INPUT_RATE_VERTEX;
         a.location = 0;
         a.binding = 3;
         a.format = formats[i];
         a.offset = offsets[o];
         n = d3d11_input_elements(el, &b, 1, &a, 1);
         CHECK(n == 1 && el[0].InputSlot == 3 && el[0].SemanticIndex == 0);
         CHECK((o & 1) ? (el[0].InputSlotClass == D3D11_INPUT_PER_INSTANCE_DATA && el[0].InstanceDataStepRate == 1)
                       : (el[0].InputSlotClass == D3D11_INPUT_PER_VERTEX_DATA && el[0].InstanceDataStepRate == 0));
         CHECK(el[0].AlignedByteOffset == offsets[o]);
         if (d3d11_input_layout(s_d, &vs, el, n))
            made++;
         else
         {
            refused++;
            printf("FAIL: vertex format %d at offset %u refused\n", (int)formats[i], offsets[o]);
         }
      }
   printf("d3d11: %u input layouts made, %u refused\n", made, refused);
   CHECK(refused == 0);
   d3d11_shader_free(&vs);
}

/* Clip space's y up, as Cemu's shaders write it (OpenGL's): a triangle
 * over the upper half, wound counter-clockwise in that space */
static const char s_vs_up[] =
   "#version 450\n"
   "layout(location = 0) in vec2 pos;\n"
   "void main()\n"
   "{\n"
   "   gl_Position = vec4(pos, 0.5, 1.0);\n"
   "}\n";
static const char s_ps_white[] =
   "#version 450\n"
   "layout(location = 0) out vec4 o;\n"
   "void main()\n"
   "{\n"
   "   o = vec4(1.0);\n"
   "}\n";

/* Drawn with @front and @cull: whether the top row was drawn and the
 * bottom one left */
static int draw_up(const d3d11_shader *vs, const d3d11_shader *ps, VkFrontFace front, VkCullModeFlags cull)
{
   /* counter-clockwise on the target (y down): top left, the middle, top right */
   static const float tri[6] = { -3.f, 1.f, 0.f, 0.f, 3.f, 1.f };
   static const float black[4] = { 0.f, 0.f, 0.f, 0.f };
   D3D11_INPUT_ELEMENT_DESC el;
   ID3D11Buffer *vb = NULL;
   uint32_t vb_off = 0;
   UINT stride = 8;
   ID3D11DeviceContext1 *c = d3d11_device_context(s_d);
   d3d11_texture rt;
   ID3D11RenderTargetView *rtv;
   D3D11_VIEWPORT vp;
   D3D11_RASTERIZER_DESC rd;
   d3d11_vk_depth ds;
   unsigned char px[8 * 8 * 4];
   int result = -1;
   memset(&el, 0, sizeof(el));
   el.SemanticName = "TEXCOORD";
   el.Format = DXGI_FORMAT_R32G32_FLOAT;
   if (!d3d11_texture_make(s_d, &rt, D3D11_DIM_2D, DXGI_FORMAT_R8G8B8A8_UNORM, 8, 8, 1, 1, 1))
      return -1;
   rtv = d3d11_texture_rtv(s_d, &rt, 0, 0, 1);
   ID3D11DeviceContext1_ClearRenderTargetView(c, rtv, black);
   d3d11_ring_write(s_d, D3D11_RING_GEOMETRY, tri, sizeof(tri), 4, &vb, &vb_off);
   ID3D11DeviceContext1_IASetInputLayout(c, d3d11_input_layout(s_d, vs, &el, 1));
   ID3D11DeviceContext1_IASetPrimitiveTopology(c, d3d11_topology(VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST));
   ID3D11DeviceContext1_IASetVertexBuffers(c, 0, 1, &vb, &stride, &vb_off);
   ID3D11DeviceContext1_VSSetShader(c, (ID3D11VertexShader *)vs->shader, NULL, 0);
   ID3D11DeviceContext1_GSSetShader(c, NULL, NULL, 0);
   ID3D11DeviceContext1_PSSetShader(c, (ID3D11PixelShader *)ps->shader, NULL, 0);
   memset(&ds, 0, sizeof(ds));
   ds.cull = cull;
   ds.front = front;
   d3d11_raster_desc(&rd, &ds, false, false, 0.f, 0.f, 0.f, true, false);
   ID3D11DeviceContext1_RSSetState(c, d3d11_raster(s_d, &rd));
   vp.TopLeftX = vp.TopLeftY = 0.f;
   vp.Width = vp.Height = 8.f;
   vp.MinDepth = 0.f;
   vp.MaxDepth = 1.f;
   ID3D11DeviceContext1_RSSetViewports(c, 1, &vp);
   {
      /* (the translated state scissors, as the renderer always does) */
      D3D11_RECT r;
      r.left = r.top = 0;
      r.right = r.bottom = 8;
      ID3D11DeviceContext1_RSSetScissorRects(c, 1, &r);
   }
   ID3D11DeviceContext1_OMSetRenderTargets(c, 1, &rtv, NULL);
   ID3D11DeviceContext1_Draw(c, 3, 0);
   ID3D11DeviceContext1_OMSetRenderTargets(c, 0, NULL, NULL);
   if (read_back(&rt, 8, 8, 32, 8, px))
      result = (px[0] == 255 ? 1 : 0) | (px[7 * 32] == 0 ? 2 : 0);
   d3d11_texture_free(&rt);
   return result;
}

static void test_up_and_winding(void)
{
   d3d11_shader vs, ps;
   char err[256];
   if (!d3d11_shader_make(s_d, &vs, D3D11_STAGE_VERTEX, false, s_vs_up, sizeof(s_vs_up) - 1, err, sizeof(err))
         || !d3d11_shader_make(s_d, &ps, D3D11_STAGE_PIXEL, false, s_ps_white, sizeof(s_ps_white) - 1, err, sizeof(err)))
   {
      printf("FAIL: rslc: %s\n", err);
      s_failures++;
      return;
   }
   /* unturned: y up is the top */
   CHECK(draw_up(&vs, &ps, VK_FRONT_FACE_CLOCKWISE, VK_CULL_MODE_NONE) == 3);
   /* counter-clockwise on the target: a front face where Vulkan's front is
    * counter-clockwise (as under Cemu's flipped viewport), a back one where
    * it is clockwise */
   CHECK(draw_up(&vs, &ps, VK_FRONT_FACE_COUNTER_CLOCKWISE, VK_CULL_MODE_BACK_BIT) == 3);
   CHECK(draw_up(&vs, &ps, VK_FRONT_FACE_COUNTER_CLOCKWISE, VK_CULL_MODE_FRONT_BIT) == 2);
   CHECK(draw_up(&vs, &ps, VK_FRONT_FACE_CLOCKWISE, VK_CULL_MODE_BACK_BIT) == 2);
   CHECK(draw_up(&vs, &ps, VK_FRONT_FACE_CLOCKWISE, VK_CULL_MODE_FRONT_BIT) == 3);
   printf("d3d11: y up drawn at the top, the front face as culling finds it\n");
   d3d11_shader_free(&vs);
   d3d11_shader_free(&ps);
}

/* ------------------------------------------------------------------ */
/* Host formats                                                        */
/* ------------------------------------------------------------------ */

static void test_latte_formats(void)
{
   /* what Direct3D can have; the 4-bit and 5-5-5-1 layouts it never does */
   static const uint32_t can[] = { LATTE_CAP_D24_UNORM_S8_UINT, LATTE_CAP_R5G6B5_UNORM_PACK,
      LATTE_CAP_A1R5G5B5_UNORM_PACK, LATTE_CAP_BC1, LATTE_CAP_BC2, LATTE_CAP_BC3, LATTE_CAP_BC4, LATTE_CAP_BC5 };
   const uint32_t caps = d3d11_format_caps(s_d);
   uint32_t all = 0, set, f;
   unsigned i, chosen = 0, missing = 0, made = 0, refused = 0;
   unsigned char tried[256];
   int depth;
   for (i = 0; i < sizeof(can) / sizeof(can[0]); i++)
      all |= can[i];
   printf("d3d11: capabilities %#x of %#x\n", (unsigned)caps, (unsigned)all);
   CHECK((caps & ~all) == 0);
   /* a Direct3D 11.1 device has every one (WARP and DXVK do) */
   CHECK(caps == all);
   /* every subset: what is chosen has a DXGI format */
   for (set = 0; set < (1u << 8); set++)
   {
      uint32_t c = 0;
      for (i = 0; i < 8; i++)
         if (set & (1u << i))
            c |= can[i];
      for (depth = 0; depth < 2; depth++)
         for (f = 0; f < 0x1000; f++)
         {
            latte_format_choice ch;
            latte_format_choose(f, depth, c, &ch);
            if (ch.unsupported && !depth)
               continue;
            chosen++;
            if (d3d11_format_from_vk(ch.vk_format) == DXGI_FORMAT_UNKNOWN)
            {
               if (missing++ < 4)
                  printf("FAIL: caps %#x %s %#x: host format %u has no DXGI format\n", (unsigned)c,
                        depth ? "depth" : "colour", (unsigned)f, (unsigned)ch.vk_format);
            }
         }
   }
   CHECK(missing == 0);
   /* under the device's own: each host format made */
   memset(tried, 0, sizeof(tried));
   for (depth = 0; depth < 2; depth++)
      for (f = 0; f < 0x1000; f++)
      {
         latte_format_choice ch;
         d3d11_texture t;
         DXGI_FORMAT x;
         latte_format_choose(f, depth, caps, &ch);
         if ((ch.unsupported && !depth) || ch.vk_format >= 256 || tried[ch.vk_format])
            continue;
         tried[ch.vk_format] = 1;
         x = d3d11_format_from_vk(ch.vk_format);
         if (x != DXGI_FORMAT_UNKNOWN && d3d11_texture_make(s_d, &t, D3D11_DIM_2D, x, 8, 8, 1, 1, 1))
         {
            made++;
            CHECK(d3d11_format_is_depth(x) == (depth != 0));
            d3d11_texture_free(&t);
         }
         else
         {
            refused++;
            printf("FAIL: host format %u (DXGI %d) not made\n", (unsigned)ch.vk_format, (int)x);
         }
      }
   printf("d3d11: %u choices with a DXGI format, %u host formats made, %u refused\n", chosen, made, refused);
   CHECK(refused == 0 && made > 30);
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
      test_state_objects();
      test_vertex_formats();
      test_up_and_winding();
      test_latte_formats();
      d3d11_device_free(s_d);
   }
   ID3D11DeviceContext_Release(s_ctx);
   ID3D11Device_Release(s_dev);
   printf(s_failures ? "d3d11_device_test: %d failure(s)\n" : "d3d11_device_test: all passed\n", s_failures);
   return s_failures ? 1 : 0;
}
