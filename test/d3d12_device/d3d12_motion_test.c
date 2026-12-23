/* The temporal upscaler's motion vector pass on Direct3D 12 (d3d12_motion.c)
 * and the vertex stage's motion variant it draws with (glsl_motion.c):
 *  - the variant: the shader's main renamed and called from a new one, its
 *    two outputs at the locations after the shader's own; none made of a
 *    source without a main, with no locations left, or without the room;
 *  - a triangle drawn into a scene's depth through what a draw binds
 *    (d3d12_bind), recorded and drawn again by the pass three frames: the
 *    first with no frame before stands still, the second moved right by a
 *    quarter of clip space has every pixel it covers pointing 8 pixels left
 *    and none outside it, the third moved up points 8 pixels down (y down,
 *    as the frontend reads them); the depth handed over beside them is the
 *    scene's, both in the states and formats handed over;
 *  - where a draw's vertices go in the history: Direct3D's vertex and
 *    instance ids count from the draw's own first vertex, base vertex and
 *    instance, so with the constants d3d12_motion_push makes the places a
 *    draw from vertex 3 of 2 instances from instance 2 takes are its first
 *    six, as an indexed one's from base vertex 3 its first three.
 * C89. */

#define COBJMACROS
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <d3d12.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "Cafe/HW/Latte/Renderer/D3D12/d3d12_motion.h"

static int s_fails;
#define MCHECK(x) do { if (!(x)) { printf("%s:%d: CHECK(%s)\n", __FILE__, __LINE__, #x); s_fails++; } } while (0)

static d3d12_device *s_d;

#define SIZE 64u
#define PLACES 4096u

static const char s_vs[] =
   "#version 450\n"
   "layout(location = 0) in vec2 pos;\n"
   "layout(location = 2) out vec4 v_colour;\n"
   "layout(binding = 0, std140) uniform Vars { vec4 offset; } u;\n"
   "void main()\n"
   "{\n"
   "   gl_Position = vec4(pos + u.offset.xy, 0.5, 1.0);\n"
   "   v_colour = vec4(1.0);\n"
   "}\n";

static void test_variant(void)
{
   char out[GLSL_MOTION_ROOM(sizeof(s_vs))];
   char small[64];
   unsigned location = 99;
   size_t n = glsl_motion_variant(s_vs, sizeof(s_vs) - 1, out, sizeof(out), &location);
   MCHECK(n > sizeof(s_vs) && n == strlen(out));
   MCHECK(location == 3);
   MCHECK(strstr(out, "void motion_main()") != NULL);
   MCHECK(strstr(out, "void main()") > strstr(out, "void motion_main()"));
   MCHECK(strstr(out, "layout(location = 3) out vec4 motion_cur;") != NULL);
   MCHECK(strstr(out, "layout(location = 4) out vec4 motion_was;") != NULL);
   MCHECK(strstr(out, "binding = 7, std430) buffer MotionHistory") != NULL);
   /* none: no main, no room, no locations left */
   MCHECK(!glsl_motion_variant("#version 450\nvoid f() {}\n", 25, out, sizeof(out), &location));
   MCHECK(!glsl_motion_variant(s_vs, sizeof(s_vs) - 1, small, sizeof(small), &location));
   {
      static const char last[] = "#version 450\nlayout(location = 18) out vec4 x;\nvoid main()\n{\n   x = vec4(0.0);\n}\n";
      MCHECK(!glsl_motion_variant(last, sizeof(last) - 1, out, sizeof(out), &location));
   }
   /* the pixel stages: one for every location the variants may have */
   MCHECK(glsl_motion_pixel(GLSL_MOTION_LOCATIONS - 2, out, sizeof(out)) > 0);
   MCHECK(!glsl_motion_pixel(GLSL_MOTION_LOCATIONS - 1, out, sizeof(out)));
   MCHECK(!glsl_motion_pixel(0, small, sizeof(small)));
}

