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
 *    clip space's y up (Cemu's, OpenGL's) drawn at the top unturned;
 *  - the vertex and instance ids a draw's points read as the decompiler's
 *    Direct3D dialect reads them (D3D_UNIFORM_IDS) with uf_drawBase as the
 *    renderers fill it (d3d_uniform_draw_base): Vulkan's, counted from the
 *    draw's first vertex or base vertex and first instance, indexed or not;
 *    through a geometry stage, each point's primitive id (vPrim) its own;
 *  - a compared lookup at a level made of fetches (_cmpL2, _cmpL2A) as
 *    Direct3D compares at the level: every comparison, filter, mip filter
 *    and wrap, and with texel offsets, of a 2D and of an array's layer;
 *    signed remainders and quotients of negative dividends as C's;
 *  - the host formats (latte_format.c) under the device's capabilities
 *    (d3d11_format_caps): every surface format's choice has a DXGI format,
 *    under every capability Direct3D can have or lack, and is made;
 *  - copies (d3d11_copy.c): a region's texels bit for bit between every two
 *    formats of Cemu's of one size, each way, at offsets; a compressed
 *    format's blocks to the integer format of their size and back; the
 *    surface copy's depth to colour and colour to depth; depth targets
 *    written from memory, stencil too, read back; reads, made ready
 *    without waiting, from staging textures the pool reuses;
 *  - the frontend (d3d11_present.c, d3d11_present_test.c);
 *  - what a draw binds (d3d11_bind.c, d3d11_bind_test.c).
 * C89. */

#define COBJMACROS
#include <windows.h>
#include <initguid.h>
#include <d3d11.h>
#include <d3d11_1.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

