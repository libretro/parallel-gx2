/* The Direct3D 12 renderer's state translation (d3d12_state.c):
 *  - every description is Direct3D 11's (d3d11_state.c), field for field,
 *    for every blend factor in every slot, op, comparison, stencil op,
 *    filter, address mode, cull, winding, bias and vertex format;
 *  - Direct3D 12 makes pipelines of them under the device's root
 *    signature: every factor and op blending, every comparison and stencil
 *    op with a depth-stencil target, every rasterizer case, every vertex
 *    format at the odd offsets Latte's attributes have, and each primitive
 *    type; samplers of every filter and address mode, made once for each
 *    description in the sampler cache and none past the heap;
 *  - pipelines made on threads of their own, as the renderer's compile
 *    threads make them.
 * C89. */

#define COBJMACROS
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <d3d12.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "Cafe/HW/Latte/Renderer/D3D12/d3d12_state.h"

static int s_fails;
#define SCHECK(x) do { if (!(x)) { printf("%s:%d: CHECK(%s)\n", __FILE__, __LINE__, #x); s_fails++; } } while (0)

static d3d12_device *s_d;
static d3d12_shader s_vs, s_vs_attr, s_ps;
static unsigned s_made, s_refused;

static const char s_vs_src[] =
   "#version 450\n"
   "layout(location = 0) in vec2 pos;\n"
   "void main()\n"
   "{\n"
   "   gl_Position = vec4(pos, 0.5, 1.0);\n"
   "}\n";
/* a vertex stage reading one attribute as the decompiler does: raw integers */
static const char s_vs_attr_src[] =
   "#version 450\n"
   "layout(location = 0) in uvec4 attr;\n"
   "void main()\n"
   "{\n"
   "   gl_Position = vec4(attr) * 0.0;\n"
   "}\n";
static const char s_ps_src[] =
   "#version 450\n"
   "layout(location = 0) out vec4 o;\n"
   "void main()\n"
   "{\n"
   "   o = vec4(1.0);\n"
   "}\n";

static const VkBlendFactor s_factors[] = { VK_BLEND_FACTOR_ZERO, VK_BLEND_FACTOR_ONE, VK_BLEND_FACTOR_SRC_COLOR,
   VK_BLEND_FACTOR_ONE_MINUS_SRC_COLOR, VK_BLEND_FACTOR_DST_COLOR, VK_BLEND_FACTOR_ONE_MINUS_DST_COLOR,
   VK_BLEND_FACTOR_SRC_ALPHA, VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA, VK_BLEND_FACTOR_DST_ALPHA,
   VK_BLEND_FACTOR_ONE_MINUS_DST_ALPHA, VK_BLEND_FACTOR_CONSTANT_COLOR, VK_BLEND_FACTOR_ONE_MINUS_CONSTANT_COLOR,
   VK_BLEND_FACTOR_CONSTANT_ALPHA, VK_BLEND_FACTOR_ONE_MINUS_CONSTANT_ALPHA, VK_BLEND_FACTOR_SRC_ALPHA_SATURATE,
   VK_BLEND_FACTOR_SRC1_COLOR, VK_BLEND_FACTOR_ONE_MINUS_SRC1_COLOR, VK_BLEND_FACTOR_SRC1_ALPHA,
   VK_BLEND_FACTOR_ONE_MINUS_SRC1_ALPHA };
#define FACTORS (sizeof(s_factors) / sizeof(s_factors[0]))
static const VkBlendOp s_ops[] = { VK_BLEND_OP_ADD, VK_BLEND_OP_SUBTRACT, VK_BLEND_OP_REVERSE_SUBTRACT,
   VK_BLEND_OP_MIN, VK_BLEND_OP_MAX };

static void made(ID3D12PipelineState *pso, HRESULT hr, const char *what, unsigned a, unsigned b)
{
   if (pso)
   {
      s_made++;
      ID3D12PipelineState_Release(pso);
      return;
   }
   s_refused++;
   printf("FAIL: %s %u %u: pipeline refused (0x%08lx)\n", what, a, b, (unsigned long)hr);
}

static void base_state(d3d12_pipeline_state *s)
{
   d3d12_pipeline_state_init(s);
   s->targets[0] = DXGI_FORMAT_R8G8B8A8_UNORM;
   s->elements[0].SemanticName = "TEXCOORD";
   s->elements[0].Format = DXGI_FORMAT_R32G32_FLOAT;
   s->elements[0].InputSlotClass = D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA;
   s->element_count = 1;
}

