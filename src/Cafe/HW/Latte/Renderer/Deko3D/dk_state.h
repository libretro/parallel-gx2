/* The deko3d renderer's state translation. C89.
 *
 * The Latte core reads a draw's registers into Vulkan's terms once
 * (VulkanPipelineKey.h: blend attachments, depth, stencil and cull, the
 * topology, the samplers' create infos), as for the Direct3D renderers;
 * deko3d takes all of it as state set on the command buffer, so a draw's
 * state is these structs, bound where they differ (dk_bind.h): no pipeline
 * is ever made. */

#ifndef CEMU_DK_STATE_H
#define CEMU_DK_STATE_H

#include <stdint.h>
#include <boolean.h>
#include <vulkan/vulkan_core.h>
#include "dk_include.h"

#ifdef __cplusplus
extern "C" {
#endif

/* VulkanDepthStencilCull's fields, as C */
typedef struct dk_vk_depth
{
   VkCullModeFlags cull;
   VkFrontFace front;
   VkBool32 depth_test, depth_write;
   VkCompareOp depth_op;
   VkBool32 stencil_test;
   VkStencilOp front_fail, front_pass, front_depth_fail;
   VkCompareOp front_op;
   VkStencilOp back_fail, back_pass, back_depth_fail;
   VkCompareOp back_op;
} dk_vk_depth;

DkCompareOp dk_compare(VkCompareOp op);
DkStencilOp dk_stencil_op(VkStencilOp op);
DkBlendFactor dk_blend_factor(VkBlendFactor f);
DkBlendOp dk_blend_op(VkBlendOp op);

/* Eight colour attachments' blending (VulkanPipelineKey_Blend): which
 * blend, the write masks, each one's equation */
void dk_state_blend(const VkPipelineColorBlendAttachmentState att[8], DkColorState *color,
      DkColorWriteState *write, DkBlendState blend[8]);

/* Depth and stencil tests (the reference and masks are dkCmdBufSetStencil's) */
void dk_state_depth(DkDepthStencilState *out, const dk_vk_depth *ds);

/* The rasterizer: cull and front face as Vulkan has them, the winding
 * turned where @flipped (a device whose origin is its lower left, where the
 * rows Vulkan counts down are counted up); depth bias on or off, the depth
 * clamped where it is not clipped, the first vertex provoking as Vulkan's */
void dk_state_raster(DkRasterizerState *out, const dk_vk_depth *ds, bool flipped, bool depth_bias, bool depth_clip);

/* A sampler from Vulkan's create info (as VulkanPipelineKey_Sampler fills
 * it), its border from @border where it is custom */
void dk_state_sampler(DkSampler *out, const VkSamplerCreateInfo *info, const float border[4]);

/* A topology as deko3d draws it (VulkanPipelineKey_InputAssembly's) */
DkPrimitive dk_state_primitive(VkPrimitiveTopology t);

#ifdef __cplusplus
}
#endif

#endif
