/* The Direct3D 12 renderer's device layer (d3d12_device.c) and its frontend
 * hand-off (d3d12_present.c) on a runtime: WARP on Windows, the device's
 * own with D3D12_TEST_HARDWARE (vkd3d-proton under wine).
 *  - submits: one with nothing recorded signals nothing new, each other
 *    one the next value, which the GPU reaches; the bindings epoch moves;
 *  - the upload ring: what is written comes back as it went in, across the
 *    ring's end many times over, nothing handed out twice while the GPU may
 *    still read it; no room while the list being recorded holds it all,
 *    room once it is submitted; more than the ring refused;
 *  - the shader-visible rings: tables made of the CPU heap's descriptors,
 *    no room while the list holds it all;
 *  - the CPU heaps: every slot handed out once, none past the last, a slot
 *    given back handed out again;
 *  - objects let go of only once the work recorded before is done;
 *  - stages compiled by rslc to DXIL from Vulkan's GLSL drawn under the
 *    root signature, through a geometry stage making a rectangle of three
 *    corners too: clip space's y up drawn at the top unturned (the
 *    renderer's viewport is Vulkan's), the colour read from the vertex
 *    stage's b0, a view of the upload ring;
 *  - the vertex and instance ids a draw's points read as the decompiler's
 *    Direct3D dialect reads them (D3D_UNIFORM_IDS) with uf_drawBase as the
 *    renderers fill it (d3d_uniform_draw_base): Vulkan's, counted from the
 *    draw's first vertex or base vertex and first instance, indexed or not;
 *    through a geometry stage, each point's primitive id (vPrim) its own;
 *  - the frontend: frames drawn into a ring of textures, published in the
 *    state asked for with the value of the submit that drew them, handed
 *    over only by the frontend's thread and only where new, also with the
 *    frames coming from a thread of their own;
 *  - the buffers (d3d12_buffer.c, d3d12_buffer_test.c);
 *  - the state translation and pipelines (d3d12_state.c, d3d12_state_test.c);
 *  - the textures (d3d12_texture.c, d3d12_texture_test.c);
 *  - the copies by a draw (d3d12_copy.c, d3d12_copy_test.c);
 *  - what a draw binds (d3d12_bind.c, d3d12_bind_test.c);
 *  - the upscaler's motion pass (d3d12_motion.c, d3d12_motion_test.c).
 * C89. */

#define COBJMACROS
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <initguid.h>
#include <d3d12.h>
#include <dxgi1_4.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "Cafe/HW/Latte/Renderer/D3D12/d3d12_device.h"
#include "Cafe/HW/Latte/Renderer/D3D12/d3d12_present.h"
#include "Cafe/HW/Latte/Renderer/d3d_uniforms.h"

int d3d12_buffer_tests(ID3D12Device *dev, d3d12_device *d, void (*draw)(void));
int d3d12_state_tests(d3d12_device *d);
int d3d12_texture_tests(d3d12_device *d);
int d3d12_copy_tests(d3d12_device *d);
int d3d12_bind_tests(d3d12_device *d, ID3D12Resource *buffer);
int d3d12_motion_tests(d3d12_device *d);

static int s_failures;
#define CHECK(x) do { if (!(x)) { printf("%s:%d: CHECK(%s)\n", __FILE__, __LINE__, #x); s_failures++; } } while (0)

typedef HRESULT (WINAPI *pfn_create_factory)(REFIID, void **);
typedef HRESULT (WINAPI *pfn_create_device)(IUnknown *, D3D_FEATURE_LEVEL, REFIID, void **);

#define UPLOAD_BYTES 65536
#define VIEW_RING 256
#define SAMPLER_RING 64
#define TARGETS 64

static ID3D12Device *s_dev;
static ID3D12CommandQueue *s_queue;
static d3d12_device *s_d;

static ID3D12Resource *buffer_make(D3D12_HEAP_TYPE type, uint32_t size, D3D12_RESOURCE_STATES state)
{
   D3D12_HEAP_PROPERTIES hp;
   D3D12_RESOURCE_DESC rd;
   ID3D12Resource *r = NULL;
   memset(&hp, 0, sizeof(hp));
   hp.Type = type;
   memset(&rd, 0, sizeof(rd));
   rd.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
   rd.Width = size;
   rd.Height = 1;
   rd.DepthOrArraySize = 1;
   rd.MipLevels = 1;
   rd.SampleDesc.Count = 1;
   rd.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
   if (FAILED(ID3D12Device_CreateCommittedResource(s_dev, &hp, D3D12_HEAP_FLAG_NONE, &rd, state, NULL,
         &IID_ID3D12Resource, (void **)&r)))
      return NULL;
   return r;
}

static void test_submits(void)
{
   const uint64_t before = d3d12_device_submit(s_d);
   const uint32_t epoch = d3d12_device_epoch(s_d);
   uint64_t v;
   /* nothing recorded: nothing new */
   CHECK(d3d12_device_submit(s_d) == before);
   CHECK(d3d12_device_epoch(s_d) == epoch);
   d3d12_device_list(s_d);
   CHECK(d3d12_device_pending(s_d) == before + 1);
   v = d3d12_device_submit(s_d);
   CHECK(v == before + 1);
   CHECK(d3d12_device_epoch(s_d) == epoch + 1);
   d3d12_device_wait(s_d, v);
   CHECK(d3d12_device_completed(s_d) == v);
   /* more lists than allocators: each waits only for its own */
   {
      unsigned i;
      for (i = 0; i < D3D12_FRAMES * 3; i++)
      {
         d3d12_device_list(s_d);
         v = d3d12_device_submit(s_d);
      }
      CHECK(v == before + 1 + D3D12_FRAMES * 3);
      d3d12_device_wait(s_d, v);
      CHECK(d3d12_device_completed(s_d) == v);
   }
}