static void readback_buffer(ID3D12Resource *src, D3D12_RESOURCE_STATES state, uint32_t size, void *out)
{
   D3D12_HEAP_PROPERTIES hp;
   D3D12_RESOURCE_DESC rd;
   D3D12_RESOURCE_BARRIER b;
   ID3D12Resource *rb = NULL;
   void *m = NULL;
   memset(&hp, 0, sizeof(hp));
   hp.Type = D3D12_HEAP_TYPE_READBACK;
   memset(&rd, 0, sizeof(rd));
   rd.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
   rd.Width = size;
   rd.Height = 1;
   rd.DepthOrArraySize = 1;
   rd.MipLevels = 1;
   rd.SampleDesc.Count = 1;
   rd.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
   memset(out, 0xEE, size);
   if (FAILED(ID3D12Device_CreateCommittedResource(d3d12_device_get(s_d), &hp, D3D12_HEAP_FLAG_NONE, &rd,
         D3D12_RESOURCE_STATE_COPY_DEST, NULL, &IID_ID3D12Resource, (void **)&rb)))
      return;
   memset(&b, 0, sizeof(b));
   b.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
   b.Transition.pResource = src;
   b.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
   b.Transition.StateBefore = state;
   b.Transition.StateAfter = D3D12_RESOURCE_STATE_COPY_SOURCE;
   ID3D12GraphicsCommandList_ResourceBarrier(d3d12_device_list(s_d), 1, &b);
   ID3D12GraphicsCommandList_CopyBufferRegion(d3d12_device_list(s_d), rb, 0, src, 0, size);
   b.Transition.StateBefore = D3D12_RESOURCE_STATE_COPY_SOURCE;
   b.Transition.StateAfter = state;
   ID3D12GraphicsCommandList_ResourceBarrier(d3d12_device_list(s_d), 1, &b);
   d3d12_device_wait(s_d, d3d12_device_submit(s_d));
   if (SUCCEEDED(ID3D12Resource_Map(rb, 0, NULL, &m)))
   {
      memcpy(out, m, size);
      ID3D12Resource_Unmap(rb, 0, NULL);
   }
   ID3D12Resource_Release(rb);
}

static float half_to_float(uint16_t h)
{
   const int e = (h >> 10) & 31, f = h & 1023;
   float v = e ? (float)(1024 + f) / 1024.0f : (float)f / 1024.0f;
   int i;
   for (i = e ? e : 1; i < 15; i++)
      v *= 0.5f;
   for (i = 15; i < e; i++)
      v *= 2.0f;
   return (h & 0x8000) ? -v : v;
}

/* a texture's mip 0 read back as rows of @texel octets into @out */
static bool read_texture(d3d12_texture *t, unsigned texel, unsigned char *out)
{
   d3d12_readback_pool pool;
   d3d12_readback r;
   const unsigned char *p;
   uint32_t pitch, y;
   bool ok = false;
   d3d12_readback_pool_init(&pool);
   if (d3d12_readback_start(s_d, &pool, &r, t, 0, 0))
   {
      p = (const unsigned char *)d3d12_readback_data(s_d, &pool, &r, &pitch, true);
      if (p)
      {
         for (y = 0; y < t->height; y++)
            memcpy(out + y * t->width * texel, p + y * pitch, t->width * texel);
         ok = true;
      }
      d3d12_readback_release(&pool, &r);
   }
   d3d12_readback_pool_free(s_d, &pool);
   return ok;
}

struct scene
{
   d3d12_motion *m;
   d3d12_binds b;
   d3d12_texture depth;
   D3D12_CPU_DESCRIPTOR_HANDLE dsv;
   ID3D12PipelineState *pso, *motion;
   ID3D12Resource *vb;
   d3d12_pipeline_state state;
};

static const float s_tri[] = { -0.5f, -0.5f, 0.5f, -0.5f, 0.0f, 0.5f };

/* The triangle moved by @dx, @dy drawn into the scene's depth, recorded,
 * and the pass run into @slot */