#include "Cafe/HW/Latte/Renderer/D3D11/d3d11_device.h"
#include "Cafe/HW/Latte/Renderer/D3D11/d3d11_state.h"
#include "Cafe/HW/Latte/Renderer/latte_format.h"
#include "Cafe/HW/Latte/Renderer/D3D11/d3d11_copy.h"
#include "Cafe/HW/Latte/Renderer/d3d_uniforms.h"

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
      CHECK(dxgi_format_from_vk(none[i]) == DXGI_FORMAT_UNKNOWN);
   for (i = 0; i < sizeof(vk) / sizeof(vk[0]); i++)
   {
      const DXGI_FORMAT f = dxgi_format_from_vk(vk[i]);
      const unsigned side = dxgi_format_block_side(f), bytes = dxgi_format_block_bytes(f);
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

/* Shaders made on compile threads, each in its own scratch, as the
 * renderer makes them: every one made, every id its own, and once a
 * thread's scratch is warm no compile grows it */
#define SHADER_THREADS 2
#define SHADERS_PER_THREAD 24
struct shader_job
{
   uint32_t ids[SHADERS_PER_THREAD];
   int made;
   unsigned grown_warm, grown_after;
};

static DWORD WINAPI shader_thread(LPVOID p)
{
   struct shader_job *job = (struct shader_job *)p;
   d3d11_shader_scratch sc;
   char err[256];
   int i;
   memset(&sc, 0, sizeof(sc));
   for (i = 0; i < SHADERS_PER_THREAD; i++)
   {
      d3d11_shader s;
      const bool vs = (i & 1) == 0;
      if (d3d11_shader_make_in(s_d, &s, vs ? D3D11_STAGE_VERTEX : D3D11_STAGE_PIXEL, vs,
            vs ? s_vs : s_ps, vs ? sizeof(s_vs) - 1 : sizeof(s_ps) - 1, &sc, err, sizeof(err)))
      {
         job->ids[i] = s.id;
         job->made++;
      }
      d3d11_shader_free(&s);
      if (i == 1)
         job->grown_warm = sc.grown;
   }
   job->grown_after = sc.grown;
   d3d11_shader_scratch_free(&sc);
   return 0;
}

static void test_shaders_threaded(void)
{
   struct shader_job jobs[SHADER_THREADS];
   HANDLE threads[SHADER_THREADS];
   int t, i, u, v, dup = 0;
   memset(jobs, 0, sizeof(jobs));
   for (t = 0; t < SHADER_THREADS; t++)
      threads[t] = CreateThread(NULL, 0, shader_thread, &jobs[t], 0, NULL);
   for (t = 0; t < SHADER_THREADS; t++)
   {
      CHECK(threads[t] != NULL);
      if (!threads[t])
         return;
   }
   WaitForMultipleObjects(SHADER_THREADS, threads, TRUE, INFINITE);
   for (t = 0; t < SHADER_THREADS; t++)
   {
      CloseHandle(threads[t]);
      CHECK(jobs[t].made == SHADERS_PER_THREAD);
      /* warm after a vertex and a pixel shader: nothing grown since */
      CHECK(jobs[t].grown_warm > 0 && jobs[t].grown_after == jobs[t].grown_warm);
   }
   for (t = 0; t < SHADER_THREADS; t++)
      for (i = 0; i < SHADERS_PER_THREAD; i++)
         for (u = t; u < SHADER_THREADS; u++)
            for (v = u == t ? i + 1 : 0; v < SHADERS_PER_THREAD; v++)
               dup += jobs[t].ids[i] == jobs[u].ids[v];
   CHECK(dup == 0);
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

/* A point per vertex at the pixel of its ids, across and down, of their
 * values: the ids as the decompiler's Direct3D dialect reads them */
static const char s_vs_ids[] =
   "#version 450\n"
   "layout(location = 0) in vec2 pos;\n"
   "layout(location = 0) out vec4 v_colour;\n"
   "layout(binding = 0, std140) uniform Vars { ivec2 uf_drawBase; };\n"
   D3D_UNIFORM_IDS
   "void main()\n"
   "{\n"
   "   gl_Position = vec4((float(gl_VertexID) + 0.5) / 4.0 - 1.0 + pos.x,\n"
   "      1.0 - (float(gl_InstanceID) + 0.5) / 4.0 + pos.y, 0.5, 1.0);\n"
   "   v_colour = vec4(float(gl_VertexID) / 255.0, float(gl_InstanceID) / 255.0, 1.0, 1.0);\n"
   "}\n";

/* Each point passed on, of its primitive's id across */
static const char s_gs_prim[] =
   "#version 450\n"
   "layout(points) in;\n"
   "layout(points, max_vertices = 1) out;\n"
   "layout(location = 0) in vec4 v_in[];\n"
   "layout(location = 0) out vec4 v_out;\n"
   "void main()\n"
   "{\n"
   "   gl_Position = gl_in[0].gl_Position;\n"
   "   v_out = vec4(float(gl_PrimitiveIDIn) / 255.0, v_in[0].yzw);\n"
   "   EmitVertex();\n"
   "   EndPrimitive();\n"
   "}\n";

/* @instances of the points of @count vertices from @first_vertex (indexed:
 * of @count indices from @index over base vertex @first_vertex) and from
 * @first_instance, uf_drawBase filled for them, through @gs if not NULL:
 * every pixel the ids Vulkan's would be put on of their values (with @gs:
 * across, its primitive's id), none other drawn */
static int ids_drawn(const d3d11_shader *vs, const d3d11_shader *gs, const d3d11_shader *ps, const uint16_t *index,
      uint32_t count, uint32_t instances, uint32_t first_vertex, uint32_t first_instance)
{
   static const float zero[32] = { 0.f };
   static const float black[4] = { 0.f, 0.f, 0.f, 0.f };
   unsigned char px[8 * 8 * 4], want[8 * 8 * 4];
   D3D11_INPUT_ELEMENT_DESC el;
   ID3D11Buffer *vb = NULL, *cb = NULL, *ib = NULL;
   uint32_t vb_off = 0, cb_off = 0, ib_off = 0, v, i;
   UINT stride = 8, first, num = 16;
   ID3D11DeviceContext1 *c = d3d11_device_context(s_d);
   d3d11_texture rt;
   ID3D11RenderTargetView *rtv;
   D3D11_VIEWPORT vp;
   D3D11_RECT r;
   D3D11_RASTERIZER_DESC rd;
   int32_t base[4];
   int ok = 1;
   memset(want, 0, sizeof(want));
   for (i = 0; i < instances; i++)
      for (v = 0; v < count; v++)
      {
         const uint32_t x = (index ? index[v] : v) + first_vertex, y = i + first_instance;
         want[y * 32 + x * 4] = (unsigned char)(gs ? v : x);
         want[y * 32 + x * 4 + 1] = (unsigned char)y;
         want[y * 32 + x * 4 + 2] = 255;
         want[y * 32 + x * 4 + 3] = 255;
      }
   memset(&el, 0, sizeof(el));
   el.SemanticName = "TEXCOORD";
   el.Format = DXGI_FORMAT_R32G32_FLOAT;
   memset(base, 0, sizeof(base));
   d3d_uniform_draw_base(base, first_vertex, first_instance);
   if (!d3d11_texture_make(s_d, &rt, D3D11_DIM_2D, DXGI_FORMAT_R8G8B8A8_UNORM, 8, 8, 1, 1, 1))
      return 0;
   rtv = d3d11_texture_rtv(s_d, &rt, 0, 0, 1);
   ID3D11DeviceContext1_ClearRenderTargetView(c, rtv, black);
   if (!d3d11_ring_write(s_d, D3D11_RING_GEOMETRY, zero, sizeof(zero), 4, &vb, &vb_off)
         || !d3d11_ring_write(s_d, D3D11_RING_CONSTANTS, base, sizeof(base), 256, &cb, &cb_off)
         || (index && !d3d11_ring_write(s_d, D3D11_RING_GEOMETRY, index, count * sizeof(*index), 4, &ib, &ib_off)))
   {
      d3d11_texture_free(&rt);
      return 0;
   }
   first = cb_off / 16;
   ID3D11DeviceContext1_IASetInputLayout(c, d3d11_input_layout(s_d, vs, &el, 1));
   ID3D11DeviceContext1_IASetPrimitiveTopology(c, D3D11_PRIMITIVE_TOPOLOGY_POINTLIST);
   ID3D11DeviceContext1_IASetVertexBuffers(c, 0, 1, &vb, &stride, &vb_off);
   ID3D11DeviceContext1_VSSetShader(c, (ID3D11VertexShader *)vs->shader, NULL, 0);
   ID3D11DeviceContext1_GSSetShader(c, gs ? (ID3D11GeometryShader *)gs->shader : NULL, NULL, 0);
   ID3D11DeviceContext1_PSSetShader(c, (ID3D11PixelShader *)ps->shader, NULL, 0);
   ID3D11DeviceContext1_VSSetConstantBuffers1(c, 0, 1, &cb, &first, &num);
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
   r.left = r.top = 0;
   r.right = r.bottom = 8;
   ID3D11DeviceContext1_RSSetScissorRects(c, 1, &r);
   ID3D11DeviceContext1_OMSetRenderTargets(c, 1, &rtv, NULL);
   if (index)
   {
      ID3D11DeviceContext1_IASetIndexBuffer(c, ib, DXGI_FORMAT_R16_UINT, ib_off);
      ID3D11DeviceContext1_DrawIndexedInstanced(c, count, instances, 0, (INT)first_vertex, first_instance);
   }
   else
      ID3D11DeviceContext1_DrawInstanced(c, count, instances, first_vertex, first_instance);
   ID3D11DeviceContext1_OMSetRenderTargets(c, 0, NULL, NULL);
   ID3D11DeviceContext1_GSSetShader(c, NULL, NULL, 0);
   if (!read_back(&rt, 8, 8, 32, 8, px))
      ok = 0;
   for (i = 0; ok && i < sizeof(px); i += 4)
      if (memcmp(px + i, want + i, 4))
      {
         printf("d3d11: ids: pixel %u, %u is %u %u %u, not %u %u %u\n", (i / 4) % 8, i / 32,
               px[i], px[i + 1], px[i + 2], want[i], want[i + 1], want[i + 2]);
         ok = 0;
      }
   d3d11_texture_free(&rt);
   return ok;
}

static void test_draw_base(void)
{
   static const uint16_t indices[2] = { 2, 0 };
   d3d11_shader vs, ps;
   char err[256];
   if (!d3d11_shader_make(s_d, &vs, D3D11_STAGE_VERTEX, false, s_vs_ids, sizeof(s_vs_ids) - 1, err, sizeof(err))
         || !d3d11_shader_make(s_d, &ps, D3D11_STAGE_PIXEL, false, s_ps, sizeof(s_ps) - 1, err, sizeof(err)))
   {
      printf("FAIL: rslc: %s\n", err);
      s_failures++;
      return;
   }
   CHECK(ids_drawn(&vs, NULL, &ps, NULL, 3, 2, 0, 0));
   CHECK(ids_drawn(&vs, NULL, &ps, NULL, 3, 2, 5, 3));
   CHECK(ids_drawn(&vs, NULL, &ps, indices, 2, 2, 3, 6));
   printf("d3d11: ids drawn from vertex 5 and instance 3, indexed from base vertex 3\n");
   {
      d3d11_shader gs;
      memset(&gs, 0, sizeof(gs));
      CHECK(d3d11_shader_make(s_d, &gs, D3D11_STAGE_GEOMETRY, false, s_gs_prim, sizeof(s_gs_prim) - 1, err, sizeof(err)));
      if (!gs.shader)
         printf("d3d11: the primitive id's geometry stage: %s\n", err);
      else
      {
         CHECK(ids_drawn(&vs, &gs, &ps, NULL, 5, 1, 2, 1));
         printf("d3d11: each point's primitive id read in a geometry stage\n");
         d3d11_shader_free(&gs);
      }
   }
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
            if (dxgi_format_from_vk(ch.vk_format) == DXGI_FORMAT_UNKNOWN)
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
         x = dxgi_format_from_vk(ch.vk_format);
         if (x != DXGI_FORMAT_UNKNOWN && d3d11_texture_make(s_d, &t, D3D11_DIM_2D, x, 8, 8, 1, 1, 1))
         {
            made++;
            CHECK(dxgi_format_is_depth(x) == (depth != 0));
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

/* ------------------------------------------------------------------ */
/* Copies and reads                                                    */
/* ------------------------------------------------------------------ */

static d3d11_copy *s_copy;
static uint32_t s_rng = 12345;
static uint32_t next_random(void)
{
   s_rng = s_rng * 1103515245u + 12345u;
   return (s_rng >> 8) ^ (s_rng << 15);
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
static bool read_rows(d3d11_texture *t, uint32_t slice, unsigned char *out, uint32_t bpr, uint32_t rows)
{
   d3d11_readback r;
   uint32_t pitch, y;
   const unsigned char *p;
   if (!d3d11_readback_start(s_copy, &r, t, 0, slice))
      return false;
   p = (const unsigned char *)d3d11_readback_data(s_copy, &r, &pitch, true);
   if (!p)
   {
      d3d11_readback_release(s_copy, &r);
      return false;
   }
   for (y = 0; y < rows; y++)
      memcpy(out + y * bpr, p + y * pitch, bpr);
   d3d11_readback_release(s_copy, &r);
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
         d3d11_texture ts, td;
         unsigned x, y;
         bool same;
         if (bytes != dxgi_format_block_bytes(fb))
            continue;
         CHECK(d3d11_copy_can(fa, fb));
         if (!d3d11_texture_make(s_d, &ts, D3D11_DIM_2D_ARRAY, fa, 8, 8, 2, 1, 1))
            continue;
         if (!d3d11_texture_make(s_d, &td, D3D11_DIM_2D_ARRAY, fb, 8, 8, 2, 1, 1))
         {
            d3d11_texture_free(&ts);
            continue;
         }
         random_texels(fa, src, 8 * 8 * bytes);
         random_texels(fb, dst, 8 * 8 * bytes);
         if (fb == DXGI_FORMAT_R11G11B10_FLOAT)
            no_f11_nans(src, 8 * 8 * bytes);
         d3d11_texture_upload(s_d, &ts, 0, 1, src, 8 * bytes, 0);
         d3d11_texture_upload(s_d, &td, 0, 1, dst, 8 * bytes, 0);
         /* 4 x 5 texels of slice 1 at (2, 1) to slice 1's (3, 2) */
         pairs++;
         drawn += dxgi_format_typeless(fa) == DXGI_FORMAT_UNKNOWN || dxgi_format_typeless(fa) != dxgi_format_typeless(fb);
         if (!d3d11_copy_texels(s_copy, &td, 0, 1, 3, 2, &ts, 0, 1, 2, 1, 4, 5) || !read_rows(&td, 1, got, 8 * bytes, 8))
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
         d3d11_texture_free(&ts);
         d3d11_texture_free(&td);
      }
   printf("d3d11: %u copies of texels between formats of one size (%u drawn across families), %u differing\n",
         pairs, drawn, bad);
   CHECK(pairs > 150 && drawn > 80);
}

/* A 3D texture's depth slice as a target and a source: 2D integer texels
 * into slice 2 of a 3D one of another family, and from it into a 2D one of
 * a third, through the draw each way */
static void test_copy_3d(void)
{
   d3d11_texture a, v, b;
   unsigned char in[8 * 8 * 4], got[8 * 8 * 4], other[8 * 8 * 4 * 4];
   bool ok = true;
   CHECK(d3d11_texture_make(s_d, &a, D3D11_DIM_2D, DXGI_FORMAT_R32_UINT, 8, 8, 1, 1, 1));
   CHECK(d3d11_texture_make(s_d, &v, D3D11_DIM_3D, DXGI_FORMAT_R8G8B8A8_UNORM, 8, 8, 4, 1, 1));
   CHECK(d3d11_texture_make(s_d, &b, D3D11_DIM_2D, DXGI_FORMAT_R16G16_FLOAT, 8, 8, 1, 1, 1));
   random_texels(DXGI_FORMAT_R32_UINT, in, sizeof(in));
   random_texels(DXGI_FORMAT_R8G8B8A8_UNORM, other, sizeof(other));
   d3d11_texture_upload(s_d, &a, 0, 0, in, 32, 0);
   /* the other slices hold something else, which must stay out */
   d3d11_texture_upload(s_d, &v, 0, 1, other, 32, 0);
   d3d11_texture_upload(s_d, &v, 0, 3, other + 256, 32, 0);
   ok &= d3d11_copy_texels(s_copy, &v, 0, 2, 0, 0, &a, 0, 0, 0, 0, 8, 8);
   ok &= d3d11_copy_texels(s_copy, &b, 0, 0, 0, 0, &v, 0, 2, 0, 0, 8, 8);
   ok &= read_rows(&b, 0, got, 32, 8);
   if (!ok || memcmp(got, in, sizeof(in)))
   {
      printf("FAIL: texels through a 3D texture's slice changed\n");
      s_failures++;
   }
   else
      printf("d3d11: texels copied into a 3D texture's slice and out of it, across families\n");
   d3d11_texture_free(&a);
   d3d11_texture_free(&v);
   d3d11_texture_free(&b);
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
      d3d11_texture tb, tp, tb2;
      CHECK(d3d11_copy_can(pairs[i].bc, pairs[i].plain) && d3d11_copy_can(pairs[i].plain, pairs[i].bc));
      if (!d3d11_texture_make(s_d, &tb, D3D11_DIM_2D, pairs[i].bc, 16, 16, 1, 1, 1))
         continue;
      d3d11_texture_make(s_d, &tp, D3D11_DIM_2D, pairs[i].plain, 4, 4, 1, 1, 1);
      d3d11_texture_make(s_d, &tb2, D3D11_DIM_2D, pairs[i].bc, 16, 16, 1, 1, 1);
      random_texels(pairs[i].bc, blocks, 4 * 4 * bytes);
      d3d11_texture_upload(s_d, &tb, 0, 0, blocks, 4 * bytes, 0);
      /* 16 x 16 texels: 4 x 4 blocks, each one texel of the other */
      CHECK(d3d11_copy_texels(s_copy, &tp, 0, 0, 0, 0, &tb, 0, 0, 0, 0, 16, 16));
      CHECK(d3d11_copy_texels(s_copy, &tb2, 0, 0, 0, 0, &tp, 0, 0, 0, 0, 4, 4));
      if (read_rows(&tp, 0, got, 4 * bytes, 4) && read_rows(&tb2, 0, back, 4 * bytes, 4))
      {
         made++;
         if (memcmp(got, blocks, 4 * 4 * bytes) || memcmp(back, blocks, 4 * 4 * bytes))
         {
            printf("FAIL: blocks of %d through %d changed\n", (int)pairs[i].bc, (int)pairs[i].plain);
            s_failures++;
         }
      }
      d3d11_texture_free(&tb);
      d3d11_texture_free(&tp);
      d3d11_texture_free(&tb2);
   }
   printf("d3d11: %u compressed formats copied to the integer format of their blocks and back\n", made);
   CHECK(made == sizeof(pairs) / sizeof(pairs[0]));
   CHECK(!d3d11_copy_can(DXGI_FORMAT_BC1_UNORM, DXGI_FORMAT_R8G8B8A8_UNORM));
   CHECK(!d3d11_copy_can(DXGI_FORMAT_BC1_UNORM, DXGI_FORMAT_R32G32B32A32_UINT));
}

/* The frontend's picture: a region of a texture scaled into another at a
 * place, the rest of it left as it was; point filtered, each texel a block,
 * linear at the same size the texels themselves */
static void test_copy_blit(void)
{
   d3d11_texture src, dst;
   uint32_t in[8 * 4], out[16 * 16];
   static const float black[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
   unsigned x, y, wrong = 0;
   if (!d3d11_texture_make(s_d, &src, D3D11_DIM_2D, DXGI_FORMAT_R8G8B8A8_UNORM, 8, 4, 1, 1, 1))
   {
      CHECK(0);
      return;
   }
   d3d11_texture_make(s_d, &dst, D3D11_DIM_2D, DXGI_FORMAT_R8G8B8A8_UNORM, 16, 16, 1, 1, 1);
   /* the left half the region, the right half outside it */
   for (y = 0; y < 4; y++)
      for (x = 0; x < 8; x++)
         in[y * 8 + x] = x < 4 ? (0xFF000000u | (y << 20) | (x << 4) | 0x0F) : 0xFF00FF00u;
   d3d11_texture_upload(s_d, &src, 0, 0, in, 8 * 4, 8 * 4 * 4);
   d3d11_texture_clear_color(s_d, &dst, 0, 0, black);
   CHECK(d3d11_copy_blit(s_copy, &dst, 4, 2, 8, 8, &src, 4, 4, false));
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
   CHECK(d3d11_copy_blit(s_copy, &dst, 0, 0, 4, 4, &src, 4, 4, true));
   CHECK(read_rows(&dst, 0, (unsigned char *)out, 16 * 4, 16));
   for (y = 0, wrong = 0; y < 4; y++)
      for (x = 0; x < 4; x++)
         wrong += out[y * 16 + x] != in[y * 8 + x];
   CHECK(wrong == 0);
   CHECK(!d3d11_copy_blit(s_copy, &dst, 0, 0, 0, 4, &src, 4, 4, true));
   /* from a source still bound as the render target, as the frame the
    * title drew is when it is presented: its texels, not the zeros of a view
    * the runtime unbound */
   {
      ID3D11RenderTargetView *rtv = d3d11_texture_rtv(s_d, &src, 0, 0, 1);
      ID3D11DeviceContext1_OMSetRenderTargets(d3d11_device_context(s_d), 1, &rtv, NULL);
      d3d11_device_forget_bindings(s_d);
   }
   d3d11_texture_clear_color(s_d, &dst, 0, 0, black);
   CHECK(d3d11_copy_blit(s_copy, &dst, 0, 0, 4, 4, &src, 4, 4, false));
   CHECK(read_rows(&dst, 0, (unsigned char *)out, 16 * 4, 16));
   for (y = 0, wrong = 0; y < 4; y++)
      for (x = 0; x < 4; x++)
         wrong += out[y * 16 + x] != in[y * 8 + x];
   CHECK(wrong == 0);
   printf("d3d11: a region blitted scaled into place, point and linear, from a bound target too\n");
   d3d11_texture_free(&src);
   d3d11_texture_free(&dst);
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
      d3d11_texture td, tc, tr;
      float in[8 * 8], out[8 * 8];
      uint16_t in16[8 * 8], out16[8 * 8];
      const bool unorm16 = kinds[i].colour == DXGI_FORMAT_R16_UNORM;
      const float cleared = 0.3125f;
      float want;
      bool ok = true;
      if (!d3d11_texture_make(s_d, &td, D3D11_DIM_2D, kinds[i].depth, 8, 8, 1, 1, 1))
         continue;
      d3d11_texture_make(s_d, &tc, D3D11_DIM_2D, kinds[i].colour, 8, 8, 1, 1, 1);
      d3d11_texture_make(s_d, &tr, D3D11_DIM_2D, kinds[i].colour, 8, 8, 1, 1, 1);
      /* a cleared depth into colour's red */
      d3d11_texture_clear_depth(s_d, &td, 0, 0, true, true, cleared, 0x5A);
      CHECK(d3d11_copy_surface(s_copy, &tc, 0, 0, &td, 0, 0, 8, 8));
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
      d3d11_texture_upload(s_d, &tc, 0, 0, unorm16 ? (const void *)in16 : (const void *)in, unorm16 ? 16 : 32, 0);
      CHECK(d3d11_copy_surface(s_copy, &td, 0, 0, &tc, 0, 0, 8, 8));
      CHECK(d3d11_copy_surface(s_copy, &tr, 0, 0, &td, 0, 0, 8, 8));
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
      d3d11_texture_free(&td);
      d3d11_texture_free(&tc);
      d3d11_texture_free(&tr);
   }
   printf("d3d11: %u depth formats copied to colour and back as the surface copy does\n", done);
   CHECK(done == sizeof(kinds) / sizeof(kinds[0]));
}

/* Depth targets written from memory, as the core decodes their texels:
 * each format's layers read back as they went in (the bits it keeps,
 * stencil too), through textures kept for the format and size */
static void test_depth_uploads(void)
{
   static const struct { DXGI_FORMAT f; uint32_t texel, check; uint32_t keep; } kinds[] = {
      { DXGI_FORMAT_R16_TYPELESS, 2, 2, 0xFFFFu },
      { DXGI_FORMAT_R32_TYPELESS, 4, 4, 0xFFFFFFFFu },
      { DXGI_FORMAT_R24G8_TYPELESS, 4, 4, 0xFFFFFFFFu },
      { DXGI_FORMAT_R32G8X24_TYPELESS, 8, 5, 0xFFFFFFFFu } };
   static unsigned char in[16 * 8 * 8], got[16 * 8 * 8];
   unsigned i, done = 0;
   for (i = 0; i < sizeof(kinds) / sizeof(kinds[0]); i++)
   {
      d3d11_texture t;
      uint32_t layer, x;
      bool ok = true;
      if (!d3d11_texture_make(s_d, &t, D3D11_DIM_2D_ARRAY, kinds[i].f, 16, 8, 2, 2, 1))
      {
         printf("FAIL: depth format %d not made\n", (int)kinds[i].f);
         s_failures++;
         continue;
      }
      for (layer = 0; layer < 2; layer++)
      {
         for (x = 0; x < sizeof(in); x++)
            in[x] = (unsigned char)next_random();
         /* (floats in [0, 1]) */
         if (kinds[i].f == DXGI_FORMAT_R32_TYPELESS || kinds[i].f == DXGI_FORMAT_R32G8X24_TYPELESS)
            for (x = 0; x < 16 * 8; x++)
            {
               const float v = (float)(next_random() % 1000001) / 1000000.0f;
               memcpy(in + x * kinds[i].texel, &v, 4);
            }
         d3d11_texture_upload(s_d, &t, 0, layer, in, 16 * kinds[i].texel, 16 * 8 * kinds[i].texel);
         /* the next mip too, through a texture of its size */
         d3d11_texture_upload(s_d, &t, 1, layer, in, 8 * kinds[i].texel, 8 * 4 * kinds[i].texel);
         memset(got, 0xCD, sizeof(got));
         ok &= read_rows(&t, layer, got, 16 * kinds[i].texel, 8);
         for (x = 0; x < 16 * 8 && ok; x++)
         {
            /* (D24's depth within a step: a runtime may hold it as a float) */
            const bool d24 = kinds[i].f == DXGI_FORMAT_R24G8_TYPELESS;
            uint32_t a = 0, b = 0, da, db;
            memcpy(&a, in + x * kinds[i].texel, kinds[i].check < 4 ? kinds[i].check : 4);
            memcpy(&b, got + x * kinds[i].texel, kinds[i].check < 4 ? kinds[i].check : 4);
            da = a & 0xFFFFFFu;
            db = b & 0xFFFFFFu;
            if ((d24 ? (a >> 24) != (b >> 24) || (da > db ? da - db : db - da) > 1 : (a & kinds[i].keep) != (b & kinds[i].keep))
                  || (kinds[i].check == 5 && in[x * 8 + 4] != got[x * 8 + 4]))
            {
               printf("FAIL: depth format %d layer %u texel %u: %08x, read %08x\n", (int)kinds[i].f, layer, x,
                     (unsigned)a, (unsigned)b);
               ok = false;
            }
         }
      }
      if (!ok)
         s_failures++;
      d3d11_texture_free(&t);
      done++;
   }
   {
      /* one format and size uploaded over and over: one texture for it */
      d3d11_texture t;
      uint32_t made, k;
      CHECK(d3d11_texture_make(s_d, &t, D3D11_DIM_2D, DXGI_FORMAT_R32_TYPELESS, 16, 8, 1, 1, 1));
      memset(in, 0, sizeof(in));
      d3d11_texture_upload(s_d, &t, 0, 0, in, 64, 64 * 8);
      made = d3d11_device_depth_stages_made(s_d);
      for (k = 0; k < 10; k++)
         d3d11_texture_upload(s_d, &t, 0, 0, in, 64, 64 * 8);
      CHECK(d3d11_device_depth_stages_made(s_d) == made);
      d3d11_texture_free(&t);
   }
   printf("d3d11: %u depth formats written from memory and read back\n", done);
   CHECK(done == sizeof(kinds) / sizeof(kinds[0]));
}

static void test_readback_pool(void)
{
   d3d11_texture t, t2;
   d3d11_readback r;
   d3d11_readback many[9];
   unsigned char in[16 * 4 * 4], got[16 * 4 * 4];
   uint32_t made, pitch, i;
   const void *p;
   bool unready = false;
   CHECK(d3d11_texture_make(s_d, &t, D3D11_DIM_2D_ARRAY, DXGI_FORMAT_R8G8B8A8_UNORM, 16, 4, 3, 1, 1));
   random_texels(DXGI_FORMAT_R8G8B8A8_UNORM, in, sizeof(in));
   d3d11_texture_upload(s_d, &t, 0, 2, in, 64, 0);
   made = d3d11_copy_staging_made(s_copy);
   CHECK(d3d11_texture_make(s_d, &t2, D3D11_DIM_2D, DXGI_FORMAT_R16_FLOAT, 8, 8, 1, 1, 1));
   for (i = 0; i < 20; i++)
   {
      /* every other read another format and size: each kept in its own */
      if (i & 1)
      {
         CHECK(d3d11_readback_start(s_copy, &r, &t2, 0, 0));
         CHECK(d3d11_readback_data(s_copy, &r, &pitch, true) != NULL);
         d3d11_readback_release(s_copy, &r);
         continue;
      }
      CHECK(d3d11_readback_start(s_copy, &r, &t, 0, 2));
      /* asked at once, and nothing waits for it */
      p = d3d11_readback_data(s_copy, &r, &pitch, false);
      unready |= p == NULL;
      if (!p)
         p = d3d11_readback_data(s_copy, &r, &pitch, true);
      CHECK(p != NULL && pitch >= 64 && d3d11_readback_ready(s_copy, &r));
      if (p)
      {
         uint32_t y;
         for (y = 0; y < 4; y++)
            memcpy(got + y * 64, (const unsigned char *)p + y * pitch, 64);
         CHECK(memcmp(got, in, sizeof(in)) == 0);
      }
      d3d11_readback_release(s_copy, &r);
   }
   /* one staging texture for each format and size read, however often */
   CHECK(d3d11_copy_staging_made(s_copy) - made <= 2);
   /* eight at once, the ninth refused until one is given back */
   for (i = 0; i < 8; i++)
      CHECK(d3d11_readback_start(s_copy, &many[i], &t, 0, i % 3));
   CHECK(!d3d11_readback_start(s_copy, &many[8], &t, 0, 0));
   d3d11_readback_release(s_copy, &many[3]);
   CHECK(d3d11_readback_start(s_copy, &many[8], &t, 0, 0));
   for (i = 0; i < 9; i++)
      if (i != 3)
         d3d11_readback_release(s_copy, &many[i]);
   printf("d3d11: reads from %u staging textures, %s\n", (unsigned)(d3d11_copy_staging_made(s_copy) - made),
         unready ? "asked after before the GPU had made them" : "each made by the time it was asked after");
   d3d11_texture_free(&t);
   d3d11_texture_free(&t2);
}

static void test_copies(void)
{
   char err[512];
   s_copy = d3d11_copy_new(s_d, err, sizeof(err));
   if (!s_copy)
   {
      printf("FAIL: d3d11_copy_new: %s\n", err);
      s_failures++;
      return;
   }
   test_copy_texels();
   test_copy_3d();
   test_copy_blocks();
   test_copy_surface();
   test_depth_uploads();
   test_copy_blit();
   test_readback_pool();
   d3d11_copy_free(s_copy);
   s_copy = NULL;
}

/* A compared lookup at a level made of fetches (_cmpL2 of
 * d3d_uniform_compare_level_source, uf_tex<N>Swizzle as d3d_uniform_swizzle
 * fills it from a Latte sampler) against Direct3D's own comparison at level
 * zero of a view of the level alone, filtered as Vulkan would pick
 * (magnifying at a level of zero or less): every comparison, filter, mip
 * filter and wrap, levels between two mixed */
static const char s_vs_cover[] =
   "#version 450\n"
   "void main()\n"
   "{\n"
   "   gl_Position = vec4(gl_VertexIndex == 1 ? 3.0 : -1.0, gl_VertexIndex == 2 ? 3.0 : -1.0, 0.5, 1.0);\n"
   "}\n";
static const char s_ps_cmp_ref[] =
   "#version 450\n"
   "layout(binding = 0) uniform sampler2DShadow t;\n"
   "layout(binding = 0, std140) uniform V { vec4 p; uvec4 q; };\n"
   "layout(location = 0) out vec4 o;\n"
   "void main()\n"
   "{\n"
   "   o = vec4(textureLod(t, p.xyz, 0.0));\n"
   "}\n";

#define CMP_SIZE 8
#define CMP_LEVELS 4

/* one draw of @ps into a 1 x 1 float target, @srv and @smp bound, the
 * constants @p and @w: the value drawn, -1 on failure */
static float cmp_draw(const d3d11_shader *vs, const d3d11_shader *ps, ID3D11ShaderResourceView *srv, ID3D11SamplerState *smp,
      const float p[4], uint32_t w, int ox, int oy)
{
   static const float clear[4] = { -1.f, -1.f, -1.f, -1.f };
   ID3D11DeviceContext1 *c = d3d11_device_context(s_d);
   d3d11_texture rt;
   ID3D11RenderTargetView *rtv;
   ID3D11Buffer *cb = NULL;
   uint32_t cb_off = 0, cbuf[8];
   UINT first, num = 16;
   D3D11_VIEWPORT vp;
   D3D11_RASTERIZER_DESC rd;
   D3D11_RECT r;
   float out = -1.f;
   memcpy(cbuf, p, 16);
   cbuf[4] = w;
   cbuf[5] = (uint32_t)ox;
   cbuf[6] = (uint32_t)oy;
   cbuf[7] = 0;
   if (!d3d11_texture_make(s_d, &rt, D3D11_DIM_2D, DXGI_FORMAT_R32_FLOAT, 1, 1, 1, 1, 1))
      return -1.f;
   rtv = d3d11_texture_rtv(s_d, &rt, 0, 0, 1);
   if (!rtv || !d3d11_ring_write(s_d, D3D11_RING_CONSTANTS, cbuf, sizeof(cbuf), 256, &cb, &cb_off))
   {
      d3d11_texture_free(&rt);
      return -1.f;
   }
   first = cb_off / 16;
   ID3D11DeviceContext1_ClearRenderTargetView(c, rtv, clear);
   ID3D11DeviceContext1_IASetInputLayout(c, NULL);
   ID3D11DeviceContext1_IASetPrimitiveTopology(c, D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
   ID3D11DeviceContext1_VSSetShader(c, (ID3D11VertexShader *)vs->shader, NULL, 0);
   ID3D11DeviceContext1_GSSetShader(c, NULL, NULL, 0);
   ID3D11DeviceContext1_PSSetShader(c, (ID3D11PixelShader *)ps->shader, NULL, 0);
   ID3D11DeviceContext1_PSSetConstantBuffers1(c, 0, 1, &cb, &first, &num);
   ID3D11DeviceContext1_PSSetShaderResources(c, 0, 1, &srv);
   ID3D11DeviceContext1_PSSetSamplers(c, 0, 1, &smp);
   memset(&rd, 0, sizeof(rd));
   rd.FillMode = D3D11_FILL_SOLID;
   rd.CullMode = D3D11_CULL_NONE;
   rd.DepthClipEnable = TRUE;
   ID3D11DeviceContext1_RSSetState(c, d3d11_raster(s_d, &rd));
   vp.TopLeftX = vp.TopLeftY = 0.f;
   vp.Width = vp.Height = 1.f;
   vp.MinDepth = 0.f;
   vp.MaxDepth = 1.f;
   ID3D11DeviceContext1_RSSetViewports(c, 1, &vp);
   r.left = r.top = 0;
   r.right = r.bottom = 1;
   ID3D11DeviceContext1_RSSetScissorRects(c, 1, &r);
   ID3D11DeviceContext1_OMSetRenderTargets(c, 1, &rtv, NULL);
   ID3D11DeviceContext1_Draw(c, 3, 0);
   ID3D11DeviceContext1_OMSetRenderTargets(c, 0, NULL, NULL);
   {
      ID3D11ShaderResourceView *none = NULL;
      ID3D11DeviceContext1_PSSetShaderResources(c, 0, 1, &none);
   }
   {
      unsigned char px[4];
      if (read_back(&rt, 1, 1, 4, 1, px))
         memcpy(&out, px, 4);
   }
   d3d11_texture_free(&rt);
   return out;
}

static ID3D11SamplerState *cmp_sampler(unsigned func, int linear, unsigned clamp, int white)
{
   static const D3D11_TEXTURE_ADDRESS_MODE modes[8] = {
      D3D11_TEXTURE_ADDRESS_WRAP, D3D11_TEXTURE_ADDRESS_MIRROR, D3D11_TEXTURE_ADDRESS_CLAMP,
      D3D11_TEXTURE_ADDRESS_MIRROR_ONCE, D3D11_TEXTURE_ADDRESS_CLAMP, D3D11_TEXTURE_ADDRESS_BORDER,
      D3D11_TEXTURE_ADDRESS_BORDER, D3D11_TEXTURE_ADDRESS_BORDER };
   D3D11_SAMPLER_DESC d;
   ID3D11SamplerState *smp = NULL;
   memset(&d, 0, sizeof(d));
   d.Filter = linear ? D3D11_FILTER_COMPARISON_MIN_MAG_LINEAR_MIP_POINT : D3D11_FILTER_COMPARISON_MIN_MAG_MIP_POINT;
   d.AddressU = d.AddressV = d.AddressW = modes[clamp & 7u];
   d.ComparisonFunc = (D3D11_COMPARISON_FUNC)(func + 1);
   d.BorderColor[0] = d.BorderColor[1] = d.BorderColor[2] = d.BorderColor[3] = white ? 1.f : 0.f;
   d.MaxLOD = D3D11_FLOAT32_MAX;
   if (FAILED(ID3D11Device_CreateSamplerState(s_dev, &d, &smp)))
      return NULL;
   return smp;
}

/* rslc's signed remainder of a negative dividend (the integer textures'
 * repeat wraps, _iwrap) as C's, truncating, drawn */
static void test_signed_remainder(const d3d11_shader *vs)
{
   static const char m[] =
      "#version 450\n"
      "layout(binding = 0, std140) uniform V { vec4 p; uvec4 q; };\n"
      "layout(location = 0) out vec4 o;\n"
      "void main()\n"
      "{\n"
      "   int i = int(p.x);\n"
      "   o = vec4(float(((i % 8) + 8) % 8 + 16 * (i % 8) + 256 * (i / 3)));\n"
      "}\n";
   d3d11_shader ps;
   char err[256];
   float p[4];
   int i, off = 0;
   err[0] = '\0';
   if (!d3d11_shader_make(s_d, &ps, D3D11_STAGE_PIXEL, false, m, sizeof(m) - 1, err, sizeof(err)))
   {
      printf("FAIL: signed remainder: rslc: %s\n", err);
      s_failures++;
      return;
   }
   for (i = -10; i <= 10; i++)
   {
      const int want = ((i % 8) + 8) % 8 + 16 * (i % 8) + 256 * (i / 3);
      float got;
      p[0] = (float)i;
      p[1] = p[2] = p[3] = 0.f;
      got = cmp_draw(vs, &ps, NULL, NULL, p, 0, 0, 0);
      if (got != (float)want && off++ < 4)
         printf("d3d11: %d %% 8 and / 3 drawn as %g, not %d\n", i, got, want);
   }
   CHECK(off == 0);
   d3d11_shader_free(&ps);
}

/* The level or two a compared lookup at @lod reads as Vulkan picks them
 * (mip filter @mf; NONE as Cemu makes it, its range 0 to 0.25), the
 * second's weight, and whether it minifies */
static void cmp_levels(unsigned mf, float lod, unsigned *d0, unsigned *d1, float *frac, int *minifies)
{
   const float lv = mf == 0 ? (lod < 0.f ? 0.f : lod > 0.25f ? 0.25f : lod) : (lod < 0.f ? 0.f : lod);
   *minifies = lv > 0.f;
   *frac = 0.f;
   if (mf == 0)
      *d0 = *d1 = 0;
   else if (mf == 1)
   {
      *d0 = lv <= 0.5f ? 0u : (unsigned)ceil(lv + 0.5f) - 1u;
      if (*d0 > CMP_LEVELS - 1)
         *d0 = CMP_LEVELS - 1;
      *d1 = *d0;
   }
   else
   {
      *d0 = (unsigned)floor(lv);
      if (*d0 >= CMP_LEVELS - 1)
         *d0 = *d1 = CMP_LEVELS - 1;
      else
      {
         *d1 = *d0 + 1;
         *frac = lv - (float)*d0;
      }
   }
}

/* The same with texel offsets, of a 2D and of a 2D array's second layer
 * (_cmpL2A): Direct3D's own comparison with the offset at the level */
static void test_compare_offsets(const d3d11_shader *vs, d3d11_texture *tex2d, ID3D11SamplerState *plain)
{
   static const int offs[3][2] = { { 0, 0 }, { 1, -2 }, { -3, 2 } };
   static const float uvs[2][2] = { { 5.f / 32.f, 9.f / 32.f }, { -3.f / 32.f, 30.f / 32.f } };
   static const float lods[4] = { 0.f, 0.6f, 1.5f, 2.25f };
   static const unsigned funcs[2] = { 1, 6 };
   static const unsigned clamps[3] = { 0, 2, 6 };
   char src[8192];
   size_t n;
   d3d11_shader ps[2], ref[2][3];
   d3d11_texture arr;
   ID3D11ShaderResourceView *all[2], *level[2][CMP_LEVELS];
   char err[512];
   float texels[CMP_SIZE * CMP_SIZE * 2];
   unsigned kind, oi, l, x, y, z, fi, mf, ci, ui, li, checked = 0, off = 0;
   memset(ps, 0, sizeof(ps));
   memset(ref, 0, sizeof(ref));
   err[0] = '\0';
   for (kind = 0; kind < 2; kind++)
   {
      n = (size_t)sprintf(src, "#version 450\nlayout(binding = 0) uniform %s t_cmp;\n"
            "layout(binding = 0, std140) uniform V { vec4 p; uvec4 q; };\nlayout(location = 0) out vec4 o;\n",
            kind ? "sampler2DArray" : "sampler2D");
      n += d3d_uniform_compare_level_source(src + n, sizeof(src) - n - 160, kind ? D3D_COMPARE_LEVEL_2D_ARRAY : D3D_COMPARE_LEVEL_2D);
      n += (size_t)sprintf(src + n, kind
            ? "void main()\n{\n   o = vec4(_cmpL2A(t_cmp, vec4(p.xy, 1.0, p.z), p.w, ivec2(q.yz), q.x));\n}\n"
            : "void main()\n{\n   o = vec4(_cmpL2(t_cmp, p.xyz, p.w, ivec2(q.yz), q.x));\n}\n");
      if (!d3d11_shader_make(s_d, &ps[kind], D3D11_STAGE_PIXEL, false, src, n, err, sizeof(err)))
         break;
      for (oi = 0; oi < 3; oi++)
      {
         n = (size_t)sprintf(src, "#version 450\nlayout(binding = 0) uniform %s t;\n"
               "layout(binding = 0, std140) uniform V { vec4 p; uvec4 q; };\nlayout(location = 0) out vec4 o;\n"
               "void main()\n{\n   o = vec4(%s, ivec2(%d, %d)));\n}\n",
               kind ? "sampler2DArrayShadow" : "sampler2DShadow",
               kind ? "textureOffset(t, vec4(p.xy, 1.0, p.z)" : "textureLodOffset(t, p.xyz, 0.0", offs[oi][0], offs[oi][1]);
         if (!d3d11_shader_make(s_d, &ref[kind][oi], D3D11_STAGE_PIXEL, false, src, n, err, sizeof(err)))
            break;
      }
      if (oi < 3)
         break;
   }
   if (kind < 2)
   {
      printf("FAIL: compared offsets: rslc: %s\n", err);
      s_failures++;
      return;
   }
   CHECK(d3d11_texture_make(s_d, &arr, D3D11_DIM_2D_ARRAY, DXGI_FORMAT_R32_FLOAT, CMP_SIZE, CMP_SIZE, 2, CMP_LEVELS, 1));
   for (l = 0; l < CMP_LEVELS; l++)
   {
      const unsigned size = CMP_SIZE >> l;
      for (z = 0; z < 2; z++)
      {
         for (y = 0; y < size; y++)
            for (x = 0; x < size; x++)
               texels[y * size + x] = (float)((x * 3 + y * 7 + l * 5 + z * 11) % 16) / 16.f + 1.f / 32.f;
         d3d11_texture_upload(s_d, &arr, l, z, texels, size * 4, size * size * 4);
      }
   }
   all[0] = d3d11_texture_srv(s_d, tex2d, 0, 0, 0, 1, false);
   all[1] = d3d11_texture_srv(s_d, &arr, 0, 0, 0, 2, false);
   for (l = 0; l < CMP_LEVELS; l++)
   {
      level[0][l] = d3d11_texture_srv(s_d, tex2d, l, 1, 0, 1, false);
      level[1][l] = d3d11_texture_srv(s_d, &arr, l, 1, 0, 2, false);
   }
   for (kind = 0; kind < 2; kind++)
      for (oi = 0; oi < 3; oi++)
         for (fi = 0; fi < 2; fi++)
            for (mf = 0; mf < 3; mf++)
               for (ci = 0; ci < 3; ci++)
                  for (ui = 0; ui < 2; ui++)
                     for (li = 0; li < 4; li++)
                     {
                        const unsigned mag_lin = (fi + ui + oi) & 1u, min_lin = mag_lin ^ 1u, white = ci == 2;
                        const uint32_t word0 = clamps[ci] | (clamps[ci] << 3) | (mag_lin << 9) | (min_lin << 12) | (mf << 17)
                              | ((white ? 2u : 0u) << 22) | (funcs[fi] << 26);
                        const uint32_t w = d3d_uniform_swizzle(0, 0, 0, 1, word0);
                        unsigned d0, d1;
                        float frac, want, got, p[4];
                        int minifies;
                        ID3D11SamplerState *smp;
                        cmp_levels(mf, lods[li], &d0, &d1, &frac, &minifies);
                        smp = cmp_sampler(funcs[fi], (int)(minifies ? min_lin : mag_lin), clamps[ci], (int)white);
                        if (!smp || !all[kind] || !level[kind][d0] || !level[kind][d1])
                        {
                           CHECK(0);
                           if (smp)
                              ID3D11SamplerState_Release(smp);
                           continue;
                        }
                        p[0] = uvs[ui][0];
                        p[1] = uvs[ui][1];
                        p[2] = 0.5f;
                        p[3] = lods[li];
                        want = cmp_draw(vs, &ref[kind][oi], level[kind][d0], smp, p, 0, 0, 0);
                        if (d1 != d0)
                           want = want * (1.f - frac) + cmp_draw(vs, &ref[kind][oi], level[kind][d1], smp, p, 0, 0, 0) * frac;
                        got = cmp_draw(vs, &ps[kind], all[kind], plain, p, w, offs[oi][0], offs[oi][1]);
                        ID3D11SamplerState_Release(smp);
                        checked++;
                        if (fabs(got - want) > 1.f / 128.f && off++ < 8)
                           printf("d3d11: compared offset: %s offset %u func %u mip %u clamp %u uv %u lod %g: %g, not %g\n",
                                 kind ? "array" : "2D", oi, funcs[fi], mf, clamps[ci], ui, lods[li], got, want);
                     }
   CHECK(off == 0);
   printf("d3d11: %u compared lookups with offsets made of fetches, of a 2D and an array, %u differing\n", checked, off);
   d3d11_texture_free(&arr);
   for (kind = 0; kind < 2; kind++)
   {
      d3d11_shader_free(&ps[kind]);
      for (oi = 0; oi < 3; oi++)
         d3d11_shader_free(&ref[kind][oi]);
   }
}

static void test_compare_levels(void)
{
   static const float uvs[3][2] = { { 5.f / 32.f, 9.f / 32.f }, { -3.f / 32.f, 30.f / 32.f }, { 35.f / 32.f, 13.f / 32.f } };
   static const float lods[8] = { -1.f, 0.f, 0.4f, 0.6f, 1.f, 1.5f, 2.25f, 9.f };
   static const unsigned funcs[4] = { 1, 3, 6, 5 }; /* LESS, LEQUAL, GEQUAL, NOTEQUAL */
   static const unsigned clamps[5] = { 0, 1, 2, 3, 6 };
   char src[8192];
   size_t n;
   d3d11_shader vs, ps, ref;
   d3d11_texture tex;
   ID3D11ShaderResourceView *all, *level[CMP_LEVELS];
   ID3D11SamplerState *plain = NULL;
   D3D11_SAMPLER_DESC pd;
   char err[512];
   float texels[CMP_SIZE * CMP_SIZE];
   unsigned l, x, y, fi, mf, ci, ui, li, checked = 0, off = 0;
   n = (size_t)sprintf(src, "#version 450\nlayout(binding = 0) uniform sampler2D t_cmp;\n"
         "layout(binding = 0, std140) uniform V { vec4 p; uvec4 q; };\nlayout(location = 0) out vec4 o;\n");
   n += d3d_uniform_compare_level_source(src + n, sizeof(src) - n - 128, D3D_COMPARE_LEVEL_2D);
   n += (size_t)sprintf(src + n, "void main()\n{\n   o = vec4(_cmpL2(t_cmp, p.xyz, p.w, ivec2(q.yz), q.x));\n}\n");
   err[0] = '\0';
   if (!d3d11_shader_make(s_d, &vs, D3D11_STAGE_VERTEX, false, s_vs_cover, sizeof(s_vs_cover) - 1, err, sizeof(err))
         || !d3d11_shader_make(s_d, &ps, D3D11_STAGE_PIXEL, false, src, n, err, sizeof(err))
         || !d3d11_shader_make(s_d, &ref, D3D11_STAGE_PIXEL, false, s_ps_cmp_ref, sizeof(s_ps_cmp_ref) - 1, err, sizeof(err)))
   {
      printf("FAIL: compared levels: rslc: %s\n", err);
      s_failures++;
      return;
   }
   test_signed_remainder(&vs);
   CHECK(d3d11_texture_make(s_d, &tex, D3D11_DIM_2D, DXGI_FORMAT_R32_FLOAT, CMP_SIZE, CMP_SIZE, 1, CMP_LEVELS, 1));
   for (l = 0; l < CMP_LEVELS; l++)
   {
      const unsigned size = CMP_SIZE >> l;
      for (y = 0; y < size; y++)
         for (x = 0; x < size; x++)
            texels[y * size + x] = (float)((x * 5 + y * 3 + l * 7) % 16) / 16.f + 1.f / 32.f;
      d3d11_texture_upload(s_d, &tex, l, 0, texels, size * 4, size * size * 4);
   }
   all = d3d11_texture_srv(s_d, &tex, 0, 0, 0, 1, false);
   for (l = 0; l < CMP_LEVELS; l++)
      level[l] = d3d11_texture_srv(s_d, &tex, l, 1, 0, 1, false);
   memset(&pd, 0, sizeof(pd));
   pd.Filter = D3D11_FILTER_MIN_MAG_MIP_POINT;
   pd.AddressU = pd.AddressV = pd.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
   pd.MaxLOD = D3D11_FLOAT32_MAX;
   ID3D11Device_CreateSamplerState(s_dev, &pd, &plain);
   CHECK(all && level[0] && level[CMP_LEVELS - 1] && plain);
   for (fi = 0; fi < 4 && all && plain; fi++)
      for (mf = 0; mf < 3; mf++)
         for (ci = 0; ci < 5; ci++)
            for (ui = 0; ui < 3; ui++)
               for (li = 0; li < 8; li++)
               {
                  /* magnifying point sampled and minifying linear, or the other way */
                  const unsigned mag_lin = (fi + ui) & 1u, min_lin = mag_lin ^ 1u, white = (fi & 1u);
                  const uint32_t word0 = clamps[ci] | (clamps[ci] << 3) | (mag_lin << 9) | (min_lin << 12) | (mf << 17)
                        | ((white ? 2u : 0u) << 22) | (funcs[fi] << 26);
                  const uint32_t w = d3d_uniform_swizzle(0, 0, 0, 1, word0);
                  const float lod = lods[li];
                  float lv, frac = 0.f, want, got, p[4];
                  unsigned d0, d1;
                  int lin;
                  ID3D11SamplerState *smp;
                  /* the level as Vulkan picks it: mip filter NONE as Cemu
                   * makes it (its range 0 to 0.25) */
                  lv = mf == 0 ? (lod < 0.f ? 0.f : lod > 0.25f ? 0.25f : lod) : (lod < 0.f ? 0.f : lod);
                  lin = (int)(lv > 0.f ? min_lin : mag_lin);
                  if (mf == 0)
                     d0 = d1 = 0;
                  else if (mf == 1)
                  {
                     d0 = lv <= 0.5f ? 0u : (unsigned)ceil(lv + 0.5f) - 1u;
                     if (d0 > CMP_LEVELS - 1)
                        d0 = CMP_LEVELS - 1;
                     d1 = d0;
                  }
                  else
                  {
                     d0 = (unsigned)floor(lv);
                     if (d0 >= CMP_LEVELS - 1)
                        d0 = d1 = CMP_LEVELS - 1;
                     else
                     {
                        d1 = d0 + 1;
                        frac = lv - (float)d0;
                     }
                  }
                  smp = cmp_sampler(funcs[fi], lin, clamps[ci], (int)white);
                  if (!smp)
                  {
                     CHECK(smp != NULL);
                     continue;
                  }
                  p[0] = uvs[ui][0];
                  p[1] = uvs[ui][1];
                  p[2] = 0.5f;
                  p[3] = lod;
                  want = cmp_draw(&vs, &ref, level[d0], smp, p, 0, 0, 0);
                  if (d1 != d0)
                     want = want * (1.f - frac) + cmp_draw(&vs, &ref, level[d1], smp, p, 0, 0, 0) * frac;
                  got = cmp_draw(&vs, &ps, all, plain, p, w, 0, 0);
                  ID3D11SamplerState_Release(smp);
                  checked++;
                  if (fabs(got - want) > 1.f / 128.f)
                  {
                     if (off++ < 8)
                        printf("d3d11: compared level: func %u mip %u clamp %u uv %u lod %g: %g, not %g\n",
                              funcs[fi], mf, clamps[ci], ui, lod, got, want);
                  }
               }
   CHECK(off == 0);
   printf("d3d11: %u compared lookups at a level made of fetches, %u differing from Direct3D's at the level\n", checked, off);
   if (plain && all)
      test_compare_offsets(&vs, &tex, plain);
   if (plain)
      ID3D11SamplerState_Release(plain);
   d3d11_texture_free(&tex);
   d3d11_shader_free(&vs);
   d3d11_shader_free(&ps);
   d3d11_shader_free(&ref);
}

int d3d11_present_tests(ID3D11Device *dev, ID3D11DeviceContext *ctx, d3d11_device *d);
int d3d11_bind_tests(ID3D11Device *dev, d3d11_device *d);
int d3d11_buffer_tests(ID3D11Device *dev, d3d11_device *d);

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
      test_shaders_threaded();
      test_state_objects();
      test_vertex_formats();
      test_up_and_winding();
      test_draw_base();
      test_compare_levels();
      test_latte_formats();
      test_copies();
      s_failures += d3d11_present_tests(s_dev, s_ctx, s_d);
      s_failures += d3d11_bind_tests(s_dev, s_d);
      s_failures += d3d11_buffer_tests(s_dev, s_d);
      d3d11_device_free(s_d);
   }
   ID3D11DeviceContext_Release(s_ctx);
   ID3D11Device_Release(s_dev);
   printf(s_failures ? "d3d11_device_test: %d failure(s)\n" : "d3d11_device_test: all passed\n", s_failures);
   return s_failures ? 1 : 0;
}