/* Pieces of the upload ring filled with a pattern each and copied on the
 * GPU into a buffer read back: every one as it was written, though the
 * ring went round many times while the GPU had them */
static void test_upload_ring(void)
{
   enum { PIECES = 96, PIECE = 4096 - 64 };
   ID3D12Resource *out = buffer_make(D3D12_HEAP_TYPE_READBACK, PIECES * PIECE, D3D12_RESOURCE_STATE_COPY_DEST);
   unsigned char *back = NULL;
   D3D12_RANGE all;
   d3d12_upload u;
   unsigned i, bad = 0, wrapped = 0;
   uint64_t last = 0;
   CHECK(out != NULL);
   if (!out)
      return;
   for (i = 0; i < PIECES; i++)
   {
      if (!d3d12_upload_alloc(s_d, PIECE, 256, &u))
      {
         CHECK(!"no room in the upload ring");
         break;
      }
      CHECK(u.offset % 256 == 0 && u.offset + PIECE <= UPLOAD_BYTES);
      if (u.offset < last)
         wrapped++;
      last = u.offset;
      memset(u.cpu, (int)(i * 7 + 1), PIECE);
      ID3D12GraphicsCommandList_CopyBufferRegion(d3d12_device_list(s_d), out, (UINT64)i * PIECE, u.buffer, u.offset, PIECE);
      /* a submit every few: the ring's room comes back as the GPU goes */
      if (i % 5 == 4)
         d3d12_device_submit(s_d);
   }
   d3d12_device_wait(s_d, d3d12_device_submit(s_d));
   CHECK(wrapped >= 4);
   all.Begin = 0;
   all.End = PIECES * PIECE;
   CHECK(SUCCEEDED(ID3D12Resource_Map(out, 0, &all, (void **)&back)));
   if (back)
   {
      for (i = 0; i < PIECES; i++)
      {
         unsigned j;
         for (j = 0; j < PIECE; j++)
            if (back[i * PIECE + j] != (unsigned char)(i * 7 + 1))
            {
               bad++;
               break;
            }
      }
      ID3D12Resource_Unmap(out, 0, NULL);
   }
   printf("d3d12: upload ring: %u pieces, round %u times, %u overwritten\n", PIECES, wrapped, bad);
   CHECK(bad == 0);
   ID3D12Resource_Release(out);
   /* the whole ring: at the latest once the list that skipped to its start
    * is submitted */
   if (!d3d12_upload_alloc(s_d, UPLOAD_BYTES, 1, &u))
   {
      d3d12_device_submit(s_d);
      CHECK(d3d12_upload_alloc(s_d, UPLOAD_BYTES, 1, &u));
   }
   CHECK(u.offset == 0);
   /* all of it the list's: no room until it is submitted; more than the
    * ring never */
   d3d12_device_list(s_d);
   CHECK(!d3d12_upload_alloc(s_d, 256, 256, &u));
   d3d12_device_submit(s_d);
   CHECK(d3d12_upload_alloc(s_d, 4096, 256, &u));
   CHECK(!d3d12_upload_alloc(s_d, UPLOAD_BYTES + 1, 1, &u));
   d3d12_device_wait(s_d, d3d12_device_submit(s_d));
}

static void test_tables(void)
{
   D3D12_CPU_DESCRIPTOR_HANDLE src[VIEW_RING];
   D3D12_GPU_DESCRIPTOR_HANDLE a, b;
   unsigned i;
   for (i = 0; i < VIEW_RING; i++)
      src[i] = (i & 1) ? d3d12_null_uav(s_d) : d3d12_null_srv(s_d);
   d3d12_device_list(s_d);
   CHECK(d3d12_table(s_d, D3D12_TABLE_VIEWS, src, VIEW_RING / 2, &a));
   CHECK(d3d12_table(s_d, D3D12_TABLE_VIEWS, src, VIEW_RING / 2, &b));
   CHECK(a.ptr != b.ptr);
   /* all of it the list's */
   CHECK(!d3d12_table(s_d, D3D12_TABLE_VIEWS, src, 1, &a));
   d3d12_device_submit(s_d);
   CHECK(d3d12_table(s_d, D3D12_TABLE_VIEWS, src, VIEW_RING, &a));
   CHECK(!d3d12_table(s_d, D3D12_TABLE_VIEWS, src, VIEW_RING + 1, &a));
   {
      D3D12_CPU_DESCRIPTOR_HANDLE smp[SAMPLER_RING];
      for (i = 0; i < SAMPLER_RING; i++)
         smp[i] = d3d12_null_sampler(s_d);
      CHECK(d3d12_table(s_d, D3D12_TABLE_SAMPLERS, smp, SAMPLER_RING, &a));
      CHECK(!d3d12_table(s_d, D3D12_TABLE_SAMPLERS, smp, 1, &a));
   }
   d3d12_device_wait(s_d, d3d12_device_submit(s_d));
}

static void test_slots(void)
{
   uint32_t got[TARGETS], again;
   unsigned i, j, dup = 0;
   for (i = 0; i < TARGETS; i++)
      got[i] = d3d12_slot_alloc(s_d, D3D12_HEAP_RTV);
   for (i = 0; i < TARGETS; i++)
   {
      CHECK(got[i] <= TARGETS);
      for (j = 0; j < i; j++)
         dup += got[i] == got[j];
   }
   CHECK(dup == 0);
   CHECK(d3d12_slot_alloc(s_d, D3D12_HEAP_RTV) == ~0u);
   d3d12_slot_free(s_d, D3D12_HEAP_RTV, got[5]);
   again = d3d12_slot_alloc(s_d, D3D12_HEAP_RTV);
   CHECK(again == got[5]);
   CHECK(d3d12_slot_cpu(s_d, D3D12_HEAP_RTV, 1).ptr != d3d12_slot_cpu(s_d, D3D12_HEAP_RTV, 2).ptr);
   for (i = 0; i < TARGETS; i++)
      d3d12_slot_free(s_d, D3D12_HEAP_RTV, got[i]);
}

