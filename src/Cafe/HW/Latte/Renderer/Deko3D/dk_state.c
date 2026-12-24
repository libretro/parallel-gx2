/* The deko3d renderer's state translation (dk_state.h). C89. */

#include <string.h>

#include "dk_state.h"

DkCompareOp dk_compare(VkCompareOp op)
{
   switch (op)
   {
      case VK_COMPARE_OP_NEVER:            return DkCompareOp_Never;
      case VK_COMPARE_OP_LESS:             return DkCompareOp_Less;
      case VK_COMPARE_OP_EQUAL:            return DkCompareOp_Equal;
      case VK_COMPARE_OP_LESS_OR_EQUAL:    return DkCompareOp_Lequal;
      case VK_COMPARE_OP_GREATER:          return DkCompareOp_Greater;
      case VK_COMPARE_OP_NOT_EQUAL:        return DkCompareOp_NotEqual;
      case VK_COMPARE_OP_GREATER_OR_EQUAL: return DkCompareOp_Gequal;
      default:                             return DkCompareOp_Always;
   }
}

DkStencilOp dk_stencil_op(VkStencilOp op)
{
   switch (op)
   {
      case VK_STENCIL_OP_ZERO:                return DkStencilOp_Zero;
      case VK_STENCIL_OP_REPLACE:             return DkStencilOp_Replace;
      case VK_STENCIL_OP_INCREMENT_AND_CLAMP: return DkStencilOp_Incr;
      case VK_STENCIL_OP_DECREMENT_AND_CLAMP: return DkStencilOp_Decr;
      case VK_STENCIL_OP_INVERT:              return DkStencilOp_Invert;
      case VK_STENCIL_OP_INCREMENT_AND_WRAP:  return DkStencilOp_IncrWrap;
      case VK_STENCIL_OP_DECREMENT_AND_WRAP:  return DkStencilOp_DecrWrap;
      default:                                return DkStencilOp_Keep;
   }
}

DkBlendFactor dk_blend_factor(VkBlendFactor f)
{
   switch (f)
   {
      case VK_BLEND_FACTOR_ZERO:                     return DkBlendFactor_Zero;
      case VK_BLEND_FACTOR_ONE:                      return DkBlendFactor_One;
      case VK_BLEND_FACTOR_SRC_COLOR:                return DkBlendFactor_SrcColor;
      case VK_BLEND_FACTOR_ONE_MINUS_SRC_COLOR:      return DkBlendFactor_InvSrcColor;
      case VK_BLEND_FACTOR_DST_COLOR:                return DkBlendFactor_DstColor;
      case VK_BLEND_FACTOR_ONE_MINUS_DST_COLOR:      return DkBlendFactor_InvDstColor;
      case VK_BLEND_FACTOR_SRC_ALPHA:                return DkBlendFactor_SrcAlpha;
      case VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA:      return DkBlendFactor_InvSrcAlpha;
      case VK_BLEND_FACTOR_DST_ALPHA:                return DkBlendFactor_DstAlpha;
      case VK_BLEND_FACTOR_ONE_MINUS_DST_ALPHA:      return DkBlendFactor_InvDstAlpha;
      case VK_BLEND_FACTOR_CONSTANT_COLOR:           return DkBlendFactor_ConstColor;
      case VK_BLEND_FACTOR_ONE_MINUS_CONSTANT_COLOR: return DkBlendFactor_InvConstColor;
      case VK_BLEND_FACTOR_CONSTANT_ALPHA:           return DkBlendFactor_ConstAlpha;
      case VK_BLEND_FACTOR_ONE_MINUS_CONSTANT_ALPHA: return DkBlendFactor_InvConstAlpha;
      case VK_BLEND_FACTOR_SRC_ALPHA_SATURATE:       return DkBlendFactor_SrcAlphaSaturate;
      case VK_BLEND_FACTOR_SRC1_COLOR:               return DkBlendFactor_Src1Color;
      case VK_BLEND_FACTOR_ONE_MINUS_SRC1_COLOR:     return DkBlendFactor_InvSrc1Color;
      case VK_BLEND_FACTOR_SRC1_ALPHA:               return DkBlendFactor_Src1Alpha;
      case VK_BLEND_FACTOR_ONE_MINUS_SRC1_ALPHA:     return DkBlendFactor_InvSrc1Alpha;
      default:                                       return DkBlendFactor_One;
   }
}

