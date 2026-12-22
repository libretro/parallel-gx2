/* The Direct3D 11 renderer's state translation (d3d11_state.h). C89. */

#include <string.h>

#include "d3d11_state.h"

D3D11_COMPARISON_FUNC d3d11_compare(VkCompareOp op)
{
   switch (op)
   {
      case VK_COMPARE_OP_NEVER:            return D3D11_COMPARISON_NEVER;
      case VK_COMPARE_OP_LESS:             return D3D11_COMPARISON_LESS;
      case VK_COMPARE_OP_EQUAL:            return D3D11_COMPARISON_EQUAL;
      case VK_COMPARE_OP_LESS_OR_EQUAL:    return D3D11_COMPARISON_LESS_EQUAL;
      case VK_COMPARE_OP_GREATER:          return D3D11_COMPARISON_GREATER;
      case VK_COMPARE_OP_NOT_EQUAL:        return D3D11_COMPARISON_NOT_EQUAL;
      case VK_COMPARE_OP_GREATER_OR_EQUAL: return D3D11_COMPARISON_GREATER_EQUAL;
      default:                             return D3D11_COMPARISON_ALWAYS;
   }
}

D3D11_STENCIL_OP d3d11_stencil_op(VkStencilOp op)
{
   switch (op)
   {
      case VK_STENCIL_OP_ZERO:                return D3D11_STENCIL_OP_ZERO;
      case VK_STENCIL_OP_REPLACE:             return D3D11_STENCIL_OP_REPLACE;
      case VK_STENCIL_OP_INCREMENT_AND_CLAMP: return D3D11_STENCIL_OP_INCR_SAT;
      case VK_STENCIL_OP_DECREMENT_AND_CLAMP: return D3D11_STENCIL_OP_DECR_SAT;
      case VK_STENCIL_OP_INVERT:              return D3D11_STENCIL_OP_INVERT;
      case VK_STENCIL_OP_INCREMENT_AND_WRAP:  return D3D11_STENCIL_OP_INCR;
      case VK_STENCIL_OP_DECREMENT_AND_WRAP:  return D3D11_STENCIL_OP_DECR;
      default:                                return D3D11_STENCIL_OP_KEEP;
   }
}

/* In an alpha slot Direct3D takes only the alpha factors: a colour one
 * there reads its alpha, which is what Vulkan does with it */
D3D11_BLEND d3d11_blend_factor(VkBlendFactor f, bool alpha)
{
   switch (f)
   {
      case VK_BLEND_FACTOR_ZERO:                     return D3D11_BLEND_ZERO;
      case VK_BLEND_FACTOR_ONE:                      return D3D11_BLEND_ONE;
      case VK_BLEND_FACTOR_SRC_COLOR:                return alpha ? D3D11_BLEND_SRC_ALPHA : D3D11_BLEND_SRC_COLOR;
      case VK_BLEND_FACTOR_ONE_MINUS_SRC_COLOR:      return alpha ? D3D11_BLEND_INV_SRC_ALPHA : D3D11_BLEND_INV_SRC_COLOR;
      case VK_BLEND_FACTOR_DST_COLOR:                return alpha ? D3D11_BLEND_DEST_ALPHA : D3D11_BLEND_DEST_COLOR;
      case VK_BLEND_FACTOR_ONE_MINUS_DST_COLOR:      return alpha ? D3D11_BLEND_INV_DEST_ALPHA : D3D11_BLEND_INV_DEST_COLOR;
      case VK_BLEND_FACTOR_SRC_ALPHA:                return D3D11_BLEND_SRC_ALPHA;
      case VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA:      return D3D11_BLEND_INV_SRC_ALPHA;
      case VK_BLEND_FACTOR_DST_ALPHA:                return D3D11_BLEND_DEST_ALPHA;
      case VK_BLEND_FACTOR_ONE_MINUS_DST_ALPHA:      return D3D11_BLEND_INV_DEST_ALPHA;
      /* (Direct3D's blend factor is one colour: its alpha is what a constant
       * alpha reads in an alpha slot, its colour elsewhere) */
      case VK_BLEND_FACTOR_CONSTANT_COLOR:
      case VK_BLEND_FACTOR_CONSTANT_ALPHA:           return D3D11_BLEND_BLEND_FACTOR;
      case VK_BLEND_FACTOR_ONE_MINUS_CONSTANT_COLOR:
      case VK_BLEND_FACTOR_ONE_MINUS_CONSTANT_ALPHA: return D3D11_BLEND_INV_BLEND_FACTOR;
      case VK_BLEND_FACTOR_SRC_ALPHA_SATURATE:       return D3D11_BLEND_SRC_ALPHA_SAT;
      case VK_BLEND_FACTOR_SRC1_COLOR:               return alpha ? D3D11_BLEND_SRC1_ALPHA : D3D11_BLEND_SRC1_COLOR;
      case VK_BLEND_FACTOR_ONE_MINUS_SRC1_COLOR:     return alpha ? D3D11_BLEND_INV_SRC1_ALPHA : D3D11_BLEND_INV_SRC1_COLOR;
      case VK_BLEND_FACTOR_SRC1_ALPHA:               return D3D11_BLEND_SRC1_ALPHA;
      case VK_BLEND_FACTOR_ONE_MINUS_SRC1_ALPHA:     return D3D11_BLEND_INV_SRC1_ALPHA;
      default:                                       return D3D11_BLEND_ONE;
   }
}