static void test_blend(void)
{
   VkPipelineColorBlendAttachmentState att[8];
   D3D11_BLEND_DESC d11;
   d3d12_pipeline_state s;
   ID3D12PipelineState *pso;
   HRESULT hr;
   unsigned i, j, k;
   for (i = 0; i < FACTORS; i++)
      for (j = 0; j < 5; j++)
      {
         const bool dual = s_factors[i] >= VK_BLEND_FACTOR_SRC1_COLOR;
         memset(att, 0, sizeof(att));
         for (k = 0; k < 8; k++)
         {
            att[k].blendEnable = k < 2 && !(dual && k);
            att[k].srcColorBlendFactor = s_factors[i];
            att[k].dstColorBlendFactor = s_factors[(i + k + 1) % FACTORS];
            att[k].srcAlphaBlendFactor = s_factors[i];
            att[k].dstAlphaBlendFactor = s_factors[(i + 3) % FACTORS];
            att[k].colorBlendOp = s_ops[j];
            att[k].alphaBlendOp = s_ops[(j + 1) % 5];
            att[k].colorWriteMask = (VkColorComponentFlags)((i + j + k) & 0xF);
         }
         base_state(&s);
         d3d12_blend_desc(&s.blend, att, (i & 1) != 0);
         d3d11_blend_desc(&d11, att, (i & 1) != 0);
         SCHECK(s.blend.AlphaToCoverageEnable == d11.AlphaToCoverageEnable
               && s.blend.IndependentBlendEnable == d11.IndependentBlendEnable);
         for (k = 0; k < 8; k++)
         {
            const D3D12_RENDER_TARGET_BLEND_DESC *t = &s.blend.RenderTarget[k];
            const D3D11_RENDER_TARGET_BLEND_DESC *o = &d11.RenderTarget[k];
            SCHECK(t->BlendEnable == o->BlendEnable && (int)t->SrcBlend == (int)o->SrcBlend
                  && (int)t->DestBlend == (int)o->DestBlend && (int)t->BlendOp == (int)o->BlendOp
                  && (int)t->SrcBlendAlpha == (int)o->SrcBlendAlpha && (int)t->DestBlendAlpha == (int)o->DestBlendAlpha
                  && (int)t->BlendOpAlpha == (int)o->BlendOpAlpha && t->RenderTargetWriteMask == o->RenderTargetWriteMask
                  && !t->LogicOpEnable);
         }
         /* (dual source wants a second output of the pixel stage: only the
          * translation for those) */
         if (dual)
            continue;
         s.targets[1] = DXGI_FORMAT_R8G8B8A8_UNORM;
         pso = d3d12_pipeline_make(s_d, &s, &s_vs, NULL, &s_ps, &hr);
         made(pso, hr, "blend", i, j);
      }
}