static void test_release(void)
{
   ID3D12Resource *r = buffer_make(D3D12_HEAP_TYPE_DEFAULT, 256, D3D12_RESOURCE_STATE_COMMON);
   uint64_t v;
   CHECK(r != NULL);
   if (!r)
      return;
   /* one reference ours, one the device's to let go of */
   ID3D12Resource_AddRef(r);
   d3d12_device_list(s_d);
   d3d12_device_release(s_d, (IUnknown *)r);
   /* still the list's: two references */
   CHECK(ID3D12Resource_AddRef(r) == 3);
   ID3D12Resource_Release(r);
   v = d3d12_device_submit(s_d);
   d3d12_device_wait(s_d, v);
   /* the GPU is done: the device's let go of */
   CHECK(ID3D12Resource_AddRef(r) == 2);
   ID3D12Resource_Release(r);
   ID3D12Resource_Release(r);
}

static const char s_vs[] =
   "#version 450\n"
   "layout(location = 0) in vec2 pos;\n"
   "layout(location = 0) out vec4 v_colour;\n"
   "layout(binding = 0, std140) uniform Colour { vec4 c; } u;\n"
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

/* @t's mip 0 (8 x 8 RGBA8) into @px, through a readback buffer */
static bool read_back(d3d12_texture *t, unsigned char *px)
{
   D3D12_RESOURCE_DESC desc;
   D3D12_PLACED_SUBRESOURCE_FOOTPRINT fp;
   D3D12_TEXTURE_COPY_LOCATION dst, src;
   ID3D12Resource *rb;
   unsigned char *m = NULL;
   UINT64 total = 0;
   unsigned y;
   ((void (STDMETHODCALLTYPE *)(ID3D12Resource *, D3D12_RESOURCE_DESC *))(void (*)(void))t->resource->lpVtbl->GetDesc)(t->resource, &desc);
   ID3D12Device_GetCopyableFootprints(s_dev, &desc, 0, 1, 0, &fp, NULL, NULL, &total);
   rb = buffer_make(D3D12_HEAP_TYPE_READBACK, (uint32_t)total, D3D12_RESOURCE_STATE_COPY_DEST);
   if (!rb)
      return false;
   d3d12_texture_transition(s_d, t, 0, 0, 0, 0, D3D12_RESOURCE_STATE_COPY_SOURCE);
   memset(&dst, 0, sizeof(dst));
   dst.pResource = rb;
   dst.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
   dst.PlacedFootprint = fp;
   memset(&src, 0, sizeof(src));
   src.pResource = t->resource;
   src.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
   ID3D12GraphicsCommandList_CopyTextureRegion(d3d12_device_list(s_d), &dst, 0, 0, 0, &src, NULL);
   d3d12_device_wait(s_d, d3d12_device_submit(s_d));
   if (FAILED(ID3D12Resource_Map(rb, 0, NULL, (void **)&m)))
   {
      ID3D12Resource_Release(rb);
      return false;
   }
   for (y = 0; y < 8; y++)
      memcpy(px + y * 32, m + fp.Offset + y * fp.Footprint.RowPitch, 32);
   ID3D12Resource_Unmap(rb, 0, NULL);
   ID3D12Resource_Release(rb);
   return true;
}

/* As the rect emulation geometry stage makes a rectangle of three of its
 * corners: the fourth made, the four drawn as a strip */
static const char s_gs[] =
   "#version 450\n"
   "layout(triangles) in;\n"
   "layout(triangle_strip) out;\n"
   "layout(max_vertices = 4) out;\n"
   "layout(location = 0) in vec4 v_in[];\n"
   "layout(location = 0) out vec4 v_out;\n"
   "void main()\n"
   "{\n"
   "   int i;\n"
   "   for (i = 0; i < 3; i++)\n"
   "   {\n"
   "      v_out = v_in[i];\n"
   "      gl_Position = gl_in[i].gl_Position;\n"
   "      EmitVertex();\n"
   "   }\n"
   "   v_out = v_in[0];\n"
   "   gl_Position = gl_in[1].gl_Position + gl_in[2].gl_Position - gl_in[0].gl_Position;\n"
   "   EmitVertex();\n"
   "   EndPrimitive();\n"
   "}\n";

static D3D12_PRIMITIVE_TOPOLOGY_TYPE s_topology = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
static ID3D12PipelineState *pipeline_gs(const d3d12_shader *vs, const d3d12_shader *gs, const d3d12_shader *ps);
static ID3D12PipelineState *pipeline(const d3d12_shader *vs, const d3d12_shader *ps)
{
   return pipeline_gs(vs, NULL, ps);
}

