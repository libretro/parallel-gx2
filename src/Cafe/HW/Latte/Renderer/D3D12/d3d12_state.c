/* The Direct3D 12 renderer's state translation (d3d12_state.h). C89. */

#include <string.h>

#include "d3d12_state.h"

void d3d12_blend_desc(D3D12_BLEND_DESC *out, const VkPipelineColorBlendAttachmentState att[8], bool alpha_to_coverage)
{
   D3D11_BLEND_DESC d;
   unsigned i;
   d3d11_blend_desc(&d, att, alpha_to_coverage);
   memset(out, 0, sizeof(*out));
   out->AlphaToCoverageEnable = d.AlphaToCoverageEnable;
   out->IndependentBlendEnable = d.IndependentBlendEnable;
   for (i = 0; i < 8; i++)
   {
      const D3D11_RENDER_TARGET_BLEND_DESC *s = &d.RenderTarget[i];
      D3D12_RENDER_TARGET_BLEND_DESC *t = &out->RenderTarget[i];
      t->BlendEnable = s->BlendEnable;
      t->SrcBlend = (D3D12_BLEND)s->SrcBlend;
      t->DestBlend = (D3D12_BLEND)s->DestBlend;
      t->BlendOp = (D3D12_BLEND_OP)s->BlendOp;
      t->SrcBlendAlpha = (D3D12_BLEND)s->SrcBlendAlpha;
      t->DestBlendAlpha = (D3D12_BLEND)s->DestBlendAlpha;
      t->BlendOpAlpha = (D3D12_BLEND_OP)s->BlendOpAlpha;
      t->LogicOp = D3D12_LOGIC_OP_NOOP;
      t->RenderTargetWriteMask = s->RenderTargetWriteMask;
   }
}

static void stencil_op(D3D12_DEPTH_STENCILOP_DESC *t, const D3D11_DEPTH_STENCILOP_DESC *s)
{
   t->StencilFailOp = (D3D12_STENCIL_OP)s->StencilFailOp;
   t->StencilDepthFailOp = (D3D12_STENCIL_OP)s->StencilDepthFailOp;
   t->StencilPassOp = (D3D12_STENCIL_OP)s->StencilPassOp;
   t->StencilFunc = (D3D12_COMPARISON_FUNC)s->StencilFunc;
}

void d3d12_depth_desc(D3D12_DEPTH_STENCIL_DESC *out, const d3d11_vk_depth *ds, uint8_t read_mask, uint8_t write_mask)
{
   D3D11_DEPTH_STENCIL_DESC d;
   d3d11_depth_desc(&d, ds, read_mask, write_mask);
   memset(out, 0, sizeof(*out));
   out->DepthEnable = d.DepthEnable;
   out->DepthWriteMask = (D3D12_DEPTH_WRITE_MASK)d.DepthWriteMask;
   out->DepthFunc = (D3D12_COMPARISON_FUNC)d.DepthFunc;
   out->StencilEnable = d.StencilEnable;
   out->StencilReadMask = d.StencilReadMask;
   out->StencilWriteMask = d.StencilWriteMask;
   stencil_op(&out->FrontFace, &d.FrontFace);
   stencil_op(&out->BackFace, &d.BackFace);
}

void d3d12_raster_desc(D3D12_RASTERIZER_DESC *out, const d3d11_vk_depth *ds, bool flipped,
      bool depth_bias, float bias_constant, float bias_slope, float bias_clamp, bool depth_clip, bool wireframe)
{
   D3D11_RASTERIZER_DESC d;
   d3d11_raster_desc(&d, ds, flipped, depth_bias, bias_constant, bias_slope, bias_clamp, depth_clip, wireframe);
   memset(out, 0, sizeof(*out));
   out->FillMode = (D3D12_FILL_MODE)d.FillMode;
   out->CullMode = (D3D12_CULL_MODE)d.CullMode;
   out->FrontCounterClockwise = d.FrontCounterClockwise;
   out->DepthBias = d.DepthBias;
   out->DepthBiasClamp = d.DepthBiasClamp;
   out->SlopeScaledDepthBias = d.SlopeScaledDepthBias;
   out->DepthClipEnable = d.DepthClipEnable;
   out->MultisampleEnable = d.MultisampleEnable;
   out->AntialiasedLineEnable = d.AntialiasedLineEnable;
   out->ConservativeRaster = D3D12_CONSERVATIVE_RASTERIZATION_MODE_OFF;
}