static bool frame(struct scene *sc, float dx, float dy, uint32_t first, int32_t prev, unsigned slot,
      struct retro_hw_upscaler_image *vectors, struct retro_hw_upscaler_image *depth)
{
   float vars[4];
   const D3D12_CPU_DESCRIPTOR_HANDLE none = { 0 };
   D3D12_VIEWPORT vp;
   D3D12_RECT rect;
   d3d12_upload u;
   struct glsl_motion_push push;
   vars[0] = dx;
   vars[1] = dy;
   vars[2] = vars[3] = 0.0f;
   d3d12_motion_begin_frame(sc->m);
   d3d12_texture_clear_depth(s_d, &sc->depth, 0, 0, true, false, 1.0f, 0);
   d3d12_texture_transition(s_d, &sc->depth, 0, 1, 0, 1, D3D12_RESOURCE_STATE_DEPTH_WRITE);
   if (!d3d12_upload_alloc(s_d, 256, 256, &u))
      return false;
   memcpy(u.cpu, vars, sizeof(vars));
   d3d12_bind_reset(&sc->b);
   d3d12_bind_pipeline(&sc->b, sc->pso, D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
   d3d12_bind_vertex_buffer(&sc->b, 0, ID3D12Resource_GetGPUVirtualAddress(sc->vb), 256, 8);
   d3d12_bind_constants(&sc->b, D3D12_STAGE_VERTEX, u.gpu);
   d3d12_bind_target(&sc->b, 0, none);
   d3d12_bind_depth_target(&sc->b, sc->dsv);
   vp.TopLeftX = vp.TopLeftY = 0.0f;
   vp.Width = vp.Height = (float)SIZE;
   vp.MinDepth = 0.0f;
   vp.MaxDepth = 1.0f;
   rect.left = rect.top = 0;
   rect.right = rect.bottom = SIZE;
   d3d12_bind_viewport(&sc->b, &vp, &rect);
   if (!d3d12_bind_flush(&sc->b))
      return false;
   ID3D12GraphicsCommandList_DrawInstanced(d3d12_device_list(s_d), 3, 1, 0, 0);
   d3d12_motion_push(&push, first, prev, 3, 0, 0);
   MCHECK(d3d12_motion_record(sc->m, &sc->b, sc->motion, 3, 1, 0, 0, &push));
   MCHECK(d3d12_motion_draws(sc->m) == 1);
   return d3d12_motion_run(sc->m, &sc->depth, sc->dsv, SIZE, SIZE, slot, vectors, depth);
}

/* The vectors of @slot at pixel @x, @y */
static void vector_at(const unsigned char *px, unsigned x, unsigned y, float *vx, float *vy)
{
   uint16_t h[2];
   memcpy(h, px + (y * SIZE + x) * 4, 4);
   *vx = half_to_float(h[0]);
   *vy = half_to_float(h[1]);
}

static int close_to(float a, float b)
{
   return a > b - 0.01f && a < b + 0.01f;
}

/* every pixel's vector (@vx, @vy) where covered (both frames' triangles
 * cover the centre), none at the corners */
static void check_vectors(struct scene *sc, unsigned slot, float vx, float vy, const char *what)
{
   static unsigned char px[SIZE * SIZE * 4];
   float x, y;
   MCHECK(read_texture(d3d12_motion_target(sc->m, slot, false), 4, px));
   vector_at(px, SIZE / 2, SIZE / 2, &x, &y);
   printf("d3d12_motion: %s: the centre's vector %g, %g\n", what, x, y);
   MCHECK(close_to(x, vx) && close_to(y, vy));
   vector_at(px, SIZE / 2 + 3, SIZE / 2 - 4, &x, &y);
   MCHECK(close_to(x, vx) && close_to(y, vy));
   vector_at(px, 1, 1, &x, &y);
   MCHECK(x == 0.0f && y == 0.0f);
   vector_at(px, SIZE - 2, SIZE - 2, &x, &y);
   MCHECK(x == 0.0f && y == 0.0f);
}

static void test_pass(void)
{
   struct scene sc;
   d3d12_shader_scratch scratch;
   d3d12_shader vs, variant;
   char err[512];
   char room[GLSL_MOTION_ROOM(sizeof(s_vs))];
   unsigned location = 0;
   size_t n;
   struct retro_hw_upscaler_image vectors, depth;
   memset(&sc, 0, sizeof(sc));
   memset(&scratch, 0, sizeof(scratch));
   memset(&vs, 0, sizeof(vs));
   memset(&variant, 0, sizeof(variant));
   sc.m = d3d12_motion_new(s_d, PLACES);
   MCHECK(sc.m != NULL);
   if (!sc.m)
      return;
   MCHECK(d3d12_motion_pixel(sc.m, 0) && d3d12_motion_pixel(sc.m, GLSL_MOTION_LOCATIONS - 2));
   MCHECK(!d3d12_motion_pixel(sc.m, GLSL_MOTION_LOCATIONS - 1));
   d3d12_bind_init(&sc.b, s_d);
   MCHECK(d3d12_shader_make(&vs, D3D12_STAGE_VERTEX, s_vs, sizeof(s_vs) - 1, &scratch, err, sizeof(err)));
   n = glsl_motion_variant(s_vs, sizeof(s_vs) - 1, room, sizeof(room), &location);
   MCHECK(n && d3d12_shader_make(&variant, D3D12_STAGE_VERTEX, room, n, &scratch, err, sizeof(err)));
   if (!n || !variant.code)
      printf("d3d12_motion: the variant: %s\n", err);
   d3d12_shader_scratch_free(&scratch);
   /* the scene's pipeline: depth only, written where nearer */
   d3d12_pipeline_state_init(&sc.state);
   sc.state.elements[0].SemanticName = "TEXCOORD";
   sc.state.elements[0].Format = DXGI_FORMAT_R32G32_FLOAT;
   sc.state.elements[0].InputSlotClass = D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA;
   sc.state.element_count = 1;
   sc.state.depth.DepthEnable = TRUE;
   sc.state.depth.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ALL;
   sc.state.depth.DepthFunc = D3D12_COMPARISON_FUNC_LESS;
   sc.state.depth_format = DXGI_FORMAT_D32_FLOAT;
   sc.state.raster.DepthBias = 4;
   sc.pso = d3d12_pipeline_make(s_d, &sc.state, &vs, NULL, NULL, NULL);
   MCHECK(sc.pso != NULL);
   {
      d3d12_pipeline_state ms;
      d3d12_motion_pipeline_state(&ms, &sc.state);
      /* the scene's surface passes again: equal, no bias, nothing written */
      MCHECK(ms.depth.DepthFunc == D3D12_COMPARISON_FUNC_LESS_EQUAL);
      MCHECK(ms.depth.DepthWriteMask == D3D12_DEPTH_WRITE_MASK_ZERO && !ms.raster.DepthBias);
      MCHECK(ms.targets[0] == D3D12_MOTION_VECTOR_FORMAT && ms.depth_format == DXGI_FORMAT_D32_FLOAT);
      sc.motion = d3d12_pipeline_make(s_d, &ms, &variant, NULL, d3d12_motion_pixel(sc.m, location), NULL);
      MCHECK(sc.motion != NULL);
   }
   {
      D3D12_HEAP_PROPERTIES hp;
      D3D12_RESOURCE_DESC rd;
      void *m = NULL;
      memset(&hp, 0, sizeof(hp));
      hp.Type = D3D12_HEAP_TYPE_UPLOAD;
      memset(&rd, 0, sizeof(rd));
      rd.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
      rd.Width = 256;
      rd.Height = 1;
      rd.DepthOrArraySize = 1;
      rd.MipLevels = 1;
      rd.SampleDesc.Count = 1;
      rd.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
      if (SUCCEEDED(ID3D12Device_CreateCommittedResource(d3d12_device_get(s_d), &hp, D3D12_HEAP_FLAG_NONE, &rd,
            D3D12_RESOURCE_STATE_GENERIC_READ, NULL, &IID_ID3D12Resource, (void **)&sc.vb))
            && SUCCEEDED(ID3D12Resource_Map(sc.vb, 0, NULL, &m)))
      {
         memset(m, 0, 256);
         memcpy(m, s_tri, sizeof(s_tri));
         ID3D12Resource_Unmap(sc.vb, 0, NULL);
      }
   }
   MCHECK(d3d12_texture_make(s_d, &sc.depth, D3D12_DIM_2D, DXGI_FORMAT_R32_TYPELESS, SIZE, SIZE, 1, 1, D3D12_TEXTURE_TARGET));
   sc.dsv = d3d12_texture_dsv(s_d, &sc.depth, 0, 0, 1);
   if (!sc.pso || !sc.motion || !sc.vb || !sc.dsv.ptr)
      goto done;

   /* the first frame: none before it, standing still */
   MCHECK(frame(&sc, 0.0f, 0.0f, 0, -1, 0, &vectors, &depth));
   check_vectors(&sc, 0, 0.0f, 0.0f, "no frame before");
   /* what is handed over */
   MCHECK(vectors.image == (uint64_t)(uintptr_t)d3d12_motion_target(sc.m, 0, false)->resource);
   MCHECK(vectors.format == (unsigned)DXGI_FORMAT_R16G16_FLOAT && vectors.width == SIZE && vectors.height == SIZE);
   MCHECK(vectors.state == (unsigned)(D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE | D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE));
   MCHECK(depth.image == (uint64_t)(uintptr_t)d3d12_motion_target(sc.m, 0, true)->resource);
   MCHECK(depth.format == (unsigned)DXGI_FORMAT_R32_FLOAT && depth.state == vectors.state);
   {
      static unsigned char px[SIZE * SIZE * 4];
      float z;
      MCHECK(read_texture(d3d12_motion_target(sc.m, 0, true), 4, px));
      memcpy(&z, px + (SIZE / 2 * SIZE + SIZE / 2) * 4, 4);
      MCHECK(z > 0.49f && z < 0.51f);
      memcpy(&z, px + 4 * 4, 4);
      MCHECK(z == 1.0f);
   }
   /* moved right a quarter of clip space: 8 pixels; then up */
   MCHECK(frame(&sc, 0.25f, 0.0f, 1024, 0, 1, &vectors, &depth));
   check_vectors(&sc, 1, -8.0f, 0.0f, "moved right");
   MCHECK(frame(&sc, 0.25f, 0.25f, 0, 1024, 2, &vectors, &depth));
   check_vectors(&sc, 2, 0.0f, 8.0f, "moved up");
   /* the slots' targets kept: the first again */
   MCHECK(frame(&sc, 0.25f, 0.25f, 1024, 0, 0, &vectors, &depth));
   check_vectors(&sc, 0, 0.0f, 0.0f, "standing");

done:
   d3d12_device_wait(s_d, d3d12_device_submit(s_d));
   if (sc.pso)
      ID3D12PipelineState_Release(sc.pso);
   if (sc.motion)
      ID3D12PipelineState_Release(sc.motion);
   if (sc.vb)
      ID3D12Resource_Release(sc.vb);
   d3d12_texture_free(s_d, &sc.depth);
   d3d12_shader_free(&vs);
   d3d12_shader_free(&variant);
   d3d12_motion_free(sc.m);
   d3d12_device_wait(s_d, d3d12_device_submit(s_d));
}

/* The places a draw's vertices take in the history: drawn by the variant
 * alone (no target), its history read back */
static const char s_points[] =
   "#version 450\n"
   "layout(location = 0) in vec2 pos;\n"
   "void main()\n"
   "{\n"
   "   gl_Position = vec4(pos, 0.5, 1.0);\n"
   "}\n";

static void test_places(void)
{
   static float hist[64 * 4];
   d3d12_motion *m = d3d12_motion_new(s_d, 64);
   d3d12_shader_scratch scratch;
   d3d12_shader variant;
   d3d12_pipeline_state st;
   ID3D12PipelineState *pso = NULL;
   ID3D12Resource *vb = NULL;
   char room[GLSL_MOTION_ROOM(sizeof(s_points))];
   char err[512];
   unsigned location = 0, i, pass;
   size_t n;
   memset(&scratch, 0, sizeof(scratch));
   memset(&variant, 0, sizeof(variant));
   MCHECK(m != NULL);
   if (!m)
      return;
   n = glsl_motion_variant(s_points, sizeof(s_points) - 1, room, sizeof(room), &location);
   MCHECK(location == 0);
   MCHECK(n && d3d12_shader_make(&variant, D3D12_STAGE_VERTEX, room, n, &scratch, err, sizeof(err)));
   d3d12_shader_scratch_free(&scratch);
   d3d12_pipeline_state_init(&st);
   st.elements[0].SemanticName = "TEXCOORD";
   st.elements[0].Format = DXGI_FORMAT_R32G32_FLOAT;
   st.elements[0].InputSlotClass = D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA;
   st.element_count = 1;
   st.topology = D3D12_PRIMITIVE_TOPOLOGY_TYPE_POINT;
   pso = d3d12_pipeline_make(s_d, &st, &variant, NULL, NULL, NULL);
   MCHECK(pso != NULL);
   {
      D3D12_HEAP_PROPERTIES hp;
      D3D12_RESOURCE_DESC rd;
      void *mem = NULL;
      memset(&hp, 0, sizeof(hp));
      hp.Type = D3D12_HEAP_TYPE_UPLOAD;
      memset(&rd, 0, sizeof(rd));
      rd.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
      rd.Width = 256;
      rd.Height = 1;
      rd.DepthOrArraySize = 1;
      rd.MipLevels = 1;
      rd.SampleDesc.Count = 1;
      rd.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
      if (SUCCEEDED(ID3D12Device_CreateCommittedResource(d3d12_device_get(s_d), &hp, D3D12_HEAP_FLAG_NONE, &rd,
            D3D12_RESOURCE_STATE_GENERIC_READ, NULL, &IID_ID3D12Resource, (void **)&vb))
            && SUCCEEDED(ID3D12Resource_Map(vb, 0, NULL, &mem)))
      {
         /* six vertices, x = their number; an index buffer of 0, 1, 2 after */
         float v[12];
         uint16_t idx[4] = { 0, 1, 2, 0 };
         for (i = 0; i < 6; i++)
         {
            v[i * 2] = (float)(i + 1) * 0.1f;
            v[i * 2 + 1] = 0.0f;
         }
         memcpy(mem, v, sizeof(v));
         memcpy((char *)mem + 128, idx, sizeof(idx));
         ID3D12Resource_Unmap(vb, 0, NULL);
      }
   }
   if (!pso || !vb)
      goto done;
   for (pass = 0; pass < 2; pass++)
   {
      ID3D12GraphicsCommandList *l;
      D3D12_VERTEX_BUFFER_VIEW vbv;
      D3D12_INDEX_BUFFER_VIEW ibv;
      D3D12_CPU_DESCRIPTOR_HANDLE uavs[D3D12_BIND_UAVS];
      D3D12_GPU_DESCRIPTOR_HANDLE table;
      D3D12_RESOURCE_BARRIER clear;
      struct glsl_motion_push push;
      static const float zero[64 * 4];
      d3d12_upload u;
      /* the history zeroed, through the upload ring */
      MCHECK(d3d12_upload_alloc(s_d, sizeof(zero), 16, &u));
      memcpy(u.cpu, zero, sizeof(zero));
      l = d3d12_device_list(s_d);
      memset(&clear, 0, sizeof(clear));
      clear.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
      clear.Transition.pResource = d3d12_motion_history(m);
      clear.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
      clear.Transition.StateBefore = D3D12_RESOURCE_STATE_UNORDERED_ACCESS;
      clear.Transition.StateAfter = D3D12_RESOURCE_STATE_COPY_DEST;
      ID3D12GraphicsCommandList_ResourceBarrier(l, 1, &clear);
      ID3D12GraphicsCommandList_CopyBufferRegion(l, d3d12_motion_history(m), 0, u.buffer, u.offset, sizeof(zero));
      clear.Transition.StateBefore = D3D12_RESOURCE_STATE_COPY_DEST;
      clear.Transition.StateAfter = D3D12_RESOURCE_STATE_UNORDERED_ACCESS;
      ID3D12GraphicsCommandList_ResourceBarrier(l, 1, &clear);
      /* (the pass's own view of it, as its run binds it) */
      for (i = 0; i < D3D12_BIND_UAVS; i++)
         uavs[i] = d3d12_null_uav(s_d);
      {
         D3D12_UNORDERED_ACCESS_VIEW_DESC desc;
         const uint32_t slot = d3d12_slot_alloc(s_d, D3D12_HEAP_VIEWS);
         memset(&desc, 0, sizeof(desc));
         desc.Format = DXGI_FORMAT_R32_TYPELESS;
         desc.ViewDimension = D3D12_UAV_DIMENSION_BUFFER;
         desc.Buffer.NumElements = 64 * 4;
         desc.Buffer.Flags = D3D12_BUFFER_UAV_FLAG_RAW;
         ID3D12Device_CreateUnorderedAccessView(d3d12_device_get(s_d), d3d12_motion_history(m), NULL, &desc,
               d3d12_slot_cpu(s_d, D3D12_HEAP_VIEWS, slot));
         uavs[GLSL_MOTION_HISTORY_BINDING] = d3d12_slot_cpu(s_d, D3D12_HEAP_VIEWS, slot);
         MCHECK(d3d12_table(s_d, D3D12_TABLE_VIEWS, uavs, D3D12_BIND_UAVS, &table));
         d3d12_slot_free(s_d, D3D12_HEAP_VIEWS, slot);
      }
      l = d3d12_device_list(s_d);
      ID3D12GraphicsCommandList_SetGraphicsRootSignature(l, d3d12_device_root_signature(s_d));
      ID3D12GraphicsCommandList_SetPipelineState(l, pso);
      ID3D12GraphicsCommandList_SetGraphicsRootDescriptorTable(l, D3D12_ROOT_UAVS, table);
      ID3D12GraphicsCommandList_IASetPrimitiveTopology(l, D3D_PRIMITIVE_TOPOLOGY_POINTLIST);
      vbv.BufferLocation = ID3D12Resource_GetGPUVirtualAddress(vb);
      vbv.SizeInBytes = 48;
      vbv.StrideInBytes = 8;
      ID3D12GraphicsCommandList_IASetVertexBuffers(l, 0, 1, &vbv);
      if (!pass)
      {
         /* from vertex 3, 3 vertices, 2 instances from instance 2: places 0 to 5 */
         d3d12_motion_push(&push, 0, -1, 3, 3, 2);
         ID3D12GraphicsCommandList_SetGraphicsRoot32BitConstants(l, D3D12_ROOT_MOTION, D3D12_ROOT_MOTION_WORDS, &push, 0);
         ID3D12GraphicsCommandList_DrawInstanced(l, 3, 2, 3, 2);
      }
      else
      {
         /* indexed from base vertex 3: places 0 to 2 */
         ibv.BufferLocation = ID3D12Resource_GetGPUVirtualAddress(vb) + 128;
         ibv.SizeInBytes = 8;
         ibv.Format = DXGI_FORMAT_R16_UINT;
         ID3D12GraphicsCommandList_IASetIndexBuffer(l, &ibv);
         d3d12_motion_push(&push, 0, -1, 3, 3, 0);
         ID3D12GraphicsCommandList_SetGraphicsRoot32BitConstants(l, D3D12_ROOT_MOTION, D3D12_ROOT_MOTION_WORDS, &push, 0);
         ID3D12GraphicsCommandList_DrawIndexedInstanced(l, 3, 1, 0, 3, 0);
      }
      d3d12_device_forget_bindings(s_d);
      readback_buffer(d3d12_motion_history(m), D3D12_RESOURCE_STATE_UNORDERED_ACCESS, sizeof(hist), hist);
      /* each place the position of the vertex drawn there: x 0.4, 0.5, 0.6
       * (vertices 3 to 5) for each instance, w 1; nothing past them */
      for (i = 0; i < 12; i++)
      {
         const unsigned at = i % 3;
         const int written = pass ? i < 3 : i < 6;
         if (written)
         {
            MCHECK(close_to(hist[i * 4], 0.1f * (float)(at + 4)) && hist[i * 4 + 3] == 1.0f);
            if (!close_to(hist[i * 4], 0.1f * (float)(at + 4)) || hist[i * 4 + 3] != 1.0f)
               printf("d3d12_motion: %s place %u: %g %g %g %g\n", pass ? "indexed" : "instanced", i, hist[i * 4],
                     hist[i * 4 + 1], hist[i * 4 + 2], hist[i * 4 + 3]);
         }
         else
            MCHECK(hist[i * 4 + 3] == 0.0f);
      }
   }
done:
   d3d12_device_wait(s_d, d3d12_device_submit(s_d));
   if (pso)
      ID3D12PipelineState_Release(pso);
   if (vb)
      ID3D12Resource_Release(vb);
   d3d12_shader_free(&variant);
   d3d12_motion_free(m);
   d3d12_device_wait(s_d, d3d12_device_submit(s_d));
}

int d3d12_motion_tests(d3d12_device *d)
{
   s_d = d;
   test_variant();
   test_pass();
   test_places();
   printf("d3d12_motion: %s\n", s_fails ? "FAILED" : "passed");
   return s_fails;
}