static void test_depth_raster(void)
{
   d3d11_vk_depth ds;
   D3D11_DEPTH_STENCIL_DESC dd;
   D3D11_RASTERIZER_DESC rd;
   d3d12_pipeline_state s;
   ID3D12PipelineState *pso;
   HRESULT hr;
   unsigned i, j;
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
         ds.front_op = (VkCompareOp)((i + j) % 8);
         ds.back_op = (VkCompareOp)((i + j + 3) % 8);
         base_state(&s);
         d3d12_depth_desc(&s.depth, &ds, 0xF0, 0x0F);
         d3d11_depth_desc(&dd, &ds, 0xF0, 0x0F);
         SCHECK(s.depth.DepthEnable == dd.DepthEnable && (int)s.depth.DepthWriteMask == (int)dd.DepthWriteMask
               && (int)s.depth.DepthFunc == (int)dd.DepthFunc && s.depth.StencilEnable == dd.StencilEnable
               && s.depth.StencilReadMask == dd.StencilReadMask && s.depth.StencilWriteMask == dd.StencilWriteMask);
         SCHECK((int)s.depth.FrontFace.StencilFailOp == (int)dd.FrontFace.StencilFailOp
               && (int)s.depth.FrontFace.StencilDepthFailOp == (int)dd.FrontFace.StencilDepthFailOp
               && (int)s.depth.FrontFace.StencilPassOp == (int)dd.FrontFace.StencilPassOp
               && (int)s.depth.FrontFace.StencilFunc == (int)dd.FrontFace.StencilFunc);
         SCHECK((int)s.depth.BackFace.StencilFailOp == (int)dd.BackFace.StencilFailOp
               && (int)s.depth.BackFace.StencilDepthFailOp == (int)dd.BackFace.StencilDepthFailOp
               && (int)s.depth.BackFace.StencilPassOp == (int)dd.BackFace.StencilPassOp
               && (int)s.depth.BackFace.StencilFunc == (int)dd.BackFace.StencilFunc);
         s.depth_format = (j & 2) ? DXGI_FORMAT_D32_FLOAT_S8X24_UINT : DXGI_FORMAT_D24_UNORM_S8_UINT;
         pso = d3d12_pipeline_make(s_d, &s, &s_vs, NULL, &s_ps, &hr);
         made(pso, hr, "depth", i, j);
      }
   /* rasterizer: cull, winding, bias, clip, fill */
   for (i = 0; i < 32; i++)
   {
      memset(&ds, 0, sizeof(ds));
      ds.cull = (VkCullModeFlags)(i & 3);
      ds.front = (i & 4) ? VK_FRONT_FACE_COUNTER_CLOCKWISE : VK_FRONT_FACE_CLOCKWISE;
      base_state(&s);
      d3d12_raster_desc(&s.raster, &ds, (i & 8) != 0, (i & 1) != 0, 3.f, 1.5f, 0.25f, (i & 2) != 0, (i & 16) != 0);
      d3d11_raster_desc(&rd, &ds, (i & 8) != 0, (i & 1) != 0, 3.f, 1.5f, 0.25f, (i & 2) != 0, (i & 16) != 0);
      SCHECK((int)s.raster.FillMode == (int)rd.FillMode && (int)s.raster.CullMode == (int)rd.CullMode
            && s.raster.FrontCounterClockwise == rd.FrontCounterClockwise && s.raster.DepthBias == rd.DepthBias
            && s.raster.DepthBiasClamp == rd.DepthBiasClamp && s.raster.SlopeScaledDepthBias == rd.SlopeScaledDepthBias
            && s.raster.DepthClipEnable == rd.DepthClipEnable);
      SCHECK(s.raster.FrontCounterClockwise == (((i & 4) != 0) != ((i & 8) != 0)));
      s.depth_format = DXGI_FORMAT_D32_FLOAT;
      pso = d3d12_pipeline_make(s_d, &s, &s_vs, NULL, &s_ps, &hr);
      made(pso, hr, "raster", i, 0);
   }
}

static void test_samplers(void)
{
   static const VkSamplerAddressMode modes[] = { VK_SAMPLER_ADDRESS_MODE_REPEAT, VK_SAMPLER_ADDRESS_MODE_MIRRORED_REPEAT,
      VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE, VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER,
      VK_SAMPLER_ADDRESS_MODE_MIRROR_CLAMP_TO_EDGE };
   static const float border[4] = { 0.25f, 0.5f, 0.75f, 1.f };
   const uint32_t slot = d3d12_slot_alloc(s_d, D3D12_HEAP_SAMPLERS);
   VkSamplerCreateInfo si;
   D3D11_SAMPLER_DESC o;
   D3D12_SAMPLER_DESC t;
   unsigned i;
   SCHECK(slot != ~0u);
   for (i = 0; i < 125; i++)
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
      si.minLod = 0.5f;
      si.maxLod = 15.f;
      d3d12_sampler_desc(&t, &si, border);
      d3d11_sampler_desc(&o, &si, border);
      SCHECK((int)t.Filter == (int)o.Filter && (int)t.AddressU == (int)o.AddressU && (int)t.AddressV == (int)o.AddressV
            && (int)t.AddressW == (int)o.AddressW && t.MipLODBias == o.MipLODBias && t.MaxAnisotropy == o.MaxAnisotropy
            && (int)t.ComparisonFunc == (int)o.ComparisonFunc && !memcmp(t.BorderColor, o.BorderColor, sizeof(t.BorderColor))
            && t.MinLOD == o.MinLOD && t.MaxLOD == o.MaxLOD);
      /* (Direct3D 12 checks a sampler where it is made: none returns an
       * error, so a refusal is the debug layer's, not seen here) */
      if (slot != ~0u)
         ID3D12Device_CreateSampler(d3d12_device_get(s_d), &t, d3d12_slot_cpu(s_d, D3D12_HEAP_SAMPLERS, slot));
   }
   d3d12_slot_free(s_d, D3D12_HEAP_SAMPLERS, slot);
   {
      /* the cache: one sampler for each description, kept */
      static d3d12_sampler_cache cache;
      D3D12_CPU_DESCRIPTOR_HANDLE a, b, c;
      unsigned made = 0;
      d3d12_sampler_cache_init(&cache, s_d);
      memset(&si, 0, sizeof(si));
      si.magFilter = VK_FILTER_LINEAR;
      d3d12_sampler_desc(&t, &si, border);
      a = d3d12_sampler_get(&cache, &t);
      b = d3d12_sampler_get(&cache, &t);
      t.MaxAnisotropy = 3;
      c = d3d12_sampler_get(&cache, &t);
      SCHECK(a.ptr && a.ptr == b.ptr && c.ptr && c.ptr != a.ptr && cache.count == 2);
      /* past the heap's samplers: none, nothing made twice */
      for (i = 1; i <= 64; i++)
      {
         t.MipLODBias = (float)i;
         made += d3d12_sampler_get(&cache, &t).ptr != 0;
      }
      SCHECK(made < 64 && cache.count == made + 2);
      t.MipLODBias = 0.0f;
      SCHECK(d3d12_sampler_get(&cache, &t).ptr != 0);
      d3d12_sampler_cache_free(&cache);
   }
}