void d3d12_sampler_desc(D3D12_SAMPLER_DESC *out, const VkSamplerCreateInfo *info, const float border[4])
{
   D3D11_SAMPLER_DESC d;
   d3d11_sampler_desc(&d, info, border);
   memset(out, 0, sizeof(*out));
   out->Filter = (D3D12_FILTER)d.Filter;
   out->AddressU = (D3D12_TEXTURE_ADDRESS_MODE)d.AddressU;
   out->AddressV = (D3D12_TEXTURE_ADDRESS_MODE)d.AddressV;
   out->AddressW = (D3D12_TEXTURE_ADDRESS_MODE)d.AddressW;
   out->MipLODBias = d.MipLODBias;
   out->MaxAnisotropy = d.MaxAnisotropy;
   out->ComparisonFunc = (D3D12_COMPARISON_FUNC)d.ComparisonFunc;
   memcpy(out->BorderColor, d.BorderColor, sizeof(out->BorderColor));
   out->MinLOD = d.MinLOD;
   out->MaxLOD = d.MaxLOD;
}

uint32_t d3d12_input_elements(D3D12_INPUT_ELEMENT_DESC *out,
      const VkVertexInputBindingDescription *bindings, uint32_t binding_count,
      const VkVertexInputAttributeDescription *attributes, uint32_t attribute_count)
{
   D3D11_INPUT_ELEMENT_DESC d[D3D12_STATE_ELEMENTS];
   const uint32_t n = d3d11_input_elements(d, bindings, binding_count, attributes, attribute_count);
   uint32_t i;
   for (i = 0; i < n; i++)
   {
      out[i].SemanticName = d[i].SemanticName;
      out[i].SemanticIndex = d[i].SemanticIndex;
      out[i].Format = d[i].Format;
      out[i].InputSlot = d[i].InputSlot;
      out[i].AlignedByteOffset = d[i].AlignedByteOffset;
      out[i].InputSlotClass = d[i].InputSlotClass == D3D11_INPUT_PER_INSTANCE_DATA
         ? D3D12_INPUT_CLASSIFICATION_PER_INSTANCE_DATA : D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA;
      out[i].InstanceDataStepRate = d[i].InstanceDataStepRate;
   }
   return n;
}

D3D12_PRIMITIVE_TOPOLOGY_TYPE d3d12_topology_type(VkPrimitiveTopology t)
{
   switch (t)
   {
      case VK_PRIMITIVE_TOPOLOGY_POINT_LIST:
         return D3D12_PRIMITIVE_TOPOLOGY_TYPE_POINT;
      case VK_PRIMITIVE_TOPOLOGY_LINE_LIST:
      case VK_PRIMITIVE_TOPOLOGY_LINE_STRIP:
      case VK_PRIMITIVE_TOPOLOGY_LINE_LIST_WITH_ADJACENCY:
      case VK_PRIMITIVE_TOPOLOGY_LINE_STRIP_WITH_ADJACENCY:
         return D3D12_PRIMITIVE_TOPOLOGY_TYPE_LINE;
      default:
         return D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
   }
}

void d3d12_pipeline_state_init(d3d12_pipeline_state *s)
{
   unsigned i;
   memset(s, 0, sizeof(*s));
   for (i = 0; i < 8; i++)
   {
      s->blend.RenderTarget[i].SrcBlend = s->blend.RenderTarget[i].SrcBlendAlpha = D3D12_BLEND_ONE;
      s->blend.RenderTarget[i].DestBlend = s->blend.RenderTarget[i].DestBlendAlpha = D3D12_BLEND_ZERO;
      s->blend.RenderTarget[i].BlendOp = s->blend.RenderTarget[i].BlendOpAlpha = D3D12_BLEND_OP_ADD;
      s->blend.RenderTarget[i].LogicOp = D3D12_LOGIC_OP_NOOP;
      s->blend.RenderTarget[i].RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
   }
   s->raster.FillMode = D3D12_FILL_MODE_SOLID;
   s->raster.CullMode = D3D12_CULL_MODE_NONE;
   s->raster.DepthClipEnable = TRUE;
   s->depth.DepthFunc = D3D12_COMPARISON_FUNC_ALWAYS;
   s->depth.FrontFace.StencilFunc = s->depth.BackFace.StencilFunc = D3D12_COMPARISON_FUNC_ALWAYS;
   s->depth.FrontFace.StencilFailOp = s->depth.FrontFace.StencilDepthFailOp = s->depth.FrontFace.StencilPassOp
      = D3D12_STENCIL_OP_KEEP;
   s->depth.BackFace = s->depth.FrontFace;
   s->topology = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
   s->strip_cut = D3D12_INDEX_BUFFER_STRIP_CUT_VALUE_DISABLED;
   s->sample_mask = 0xFFFFFFFFu;
}