D3D11_BLEND_OP d3d11_blend_op(VkBlendOp op)
{
   switch (op)
   {
      case VK_BLEND_OP_SUBTRACT:         return D3D11_BLEND_OP_SUBTRACT;
      case VK_BLEND_OP_REVERSE_SUBTRACT: return D3D11_BLEND_OP_REV_SUBTRACT;
      case VK_BLEND_OP_MIN:              return D3D11_BLEND_OP_MIN;
      case VK_BLEND_OP_MAX:              return D3D11_BLEND_OP_MAX;
      default:                           return D3D11_BLEND_OP_ADD;
   }
}

void d3d11_blend_desc(D3D11_BLEND_DESC *out, const VkPipelineColorBlendAttachmentState att[8], bool alpha_to_coverage)
{
   unsigned i;
   memset(out, 0, sizeof(*out));
   out->AlphaToCoverageEnable = alpha_to_coverage;
   out->IndependentBlendEnable = TRUE;
   for (i = 0; i < 8; i++)
   {
      D3D11_RENDER_TARGET_BLEND_DESC *rt = &out->RenderTarget[i];
      rt->BlendEnable = att[i].blendEnable ? TRUE : FALSE;
      rt->SrcBlend = d3d11_blend_factor(att[i].srcColorBlendFactor, false);
      rt->DestBlend = d3d11_blend_factor(att[i].dstColorBlendFactor, false);
      rt->BlendOp = d3d11_blend_op(att[i].colorBlendOp);
      rt->SrcBlendAlpha = d3d11_blend_factor(att[i].srcAlphaBlendFactor, true);
      rt->DestBlendAlpha = d3d11_blend_factor(att[i].dstAlphaBlendFactor, true);
      rt->BlendOpAlpha = d3d11_blend_op(att[i].alphaBlendOp);
      /* (Vulkan's R, G, B, A bits are Direct3D's) */
      rt->RenderTargetWriteMask = (UINT8)(att[i].colorWriteMask & 0xF);
      if (!rt->BlendEnable)
      {
         /* (what a blend left off is set to is checked all the same) */
         rt->SrcBlend = rt->SrcBlendAlpha = D3D11_BLEND_ONE;
         rt->DestBlend = rt->DestBlendAlpha = D3D11_BLEND_ZERO;
         rt->BlendOp = rt->BlendOpAlpha = D3D11_BLEND_OP_ADD;
      }
   }
}

void d3d11_depth_desc(D3D11_DEPTH_STENCIL_DESC *out, const d3d11_vk_depth *ds, uint8_t read_mask, uint8_t write_mask)
{
   memset(out, 0, sizeof(*out));
   out->DepthEnable = ds->depth_test || ds->depth_write;
   out->DepthWriteMask = ds->depth_write ? D3D11_DEPTH_WRITE_MASK_ALL : D3D11_DEPTH_WRITE_MASK_ZERO;
   /* (a write without the test: Direct3D writes only where it tests) */
   out->DepthFunc = ds->depth_test ? d3d11_compare(ds->depth_op) : D3D11_COMPARISON_ALWAYS;
   out->StencilEnable = ds->stencil_test ? TRUE : FALSE;
   out->StencilReadMask = read_mask;
   out->StencilWriteMask = write_mask;
   out->FrontFace.StencilFailOp = d3d11_stencil_op(ds->front_fail);
   out->FrontFace.StencilDepthFailOp = d3d11_stencil_op(ds->front_depth_fail);
   out->FrontFace.StencilPassOp = d3d11_stencil_op(ds->front_pass);
   out->FrontFace.StencilFunc = d3d11_compare(ds->front_op);
   out->BackFace.StencilFailOp = d3d11_stencil_op(ds->back_fail);
   out->BackFace.StencilDepthFailOp = d3d11_stencil_op(ds->back_depth_fail);
   out->BackFace.StencilPassOp = d3d11_stencil_op(ds->back_pass);
   out->BackFace.StencilFunc = d3d11_compare(ds->back_op);
}