static void test_vertex_formats(void)
{
   static const VkFormat formats[] = { VK_FORMAT_R8_UINT, VK_FORMAT_R8G8_UINT, VK_FORMAT_R8G8B8_UINT,
      VK_FORMAT_R8G8B8A8_UINT, VK_FORMAT_R16_UINT, VK_FORMAT_R16G16_UINT, VK_FORMAT_R16G16B16_UINT,
      VK_FORMAT_R16G16B16A16_UINT, VK_FORMAT_R32_UINT, VK_FORMAT_R32G32_UINT, VK_FORMAT_R32G32B32_UINT,
      VK_FORMAT_R32G32B32A32_UINT };
   static const uint32_t offsets[] = { 0, 4, 12, 28 };
   unsigned i, o;
   for (i = 0; i < sizeof(formats) / sizeof(formats[0]); i++)
      for (o = 0; o < sizeof(offsets) / sizeof(offsets[0]); o++)
      {
         VkVertexInputBindingDescription b[2];
         VkVertexInputAttributeDescription a[2];
         D3D11_INPUT_ELEMENT_DESC el[32];
         d3d12_pipeline_state s;
         ID3D12PipelineState *pso;
         HRESULT hr;
         uint32_t n, k;
         b[0].binding = 3;
         b[0].stride = 64;
         b[0].inputRate = (o & 1) ? VK_VERTEX_INPUT_RATE_INSTANCE : VK_VERTEX_INPUT_RATE_VERTEX;
         b[1].binding = 5;
         b[1].stride = 16;
         b[1].inputRate = (o & 1) ? VK_VERTEX_INPUT_RATE_VERTEX : VK_VERTEX_INPUT_RATE_INSTANCE;
         a[0].location = 0;
         a[0].binding = 3;
         a[0].format = formats[i];
         a[0].offset = offsets[o];
         a[1].location = 4;
         a[1].binding = 5;
         a[1].format = formats[(i + 5) % 12];
         a[1].offset = 0;
         base_state(&s);
         s.element_count = d3d12_input_elements(s.elements, b, 2, a, 2);
         n = d3d11_input_elements(el, b, 2, a, 2);
         SCHECK(s.element_count == n && n == 2);
         for (k = 0; k < n && k < 2; k++)
            SCHECK(!strcmp(s.elements[k].SemanticName, el[k].SemanticName)
                  && s.elements[k].SemanticIndex == el[k].SemanticIndex && s.elements[k].Format == el[k].Format
                  && s.elements[k].InputSlot == el[k].InputSlot && s.elements[k].AlignedByteOffset == el[k].AlignedByteOffset
                  && (s.elements[k].InputSlotClass == D3D12_INPUT_CLASSIFICATION_PER_INSTANCE_DATA)
                     == (el[k].InputSlotClass == D3D11_INPUT_PER_INSTANCE_DATA)
                  && s.elements[k].InstanceDataStepRate == el[k].InstanceDataStepRate);
         pso = d3d12_pipeline_make(s_d, &s, &s_vs_attr, NULL, &s_ps, &hr);
         made(pso, hr, "vertex format", i, o);
      }
}