ID3D12PipelineState *d3d12_pipeline_make(d3d12_device *d, const d3d12_pipeline_state *s, const d3d12_shader *vs,
      const d3d12_shader *gs, const d3d12_shader *ps, HRESULT *hr)
{
   D3D12_GRAPHICS_PIPELINE_STATE_DESC p;
   ID3D12PipelineState *pso = NULL;
   HRESULT r;
   unsigned i, targets = 0;
   if (hr)
      *hr = E_INVALIDARG;
   if (!vs || !vs->code)
      return NULL;
   memset(&p, 0, sizeof(p));
   p.pRootSignature = d3d12_device_root_signature(d);
   p.VS.pShaderBytecode = vs->code;
   p.VS.BytecodeLength = vs->size;
   if (gs && gs->code)
   {
      p.GS.pShaderBytecode = gs->code;
      p.GS.BytecodeLength = gs->size;
   }
   if (ps && ps->code)
   {
      p.PS.pShaderBytecode = ps->code;
      p.PS.BytecodeLength = ps->size;
   }
   p.BlendState = s->blend;
   p.SampleMask = s->sample_mask;
   p.RasterizerState = s->raster;
   p.DepthStencilState = s->depth;
   p.InputLayout.pInputElementDescs = s->element_count ? s->elements : NULL;
   p.InputLayout.NumElements = s->element_count;
   p.IBStripCutValue = s->strip_cut;
   p.PrimitiveTopologyType = s->topology;
   /* (Direct3D 12 takes the targets as a count from 0: the unused ones
    * before the last bound are UNKNOWN) */
   for (i = 0; i < 8; i++)
   {
      p.RTVFormats[i] = s->targets[i];
      if (s->targets[i] != DXGI_FORMAT_UNKNOWN)
         targets = i + 1;
   }
   p.NumRenderTargets = targets;
   p.DSVFormat = s->depth_format;
   p.SampleDesc.Count = 1;
   r = ID3D12Device_CreateGraphicsPipelineState(d3d12_device_get(d), &p, &IID_ID3D12PipelineState, (void **)&pso);
   if (hr)
      *hr = r;
   return SUCCEEDED(r) ? pso : NULL;
}

/* ---- samplers ---- */

void d3d12_sampler_cache_init(d3d12_sampler_cache *c, d3d12_device *d)
{
   unsigned i;
   memset(c, 0, sizeof(*c));
   c->d = d;
   for (i = 0; i < D3D12_SAMPLER_CACHE; i++)
      c->e[i].slot = ~0u;
}

void d3d12_sampler_cache_free(d3d12_sampler_cache *c)
{
   unsigned i;
   if (!c->d)
      return;
   for (i = 0; i < D3D12_SAMPLER_CACHE; i++)
      if (c->e[i].slot != ~0u)
         d3d12_slot_free(c->d, D3D12_HEAP_SAMPLERS, c->e[i].slot);
   memset(c, 0, sizeof(*c));
}

D3D12_CPU_DESCRIPTOR_HANDLE d3d12_sampler_get(d3d12_sampler_cache *c, const D3D12_SAMPLER_DESC *desc)
{
   const unsigned char *p = (const unsigned char *)desc;
   D3D12_CPU_DESCRIPTOR_HANDLE none;
   uint32_t h = 2166136261u, i, at;
   none.ptr = 0;
   for (i = 0; i < sizeof(*desc); i++)
      h = (h ^ p[i]) * 16777619u;
   for (i = 0; i < D3D12_SAMPLER_CACHE; i++)
   {
      at = (h + i) & (D3D12_SAMPLER_CACHE - 1);
      if (c->e[at].slot == ~0u)
         break;
      if (!memcmp(&c->e[at].desc, desc, sizeof(*desc)))
         return d3d12_slot_cpu(c->d, D3D12_HEAP_SAMPLERS, c->e[at].slot);
   }
   if (i == D3D12_SAMPLER_CACHE)
      return none;
   c->e[at].slot = d3d12_slot_alloc(c->d, D3D12_HEAP_SAMPLERS);
   if (c->e[at].slot == ~0u)
      return none;
   c->e[at].desc = *desc;
   c->count++;
   ID3D12Device_CreateSampler(d3d12_device_get(c->d), desc, d3d12_slot_cpu(c->d, D3D12_HEAP_SAMPLERS, c->e[at].slot));
   return d3d12_slot_cpu(c->d, D3D12_HEAP_SAMPLERS, c->e[at].slot);
}