void d3d11_raster_desc(D3D11_RASTERIZER_DESC *out, const d3d11_vk_depth *ds, bool flipped,
      bool depth_bias, float bias_constant, float bias_slope, float bias_clamp, bool depth_clip, bool wireframe)
{
   const bool ccw = ds->front == VK_FRONT_FACE_COUNTER_CLOCKWISE;
   memset(out, 0, sizeof(*out));
   out->FillMode = wireframe ? D3D11_FILL_WIREFRAME : D3D11_FILL_SOLID;
   if (ds->cull == VK_CULL_MODE_FRONT_BIT)
      out->CullMode = D3D11_CULL_FRONT;
   else if (ds->cull == VK_CULL_MODE_BACK_BIT)
      out->CullMode = D3D11_CULL_BACK;
   else
      out->CullMode = D3D11_CULL_NONE; /* (front and back: the draw draws nothing, culled where it is made) */
   /* (both measure winding on the target, y down; a stage that turns y
    * turns it) */
   out->FrontCounterClockwise = (ccw != flipped) ? TRUE : FALSE;
   if (depth_bias)
   {
      out->DepthBias = (INT)(bias_constant >= 0.f ? bias_constant + 0.5f : bias_constant - 0.5f);
      out->SlopeScaledDepthBias = bias_slope;
      out->DepthBiasClamp = bias_clamp;
   }
   out->DepthClipEnable = depth_clip ? TRUE : FALSE;
   out->ScissorEnable = TRUE;
}

static D3D11_TEXTURE_ADDRESS_MODE address_mode(VkSamplerAddressMode m)
{
   switch (m)
   {
      case VK_SAMPLER_ADDRESS_MODE_MIRRORED_REPEAT:      return D3D11_TEXTURE_ADDRESS_MIRROR;
      case VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE:        return D3D11_TEXTURE_ADDRESS_CLAMP;
      case VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER:      return D3D11_TEXTURE_ADDRESS_BORDER;
      case VK_SAMPLER_ADDRESS_MODE_MIRROR_CLAMP_TO_EDGE: return D3D11_TEXTURE_ADDRESS_MIRROR_ONCE;
      default:                                           return D3D11_TEXTURE_ADDRESS_WRAP;
   }
}

void d3d11_sampler_desc(D3D11_SAMPLER_DESC *out, const VkSamplerCreateInfo *info, const float border[4])
{
   /* D3D11_ENCODE_BASIC_FILTER's bits: mip (bit 0), mag (2), min (4),
    * comparison (bit 7); anisotropic is 0x55 */
   unsigned filter = 0;
   memset(out, 0, sizeof(*out));
   if (info->mipmapMode == VK_SAMPLER_MIPMAP_MODE_LINEAR)
      filter |= 0x01;
   if (info->magFilter == VK_FILTER_LINEAR)
      filter |= 0x04;
   if (info->minFilter == VK_FILTER_LINEAR)
      filter |= 0x10;
   if (info->anisotropyEnable && info->maxAnisotropy > 1.f)
      filter = 0x55;
   if (info->compareEnable)
      filter |= 0x80;
   out->Filter = (D3D11_FILTER)filter;
   out->AddressU = address_mode(info->addressModeU);
   out->AddressV = address_mode(info->addressModeV);
   out->AddressW = address_mode(info->addressModeW);
   out->MipLODBias = info->mipLodBias;
   out->MaxAnisotropy = info->anisotropyEnable ? (UINT)info->maxAnisotropy : 1;
   if (out->MaxAnisotropy > 16)
      out->MaxAnisotropy = 16;
   if (out->MaxAnisotropy < 1)
      out->MaxAnisotropy = 1;
   out->ComparisonFunc = info->compareEnable ? d3d11_compare(info->compareOp) : D3D11_COMPARISON_NEVER;
   if (border)
      memcpy(out->BorderColor, border, sizeof(out->BorderColor));
   out->MinLOD = info->minLod;
   out->MaxLOD = info->maxLod;
}