static ID3D12PipelineState *pipeline_gs(const d3d12_shader *vs, const d3d12_shader *gs, const d3d12_shader *ps)
{
   D3D12_GRAPHICS_PIPELINE_STATE_DESC p;
   D3D12_INPUT_ELEMENT_DESC el;
   ID3D12PipelineState *pso = NULL;
   HRESULT hr;
   memset(&el, 0, sizeof(el));
   el.SemanticName = "TEXCOORD";
   el.Format = DXGI_FORMAT_R32G32_FLOAT;
   el.InputSlotClass = D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA;
   memset(&p, 0, sizeof(p));
   p.pRootSignature = d3d12_device_root_signature(s_d);
   p.VS.pShaderBytecode = vs->code;
   p.VS.BytecodeLength = vs->size;
   p.PS.pShaderBytecode = ps->code;
   p.PS.BytecodeLength = ps->size;
   if (gs)
   {
      p.GS.pShaderBytecode = gs->code;
      p.GS.BytecodeLength = gs->size;
   }
   p.BlendState.RenderTarget[0].RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
   p.SampleMask = 0xFFFFFFFFu;
   p.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
   p.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
   p.RasterizerState.DepthClipEnable = TRUE;
   p.InputLayout.pInputElementDescs = &el;
   p.InputLayout.NumElements = 1;
   p.PrimitiveTopologyType = s_topology;
   p.NumRenderTargets = 1;
   p.RTVFormats[0] = DXGI_FORMAT_R8G8B8A8_UNORM;
   p.SampleDesc.Count = 1;
   hr = ID3D12Device_CreateGraphicsPipelineState(s_dev, &p, &IID_ID3D12PipelineState, (void **)&pso);
   if (FAILED(hr))
   {
      printf("d3d12: pipeline refused (0x%08lx)\n", (unsigned long)hr);
      return NULL;
   }
   return pso;
}

/* A triangle over clip space's upper half (y from 0 to 1: up, as Cemu's
 * and OpenGL's is, which Direct3D draws at the top unturned) in green into
 * @rt: its RTV in slot @rtv_slot */
static void draw_corners(ID3D12PipelineState *pso, d3d12_texture *rt, uint32_t rtv_slot, const float *tri);
static void draw_top(ID3D12PipelineState *pso, d3d12_texture *rt, uint32_t rtv_slot)
{
   static const float tri[6] = { -3.f, 1.f, 3.f, 1.f, 0.f, 0.f };
   draw_corners(pso, rt, rtv_slot, tri);
}