DkBlendOp dk_blend_op(VkBlendOp op)
{
   switch (op)
   {
      case VK_BLEND_OP_SUBTRACT:         return DkBlendOp_Sub;
      case VK_BLEND_OP_REVERSE_SUBTRACT: return DkBlendOp_RevSub;
      case VK_BLEND_OP_MIN:              return DkBlendOp_Min;
      case VK_BLEND_OP_MAX:              return DkBlendOp_Max;
      default:                           return DkBlendOp_Add;
   }
}

void dk_state_blend(const VkPipelineColorBlendAttachmentState att[8], DkColorState *color,
      DkColorWriteState *write, DkBlendState blend[8])
{
   unsigned i;
   /* whole, padding included: the bindings compare them so */
   memset(color, 0, sizeof(*color));
   memset(blend, 0, 8 * sizeof(*blend));
   dkColorStateDefaults(color);
   write->masks = 0;
   for (i = 0; i < 8; i++)
   {
      const VkPipelineColorBlendAttachmentState *a = &att[i];
      dkBlendStateDefaults(&blend[i]);
      write->masks |= (uint32_t)(a->colorWriteMask & 0xF) << (i * 4);
      if (!a->blendEnable)
         continue;
      color->blendEnableMask |= 1u << i;
      blend[i].colorBlendOp = dk_blend_op(a->colorBlendOp);
      blend[i].srcColorBlendFactor = dk_blend_factor(a->srcColorBlendFactor);
      blend[i].dstColorBlendFactor = dk_blend_factor(a->dstColorBlendFactor);
      blend[i].alphaBlendOp = dk_blend_op(a->alphaBlendOp);
      blend[i].srcAlphaBlendFactor = dk_blend_factor(a->srcAlphaBlendFactor);
      blend[i].dstAlphaBlendFactor = dk_blend_factor(a->dstAlphaBlendFactor);
   }
}

void dk_state_depth(DkDepthStencilState *out, const dk_vk_depth *ds)
{
   memset(out, 0, sizeof(*out));
   dkDepthStencilStateDefaults(out);
   out->depthTestEnable = ds->depth_test ? 1 : 0;
   out->depthWriteEnable = ds->depth_test && ds->depth_write ? 1 : 0;
   out->depthCompareOp = dk_compare(ds->depth_op);
   out->stencilTestEnable = ds->stencil_test ? 1 : 0;
   out->stencilFrontFailOp = dk_stencil_op(ds->front_fail);
   out->stencilFrontPassOp = dk_stencil_op(ds->front_pass);
   out->stencilFrontDepthFailOp = dk_stencil_op(ds->front_depth_fail);
   out->stencilFrontCompareOp = dk_compare(ds->front_op);
   out->stencilBackFailOp = dk_stencil_op(ds->back_fail);
   out->stencilBackPassOp = dk_stencil_op(ds->back_pass);
   out->stencilBackDepthFailOp = dk_stencil_op(ds->back_depth_fail);
   out->stencilBackCompareOp = dk_compare(ds->back_op);
}

void dk_state_raster(DkRasterizerState *out, const dk_vk_depth *ds, bool flipped, bool depth_bias, bool depth_clip)
{
   bool ccw = ds->front == VK_FRONT_FACE_COUNTER_CLOCKWISE;
   memset(out, 0, sizeof(*out));
   dkRasterizerStateDefaults(out);
   if (flipped)
      ccw = !ccw;
   switch (ds->cull & VK_CULL_MODE_FRONT_AND_BACK)
   {
      case VK_CULL_MODE_FRONT_BIT:      out->cullMode = DkFace_Front; break;
      case VK_CULL_MODE_BACK_BIT:       out->cullMode = DkFace_Back; break;
      case VK_CULL_MODE_FRONT_AND_BACK: out->cullMode = DkFace_FrontAndBack; break;
      default:                          out->cullMode = DkFace_None; break;
   }
   out->frontFace = ccw ? DkFrontFace_CCW : DkFrontFace_CW;
   out->provokingVertex = DkProvokingVertex_First;
   out->depthClampEnable = depth_clip ? 0 : 1;
   out->depthBiasEnableMask = depth_bias ? DkPolygonFlag_All : 0;
}