static void test_topologies(void)
{
   static const VkPrimitiveTopology t[] = { VK_PRIMITIVE_TOPOLOGY_POINT_LIST, VK_PRIMITIVE_TOPOLOGY_LINE_LIST,
      VK_PRIMITIVE_TOPOLOGY_LINE_STRIP, VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST, VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP,
      VK_PRIMITIVE_TOPOLOGY_TRIANGLE_FAN, VK_PRIMITIVE_TOPOLOGY_LINE_LIST_WITH_ADJACENCY,
      VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST_WITH_ADJACENCY };
   static const D3D12_PRIMITIVE_TOPOLOGY_TYPE want[] = { D3D12_PRIMITIVE_TOPOLOGY_TYPE_POINT,
      D3D12_PRIMITIVE_TOPOLOGY_TYPE_LINE, D3D12_PRIMITIVE_TOPOLOGY_TYPE_LINE, D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE,
      D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE, D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE, D3D12_PRIMITIVE_TOPOLOGY_TYPE_LINE,
      D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE };
   unsigned i;
   for (i = 0; i < sizeof(t) / sizeof(t[0]); i++)
   {
      d3d12_pipeline_state s;
      ID3D12PipelineState *pso;
      HRESULT hr;
      SCHECK(d3d12_topology_type(t[i]) == want[i]);
      base_state(&s);
      s.topology = d3d12_topology_type(t[i]);
      s.strip_cut = (i & 1) ? D3D12_INDEX_BUFFER_STRIP_CUT_VALUE_0xFFFFFFFF : D3D12_INDEX_BUFFER_STRIP_CUT_VALUE_0xFFFF;
      pso = d3d12_pipeline_make(s_d, &s, &s_vs, NULL, &s_ps, &hr);
      made(pso, hr, "topology", i, 0);
   }
   {
      /* no pixel stage, no targets: what streamout alone draws */
      d3d12_pipeline_state s;
      HRESULT hr;
      base_state(&s);
      s.targets[0] = DXGI_FORMAT_UNKNOWN;
      made(d3d12_pipeline_make(s_d, &s, &s_vs, NULL, NULL, &hr), hr, "no pixel stage", 0, 0);
      /* no vertex stage: refused here, not by Direct3D */
      SCHECK(d3d12_pipeline_make(s_d, &s, NULL, NULL, &s_ps, &hr) == NULL && hr == E_INVALIDARG);
   }
}

/* ---- pipelines made on threads ---- */

#define THREADS 4
#define PER_THREAD 12
static LONG s_thread_made;

static DWORD WINAPI pipeline_thread(LPVOID p)
{
   const unsigned t = (unsigned)(size_t)p;
   unsigned i;
   for (i = 0; i < PER_THREAD; i++)
   {
      d3d12_pipeline_state s;
      ID3D12PipelineState *pso;
      HRESULT hr;
      base_state(&s);
      s.blend.RenderTarget[0].BlendEnable = TRUE;
      s.blend.RenderTarget[0].SrcBlend = (D3D12_BLEND)(1 + (t * PER_THREAD + i) % 11);
      s.raster.DepthBias = (INT)(t * PER_THREAD + i);
      pso = d3d12_pipeline_make(s_d, &s, &s_vs, NULL, &s_ps, &hr);
      if (pso)
      {
         InterlockedIncrement(&s_thread_made);
         ID3D12PipelineState_Release(pso);
      }
   }
   return 0;
}

static void test_threads(void)
{
   HANDLE th[THREADS];
   unsigned i;
   s_thread_made = 0;
   for (i = 0; i < THREADS; i++)
      th[i] = CreateThread(NULL, 0, pipeline_thread, (LPVOID)(size_t)i, 0, NULL);
   for (i = 0; i < THREADS; i++)
   {
      if (th[i])
      {
         WaitForSingleObject(th[i], INFINITE);
         CloseHandle(th[i]);
      }
   }
   printf("d3d12: %ld pipelines made on %u threads\n", (long)s_thread_made, THREADS);
   SCHECK(s_thread_made == THREADS * PER_THREAD);
}

int d3d12_state_tests(d3d12_device *d)
{
   d3d12_shader_scratch sc;
   char err[256];
   s_d = d;
   memset(&sc, 0, sizeof(sc));
   if (!d3d12_shader_make(&s_vs, D3D12_STAGE_VERTEX, s_vs_src, sizeof(s_vs_src) - 1, &sc, err, sizeof(err))
         || !d3d12_shader_make(&s_vs_attr, D3D12_STAGE_VERTEX, s_vs_attr_src, sizeof(s_vs_attr_src) - 1, &sc, err, sizeof(err))
         || !d3d12_shader_make(&s_ps, D3D12_STAGE_PIXEL, s_ps_src, sizeof(s_ps_src) - 1, &sc, err, sizeof(err)))
   {
      printf("FAIL: rslc: %s\n", err);
      d3d12_shader_scratch_free(&sc);
      return 1;
   }
   d3d12_shader_scratch_free(&sc);
   test_blend();
   test_depth_raster();
   test_samplers();
   test_vertex_formats();
   test_topologies();
   test_threads();
   printf("d3d12: %u pipelines made from Vulkan's terms, %u refused\n", s_made, s_refused);
   SCHECK(s_refused == 0 && s_made > 200);
   d3d12_shader_free(&s_vs);
   d3d12_shader_free(&s_vs_attr);
   d3d12_shader_free(&s_ps);
   return s_fails;
}