DXGI_FORMAT d3d11_vertex_format(VkFormat f)
{
   switch (f)
   {
      case VK_FORMAT_R8_UINT:             return DXGI_FORMAT_R8_UINT;
      case VK_FORMAT_R8G8_UINT:           return DXGI_FORMAT_R8G8_UINT;
      case VK_FORMAT_R8G8B8_UINT:
      case VK_FORMAT_R8G8B8A8_UINT:       return DXGI_FORMAT_R8G8B8A8_UINT;
      case VK_FORMAT_R16_UINT:            return DXGI_FORMAT_R16_UINT;
      case VK_FORMAT_R16G16_UINT:         return DXGI_FORMAT_R16G16_UINT;
      case VK_FORMAT_R16G16B16_UINT:
      case VK_FORMAT_R16G16B16A16_UINT:   return DXGI_FORMAT_R16G16B16A16_UINT;
      case VK_FORMAT_R32_UINT:            return DXGI_FORMAT_R32_UINT;
      case VK_FORMAT_R32G32_UINT:         return DXGI_FORMAT_R32G32_UINT;
      case VK_FORMAT_R32G32B32_UINT:      return DXGI_FORMAT_R32G32B32_UINT;
      case VK_FORMAT_R32G32B32A32_UINT:   return DXGI_FORMAT_R32G32B32A32_UINT;
      default:                            return DXGI_FORMAT_UNKNOWN;
   }
}

uint32_t d3d11_input_elements(D3D11_INPUT_ELEMENT_DESC *out,
      const VkVertexInputBindingDescription *bindings, uint32_t binding_count,
      const VkVertexInputAttributeDescription *attributes, uint32_t attribute_count)
{
   uint32_t i, b, n = 0;
   for (i = 0; i < attribute_count && n < 32; i++)
   {
      const VkVertexInputAttributeDescription *a = &attributes[i];
      const VkVertexInputBindingDescription *bind = NULL;
      for (b = 0; b < binding_count; b++)
         if (bindings[b].binding == a->binding)
            bind = &bindings[b];
      if (!bind || d3d11_vertex_format(a->format) == DXGI_FORMAT_UNKNOWN)
         continue;
      out[n].SemanticName = "TEXCOORD";
      out[n].SemanticIndex = a->location;
      out[n].Format = d3d11_vertex_format(a->format);
      out[n].InputSlot = a->binding;
      out[n].AlignedByteOffset = a->offset;
      if (bind->inputRate == VK_VERTEX_INPUT_RATE_INSTANCE)
      {
         out[n].InputSlotClass = D3D11_INPUT_PER_INSTANCE_DATA;
         out[n].InstanceDataStepRate = 1;
      }
      else
      {
         out[n].InputSlotClass = D3D11_INPUT_PER_VERTEX_DATA;
         out[n].InstanceDataStepRate = 0;
      }
      n++;
   }
   return n;
}

D3D11_PRIMITIVE_TOPOLOGY d3d11_topology(VkPrimitiveTopology t)
{
   switch (t)
   {
      case VK_PRIMITIVE_TOPOLOGY_POINT_LIST:                    return D3D11_PRIMITIVE_TOPOLOGY_POINTLIST;
      case VK_PRIMITIVE_TOPOLOGY_LINE_LIST:                     return D3D11_PRIMITIVE_TOPOLOGY_LINELIST;
      case VK_PRIMITIVE_TOPOLOGY_LINE_STRIP:                    return D3D11_PRIMITIVE_TOPOLOGY_LINESTRIP;
      case VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP:                return D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP;
      case VK_PRIMITIVE_TOPOLOGY_LINE_LIST_WITH_ADJACENCY:      return D3D11_PRIMITIVE_TOPOLOGY_LINELIST_ADJ;
      case VK_PRIMITIVE_TOPOLOGY_LINE_STRIP_WITH_ADJACENCY:     return D3D11_PRIMITIVE_TOPOLOGY_LINESTRIP_ADJ;
      case VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST_WITH_ADJACENCY:  return D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST_ADJ;
      case VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP_WITH_ADJACENCY: return D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP_ADJ;
      /* (Direct3D has no fan: the renderer has LatteIndices make lists of
       * fans, as for Metal) */
      default:                                                  return D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST;
   }
}