static DkWrapMode wrap(VkSamplerAddressMode m)
{
   switch (m)
   {
      case VK_SAMPLER_ADDRESS_MODE_MIRRORED_REPEAT:      return DkWrapMode_MirroredRepeat;
      case VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE:        return DkWrapMode_ClampToEdge;
      case VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER:      return DkWrapMode_ClampToBorder;
      case VK_SAMPLER_ADDRESS_MODE_MIRROR_CLAMP_TO_EDGE: return DkWrapMode_MirrorClampToEdge;
      default:                                           return DkWrapMode_Repeat;
   }
}

void dk_state_sampler(DkSampler *out, const VkSamplerCreateInfo *info, const float border[4])
{
   unsigned i;
   /* whole, padding included: the sampler table compares them so */
   memset(out, 0, sizeof(*out));
   dkSamplerDefaults(out);
   out->minFilter = info->minFilter == VK_FILTER_LINEAR ? DkFilter_Linear : DkFilter_Nearest;
   out->magFilter = info->magFilter == VK_FILTER_LINEAR ? DkFilter_Linear : DkFilter_Nearest;
   out->mipFilter = info->mipmapMode == VK_SAMPLER_MIPMAP_MODE_LINEAR ? DkMipFilter_Linear : DkMipFilter_Nearest;
   out->wrapMode[0] = wrap(info->addressModeU);
   out->wrapMode[1] = wrap(info->addressModeV);
   out->wrapMode[2] = wrap(info->addressModeW);
   out->lodClampMin = info->minLod;
   out->lodClampMax = info->maxLod;
   out->lodBias = info->mipLodBias;
   out->compareEnable = info->compareEnable ? true : false;
   out->compareOp = dk_compare(info->compareOp);
   out->maxAnisotropy = info->anisotropyEnable && info->maxAnisotropy > 1.0f ? info->maxAnisotropy : 1.0f;
   for (i = 0; i < 4; i++)
   {
      float v = 0.0f;
      if ((int)info->borderColor == (int)VK_BORDER_COLOR_FLOAT_CUSTOM_EXT && border)
         v = border[i];
      else if (info->borderColor == VK_BORDER_COLOR_FLOAT_OPAQUE_BLACK || info->borderColor == VK_BORDER_COLOR_INT_OPAQUE_BLACK)
         v = i == 3 ? 1.0f : 0.0f;
      else if (info->borderColor == VK_BORDER_COLOR_FLOAT_OPAQUE_WHITE || info->borderColor == VK_BORDER_COLOR_INT_OPAQUE_WHITE)
         v = 1.0f;
      out->borderColor[i].value_f = v;
   }
}

DkPrimitive dk_state_primitive(VkPrimitiveTopology t)
{
   switch (t)
   {
      case VK_PRIMITIVE_TOPOLOGY_POINT_LIST:                    return DkPrimitive_Points;
      case VK_PRIMITIVE_TOPOLOGY_LINE_LIST:                     return DkPrimitive_Lines;
      case VK_PRIMITIVE_TOPOLOGY_LINE_STRIP:                    return DkPrimitive_LineStrip;
      case VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP:                return DkPrimitive_TriangleStrip;
      case VK_PRIMITIVE_TOPOLOGY_TRIANGLE_FAN:                  return DkPrimitive_TriangleFan;
      case VK_PRIMITIVE_TOPOLOGY_LINE_LIST_WITH_ADJACENCY:      return DkPrimitive_LinesAdjacency;
      case VK_PRIMITIVE_TOPOLOGY_LINE_STRIP_WITH_ADJACENCY:     return DkPrimitive_LineStripAdjacency;
      case VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST_WITH_ADJACENCY:  return DkPrimitive_TrianglesAdjacency;
      case VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP_WITH_ADJACENCY: return DkPrimitive_TriangleStripAdjacency;
      default:                                                  return DkPrimitive_Triangles;
   }
}