/* The triangle of @tri's three corners, through @pso, as draw_top */
static void draw_corners(ID3D12PipelineState *pso, d3d12_texture *rt, uint32_t rtv_slot, const float *tri)
{
   static const float colour[4] = { 0.f, 1.f, 0.f, 1.f };
   static const float black[4] = { 0.f, 0.f, 0.f, 0.f };
   ID3D12GraphicsCommandList *l;
   D3D12_CPU_DESCRIPTOR_HANDLE rtv = d3d12_slot_cpu(s_d, D3D12_HEAP_RTV, rtv_slot);
   D3D12_VERTEX_BUFFER_VIEW vbv;
   D3D12_VIEWPORT vp;
   D3D12_RECT sc;
   d3d12_upload vb, cb;
   ID3D12Device_CreateRenderTargetView(s_dev, rt->resource, NULL, rtv);
   d3d12_texture_transition(s_d, rt, 0, 0, 0, 0, D3D12_RESOURCE_STATE_RENDER_TARGET);
   l = d3d12_device_list(s_d);
   CHECK(d3d12_upload_alloc(s_d, 6 * sizeof(float), 16, &vb));
   memcpy(vb.cpu, tri, 6 * sizeof(float));
   /* (a piece ahead of the colour: it is not at the ring's front) */
   CHECK(d3d12_upload_alloc(s_d, 16, 256, &cb));
   CHECK(d3d12_upload_alloc(s_d, 256, 256, &cb));
   memcpy(cb.cpu, colour, sizeof(colour));
   ID3D12GraphicsCommandList_ClearRenderTargetView(l, rtv, black, 0, NULL);
   ID3D12GraphicsCommandList_SetGraphicsRootSignature(l, d3d12_device_root_signature(s_d));
   ID3D12GraphicsCommandList_SetPipelineState(l, pso);
   ID3D12GraphicsCommandList_SetGraphicsRootConstantBufferView(l, D3D12_ROOT_CBV + D3D12_STAGE_VERTEX, cb.gpu);
   vbv.BufferLocation = vb.gpu;
   vbv.SizeInBytes = 6 * sizeof(float);
   vbv.StrideInBytes = 8;
   ID3D12GraphicsCommandList_IASetVertexBuffers(l, 0, 1, &vbv);
   ID3D12GraphicsCommandList_IASetPrimitiveTopology(l, D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
   vp.TopLeftX = vp.TopLeftY = 0.f;
   vp.Width = vp.Height = 8.f;
   vp.MinDepth = 0.f;
   vp.MaxDepth = 1.f;
   sc.left = sc.top = 0;
   sc.right = sc.bottom = 8;
   ID3D12GraphicsCommandList_RSSetViewports(l, 1, &vp);
   ID3D12GraphicsCommandList_RSSetScissorRects(l, 1, &sc);
   ID3D12GraphicsCommandList_OMSetRenderTargets(l, 1, &rtv, FALSE, NULL);
   ID3D12GraphicsCommandList_DrawInstanced(l, 3, 1, 0, 0);
}

static int top_drawn(const unsigned char *px, const char *what)
{
   const int top = px[1] == 255 && px[0] == 0 && px[2] == 0;
   const int bottom = px[7 * 32 + 1] == 0;
   printf("d3d12: drawn %s: top %s, bottom %s\n", what, top ? "green" : "NOT green", bottom ? "black" : "NOT black");
   if (!top || !bottom)
      printf("d3d12: top %02x%02x%02x%02x, bottom %02x%02x%02x%02x\n", px[0], px[1], px[2], px[3],
            px[7 * 32], px[7 * 32 + 1], px[7 * 32 + 2], px[7 * 32 + 3]);
   return top && bottom;
}

static d3d12_shader s_vs_dxil, s_ps_dxil;
static ID3D12PipelineState *s_pso;

static void test_shaders(void)
{
   d3d12_shader_scratch sc;
   d3d12_shader gs;
   d3d12_texture rt;
   char err[512];
   unsigned char px[8 * 8 * 4];
   uint32_t slot;
   memset(&sc, 0, sizeof(sc));
   CHECK(d3d12_shader_make(&s_vs_dxil, D3D12_STAGE_VERTEX, s_vs, sizeof(s_vs) - 1, &sc, err, sizeof(err)));
   CHECK(d3d12_shader_make(&s_ps_dxil, D3D12_STAGE_PIXEL, s_ps, sizeof(s_ps) - 1, &sc, err, sizeof(err)));
   /* the scratch reused: grown only for the first */
   CHECK(sc.grown == 2);
   CHECK(s_vs_dxil.size > 32 && !memcmp(s_vs_dxil.code, "DXBC", 4));
   /* a vertex stage's source is no geometry stage: refused, not made wrong */
   CHECK(!d3d12_shader_make(&gs, D3D12_STAGE_GEOMETRY, s_vs, sizeof(s_vs) - 1, &sc, err, sizeof(err)));
   /* a geometry stage: draw_top's three corners made a rectangle, the whole
    * target, the bottom right too */
   CHECK(d3d12_shader_make(&gs, D3D12_STAGE_GEOMETRY, s_gs, sizeof(s_gs) - 1, &sc, err, sizeof(err)));
   if (!gs.code)
      printf("d3d12: the geometry stage: %s\n", err);
   d3d12_shader_scratch_free(&sc);
   s_pso = pipeline(&s_vs_dxil, &s_ps_dxil);
   CHECK(s_pso != NULL);
   if (!s_pso)
      return;
   CHECK(d3d12_texture_make(s_d, &rt, D3D12_DIM_2D, DXGI_FORMAT_R8G8B8A8_UNORM, 8, 8, 1, 1,
         D3D12_TEXTURE_TARGET | D3D12_TEXTURE_TYPED));
   slot = d3d12_slot_alloc(s_d, D3D12_HEAP_RTV);
   draw_top(s_pso, &rt, slot);
   CHECK(read_back(&rt, px));
   CHECK(top_drawn(px, "from DXIL"));
   if (gs.code)
   {
      ID3D12PipelineState *with_gs = pipeline_gs(&s_vs_dxil, &gs, &s_ps_dxil);
      CHECK(with_gs != NULL);
      if (with_gs)
      {
         static const float rect[6] = { -1.f, 1.f, 1.f, 1.f, -1.f, -1.f };
         draw_corners(with_gs, &rt, slot, rect);
         CHECK(read_back(&rt, px));
         CHECK(px[1] == 255 && px[7 * 32 + 1] == 255 && px[7 * 32 + 7 * 4 + 1] == 255 && px[7 * 4 + 1] == 255);
         printf("d3d12: drawn through a geometry stage: bottom right %s\n",
               px[7 * 32 + 7 * 4 + 1] == 255 ? "green" : "NOT green");
         ID3D12PipelineState_Release(with_gs);
      }
      d3d12_shader_free(&gs);
   }
   d3d12_slot_free(s_d, D3D12_HEAP_RTV, slot);
   d3d12_texture_free(s_d, &rt);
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
 * @first_instance, uf_drawBase filled for them: every pixel the ids
 * Vulkan's would be put on of their values (@prim: across, its primitive's
 * id), none other drawn */
static int ids_drawn(ID3D12PipelineState *pso, d3d12_texture *rt, uint32_t slot, const uint16_t *index,
      uint32_t count, uint32_t instances, uint32_t first_vertex, uint32_t first_instance, int prim)
{
   static const float black[4] = { 0.f, 0.f, 0.f, 0.f };
   unsigned char px[8 * 8 * 4], want[8 * 8 * 4];
   D3D12_CPU_DESCRIPTOR_HANDLE rtv = d3d12_slot_cpu(s_d, D3D12_HEAP_RTV, slot);
   ID3D12GraphicsCommandList *l;
   D3D12_VERTEX_BUFFER_VIEW vbv;
   D3D12_INDEX_BUFFER_VIEW ibv;
   D3D12_VIEWPORT vp;
   D3D12_RECT sc;
   d3d12_upload vb, cb, ib;
   uint32_t v, i;
   int32_t base[2];
   memset(want, 0, sizeof(want));
   for (i = 0; i < instances; i++)
      for (v = 0; v < count; v++)
      {
         const uint32_t x = (index ? index[v] : v) + first_vertex, y = i + first_instance;
         want[y * 32 + x * 4] = (unsigned char)(prim ? v : x);
         want[y * 32 + x * 4 + 1] = (unsigned char)y;
         want[y * 32 + x * 4 + 2] = 255;
         want[y * 32 + x * 4 + 3] = 255;
      }
   ID3D12Device_CreateRenderTargetView(s_dev, rt->resource, NULL, rtv);
   d3d12_texture_transition(s_d, rt, 0, 0, 0, 0, D3D12_RESOURCE_STATE_RENDER_TARGET);
   l = d3d12_device_list(s_d);
   if (!d3d12_upload_alloc(s_d, 16 * 8, 16, &vb) || !d3d12_upload_alloc(s_d, 256, 256, &cb)
         || !d3d12_upload_alloc(s_d, 16, 16, &ib))
      return 0;
   memset(vb.cpu, 0, 16 * 8);
   memset(cb.cpu, 0, 256);
   d3d_uniform_draw_base(base, first_vertex, first_instance);
   memcpy(cb.cpu, base, sizeof(base));
   if (index)
      memcpy(ib.cpu, index, count * sizeof(*index));
   ID3D12GraphicsCommandList_ClearRenderTargetView(l, rtv, black, 0, NULL);
   ID3D12GraphicsCommandList_SetGraphicsRootSignature(l, d3d12_device_root_signature(s_d));
   ID3D12GraphicsCommandList_SetPipelineState(l, pso);
   ID3D12GraphicsCommandList_SetGraphicsRootConstantBufferView(l, D3D12_ROOT_CBV + D3D12_STAGE_VERTEX, cb.gpu);
   vbv.BufferLocation = vb.gpu;
   vbv.SizeInBytes = 16 * 8;
   vbv.StrideInBytes = 8;
   ID3D12GraphicsCommandList_IASetVertexBuffers(l, 0, 1, &vbv);
   ID3D12GraphicsCommandList_IASetPrimitiveTopology(l, D3D_PRIMITIVE_TOPOLOGY_POINTLIST);
   vp.TopLeftX = vp.TopLeftY = 0.f;
   vp.Width = vp.Height = 8.f;
   vp.MinDepth = 0.f;
   vp.MaxDepth = 1.f;
   sc.left = sc.top = 0;
   sc.right = sc.bottom = 8;
   ID3D12GraphicsCommandList_RSSetViewports(l, 1, &vp);
   ID3D12GraphicsCommandList_RSSetScissorRects(l, 1, &sc);
   ID3D12GraphicsCommandList_OMSetRenderTargets(l, 1, &rtv, FALSE, NULL);
   if (index)
   {
      ibv.BufferLocation = ib.gpu;
      ibv.SizeInBytes = 16;
      ibv.Format = DXGI_FORMAT_R16_UINT;
      ID3D12GraphicsCommandList_IASetIndexBuffer(l, &ibv);
      ID3D12GraphicsCommandList_DrawIndexedInstanced(l, count, instances, 0, (INT)first_vertex, first_instance);
   }
   else
      ID3D12GraphicsCommandList_DrawInstanced(l, count, instances, first_vertex, first_instance);
   if (!read_back(rt, px))
      return 0;
   for (i = 0; i < sizeof(px); i += 4)
      if (memcmp(px + i, want + i, 4))
      {
         printf("d3d12: ids: pixel %u, %u is %u %u %u, not %u %u %u\n", (i / 4) % 8, i / 32,
               px[i], px[i + 1], px[i + 2], want[i], want[i + 1], want[i + 2]);
         return 0;
      }
   return 1;
}

static void test_draw_base(void)
{
   static const uint16_t indices[2] = { 2, 0 };
   d3d12_shader_scratch sc;
   d3d12_shader vs;
   d3d12_texture rt;
   ID3D12PipelineState *pso;
   char err[512];
   uint32_t slot;
   memset(&sc, 0, sizeof(sc));
   CHECK(d3d12_shader_make(&vs, D3D12_STAGE_VERTEX, s_vs_ids, sizeof(s_vs_ids) - 1, &sc, err, sizeof(err)));
   d3d12_shader_scratch_free(&sc);
   if (!vs.code)
   {
      printf("d3d12: the ids' vertex stage: %s\n", err);
      return;
   }
   s_topology = D3D12_PRIMITIVE_TOPOLOGY_TYPE_POINT;
   pso = pipeline(&vs, &s_ps_dxil);
   s_topology = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
   CHECK(pso != NULL);
   if (pso)
   {
      CHECK(d3d12_texture_make(s_d, &rt, D3D12_DIM_2D, DXGI_FORMAT_R8G8B8A8_UNORM, 8, 8, 1, 1,
            D3D12_TEXTURE_TARGET | D3D12_TEXTURE_TYPED));
      slot = d3d12_slot_alloc(s_d, D3D12_HEAP_RTV);
      CHECK(ids_drawn(pso, &rt, slot, NULL, 3, 2, 0, 0, 0));
      CHECK(ids_drawn(pso, &rt, slot, NULL, 3, 2, 5, 3, 0));
      CHECK(ids_drawn(pso, &rt, slot, indices, 2, 2, 3, 6, 0));
      printf("d3d12: ids drawn from vertex 5 and instance 3, indexed from base vertex 3\n");
      {
         d3d12_shader_scratch gsc;
         d3d12_shader gs;
         ID3D12PipelineState *with_gs;
         memset(&gsc, 0, sizeof(gsc));
         CHECK(d3d12_shader_make(&gs, D3D12_STAGE_GEOMETRY, s_gs_prim, sizeof(s_gs_prim) - 1, &gsc, err, sizeof(err)));
         d3d12_shader_scratch_free(&gsc);
         if (!gs.code)
            printf("d3d12: the primitive id's geometry stage: %s\n", err);
         else
         {
            s_topology = D3D12_PRIMITIVE_TOPOLOGY_TYPE_POINT;
            with_gs = pipeline_gs(&vs, &gs, &s_ps_dxil);
            s_topology = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
            CHECK(with_gs != NULL);
            if (with_gs)
            {
               CHECK(ids_drawn(with_gs, &rt, slot, NULL, 5, 1, 2, 1, 1));
               printf("d3d12: each point's primitive id read in a geometry stage\n");
               ID3D12PipelineState_Release(with_gs);
            }
            d3d12_shader_free(&gs);
         }
      }
      d3d12_slot_free(s_d, D3D12_HEAP_RTV, slot);
      d3d12_texture_free(s_d, &rt);
      ID3D12PipelineState_Release(pso);
   }
   d3d12_shader_free(&vs);
}

/* draw_top's triangle in an 8 x 8 target, for the occlusion query check */
static d3d12_texture s_query_rt;
static uint32_t s_query_rtv = ~0u;
static void query_draw(void)
{
   if (!s_query_rt.resource)
   {
      CHECK(d3d12_texture_make(s_d, &s_query_rt, D3D12_DIM_2D, DXGI_FORMAT_R8G8B8A8_UNORM, 8, 8, 1, 1,
            D3D12_TEXTURE_TARGET | D3D12_TEXTURE_TYPED));
      s_query_rtv = d3d12_slot_alloc(s_d, D3D12_HEAP_RTV);
   }
   if (s_pso && s_query_rt.resource)
      draw_top(s_pso, &s_query_rt, s_query_rtv);
}

/* ---- the frontend ---- */

struct fake_frontend
{
   unsigned handed, other_thread;
   DWORD thread;
   ID3D12Resource *texture;
   DXGI_FORMAT format;
   ID3D12Fence *fence;
   UINT64 value;
};
static struct fake_frontend s_fe;

static void fe_set(void *h, ID3D12Resource *t, DXGI_FORMAT f, ID3D12Fence *fence, UINT64 v)
{
   (void)h;
   s_fe.handed++;
   s_fe.other_thread += GetCurrentThreadId() != s_fe.thread;
   s_fe.texture = t;
   s_fe.format = f;
   s_fe.fence = fence;
   s_fe.value = v;
}

/* The GPU thread's side of many frames, the frontend's thread showing
 * them meanwhile: a frame ahead of it at most, as the frame gate keeps it */
#define PRESENT_FRAMES 120
static d3d12_present *s_p;
static volatile LONG s_published, s_taken;
static uint32_t s_present_rtv;

static DWORD WINAPI present_thread(LPVOID unused)
{
   unsigned i;
   (void)unused;
   for (i = 0; i < PRESENT_FRAMES; i++)
   {
      d3d12_texture *t = d3d12_present_target(s_p, 8, 8, DXGI_FORMAT_R8G8B8A8_UNORM);
      if (!t)
         break;
      if (s_pso)
         draw_top(s_pso, t, s_present_rtv);
      d3d12_present_hand_over(s_p);
      InterlockedIncrement(&s_published);
      while (s_published - InterlockedCompareExchange(&s_taken, 0, 0) > 1)
         Sleep(0);
   }
   return 0;
}

static void test_present(void)
{
   struct retro_hw_render_interface_d3d12 iface;
   d3d12_present *p;
   d3d12_texture *t0, *t1, *t;
   unsigned char px[8 * 8 * 4];
   uint32_t slot = d3d12_slot_alloc(s_d, D3D12_HEAP_RTV);
   memset(&iface, 0, sizeof(iface));
   iface.interface_type = RETRO_HW_RENDER_INTERFACE_D3D12;
   iface.interface_version = RETRO_HW_RENDER_INTERFACE_D3D12_VERSION_2;
   iface.device = s_dev;
   iface.queue = s_queue;
   iface.required_state = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
   iface.set_texture_fenced = fe_set;
   memset(&s_fe, 0, sizeof(s_fe));
   s_fe.thread = GetCurrentThreadId();
   p = d3d12_present_new(&iface, s_d);
   CHECK(p != NULL);
   if (!p)
      return;
   /* nothing to hand over before a target, nothing to show before a frame */
   CHECK(!d3d12_present_hand_over(p));
   CHECK(!d3d12_present_show(p) && s_fe.handed == 0);
   t0 = d3d12_present_target(p, 8, 8, DXGI_FORMAT_R8G8B8A8_UNORM);
   CHECK(t0 != NULL);
   if (t0 && s_pso)
      draw_top(s_pso, t0, slot);
   CHECK(d3d12_present_hand_over(p));
   /* published, not handed over until the frontend's thread shows it */
   CHECK(s_fe.handed == 0);
   CHECK(d3d12_present_show(p));
   CHECK(s_fe.handed == 1 && t0 && s_fe.texture == t0->resource && s_fe.format == DXGI_FORMAT_R8G8B8A8_UNORM);
   CHECK(s_fe.fence == d3d12_device_fence(s_d) && s_fe.value == d3d12_device_submit(s_d));
   CHECK(t0 && d3d12_texture_state(t0, 0, 0) == D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
   /* shown again with nothing new: not handed over twice */
   CHECK(d3d12_present_show(p) && s_fe.handed == 1);
   /* the GPU gets there: the frame drawn */
   ID3D12Fence_SetEventOnCompletion(s_fe.fence, s_fe.value, NULL);
   CHECK(ID3D12Fence_GetCompletedValue(s_fe.fence) >= s_fe.value);
   if (t0 && s_pso)
   {
      CHECK(read_back(t0, px));
      CHECK(top_drawn(px, "handed over"));
   }
   /* the next frames: textures of their own, the first again after them */
   t1 = d3d12_present_target(p, 8, 8, DXGI_FORMAT_R8G8B8A8_UNORM);
   CHECK(t1 != NULL && t1 != t0 && t1->resource != (t0 ? t0->resource : NULL));
   CHECK(d3d12_present_hand_over(p));
   t = d3d12_present_target(p, 8, 8, DXGI_FORMAT_R8G8B8A8_UNORM);
   CHECK(t && t != t0 && t != t1);
   CHECK(d3d12_present_hand_over(p));
   t = d3d12_present_target(p, 8, 8, DXGI_FORMAT_R8G8B8A8_UNORM);
   CHECK(t == t0);
   /* another size: made anew */
   t = d3d12_present_target(p, 16, 8, DXGI_FORMAT_R8G8B8A8_UNORM);
   CHECK(t && t->width == 16);
   CHECK(d3d12_present_hand_over(p));
   /* the latest only, as one */
   CHECK(d3d12_present_show(p) && s_fe.handed == 2 && t && s_fe.texture == t->resource);
   /* another device's interface refused */
   {
      struct retro_hw_render_interface_d3d12 other = iface;
      other.device = NULL;
      CHECK(!d3d12_present_set_interface(p, &other));
      CHECK(d3d12_present_set_interface(p, &iface));
   }
   /* many frames from a thread of their own, shown as they come: the
    * interface called only here, the fence values only ever rising */
   {
      HANDLE th;
      UINT64 last = s_fe.value;
      unsigned rising = 1;
      s_p = p;
      s_present_rtv = slot;
      s_published = s_taken = 0;
      th = CreateThread(NULL, 0, present_thread, NULL, 0, NULL);
      CHECK(th != NULL);
      while (th && WaitForSingleObject(th, 0) == WAIT_TIMEOUT)
      {
         const LONG seen = s_published;
         if (seen > s_taken)
         {
            CHECK(d3d12_present_show(p));
            rising &= s_fe.value > last;
            last = s_fe.value;
            s_taken = seen;
         }
         Sleep(0);
      }
      if (th)
         CloseHandle(th);
      d3d12_present_show(p);
      printf("d3d12: %ld frames published from the GPU thread, %u handed over, none from another thread: %s\n",
            (long)s_published, s_fe.handed, s_fe.other_thread ? "NO" : "yes");
      CHECK(s_published == PRESENT_FRAMES && rising && s_fe.other_thread == 0 && s_fe.handed > 2);
   }
   s_fe.handed = 0;
   d3d12_device_wait(s_d, d3d12_device_submit(s_d));
   d3d12_present_free(p);
   /* the frontend left pointing at nothing */
   CHECK(s_fe.handed == 1 && s_fe.texture == NULL);
   d3d12_device_wait(s_d, d3d12_device_submit(s_d));
   d3d12_slot_free(s_d, D3D12_HEAP_RTV, slot);
}

int main(void)
{
   const int hardware = getenv("D3D12_TEST_HARDWARE") != NULL;
   HMODULE d3d12 = LoadLibraryA("d3d12.dll"), dxgi = LoadLibraryA("dxgi.dll");
   pfn_create_factory create_factory = dxgi
      ? (pfn_create_factory)(void (*)(void))GetProcAddress(dxgi, "CreateDXGIFactory1") : NULL;
   pfn_create_device create_device = d3d12
      ? (pfn_create_device)(void (*)(void))GetProcAddress(d3d12, "D3D12CreateDevice") : NULL;
   IDXGIFactory4 *factory = NULL;
   IUnknown *adapter = NULL;
   D3D12_COMMAND_QUEUE_DESC qd;
   if (!create_factory || !create_device || FAILED(create_factory(&IID_IDXGIFactory4, (void **)&factory)))
   {
      printf("FAIL: no Direct3D 12 runtime\n");
      return 1;
   }
   if (!hardware)
      IDXGIFactory4_EnumWarpAdapter(factory, &IID_IUnknown, (void **)&adapter);
   if (FAILED(create_device(adapter, D3D_FEATURE_LEVEL_11_0, &IID_ID3D12Device, (void **)&s_dev)))
   {
      printf("FAIL: no Direct3D 12 device\n");
      return 1;
   }
   if (adapter)
      IUnknown_Release(adapter);
   IDXGIFactory4_Release(factory);
   memset(&qd, 0, sizeof(qd));
   qd.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
   if (FAILED(ID3D12Device_CreateCommandQueue(s_dev, &qd, &IID_ID3D12CommandQueue, (void **)&s_queue)))
   {
      printf("FAIL: no queue\n");
      return 1;
   }
   s_d = d3d12_device_new(s_dev, s_queue, UPLOAD_BYTES, VIEW_RING, SAMPLER_RING, 256, TARGETS, 32);
   CHECK(s_d != NULL);
   if (s_d)
   {
      test_submits();
      test_upload_ring();
      test_tables();
      test_slots();
      test_release();
      test_shaders();
      if (s_pso)
         test_draw_base();
      test_present();
      s_failures += d3d12_buffer_tests(s_dev, s_d, s_pso ? query_draw : NULL);
      s_failures += d3d12_state_tests(s_d);
      s_failures += d3d12_texture_tests(s_d);
      s_failures += d3d12_copy_tests(s_d);
      {
         ID3D12Resource *vb = buffer_make(D3D12_HEAP_TYPE_UPLOAD, 8192, D3D12_RESOURCE_STATE_GENERIC_READ);
         CHECK(vb != NULL);
         if (vb)
         {
            s_failures += d3d12_bind_tests(s_d, vb);
            ID3D12Resource_Release(vb);
         }
      }
      s_failures += d3d12_motion_tests(s_d);
      d3d12_texture_free(s_d, &s_query_rt);
      if (s_query_rtv != ~0u)
         d3d12_slot_free(s_d, D3D12_HEAP_RTV, s_query_rtv);
      if (s_pso)
         ID3D12PipelineState_Release(s_pso);
      d3d12_shader_free(&s_vs_dxil);
      d3d12_shader_free(&s_ps_dxil);
      d3d12_device_free(s_d);
   }
   ID3D12CommandQueue_Release(s_queue);
   ID3D12Device_Release(s_dev);
   printf(s_failures ? "d3d12_device_test: %d failure(s)\n" : "d3d12_device_test: all passed\n", s_failures);
   return s_failures ? 1 : 0;
}
