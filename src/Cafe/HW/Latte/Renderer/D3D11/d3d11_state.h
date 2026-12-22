/* The Direct3D 11 renderer's state translation. C89.
 *
 * The Latte core reads a draw's registers into Vulkan's terms once
 * (VulkanPipelineKey.h: blend attachments, depth, stencil and cull, vertex
 * bindings and attributes, topology; the samplers' create infos). The
 * Direct3D 11 renderer takes the same and translates them here into the
 * descriptions d3d11_device.h makes its state objects and input layouts
 * from: one reading of the registers for both APIs. */

#ifndef CEMU_D3D11_STATE_H
#define CEMU_D3D11_STATE_H

#include <stdint.h>
#include <boolean.h>
#include <vulkan/vulkan.h>
#include "d3d11_device.h"

#ifdef __cplusplus
extern "C" {
#endif

/* VulkanDepthStencilCull's fields, as C */
typedef struct d3d11_vk_depth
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
} d3d11_vk_depth;

D3D11_COMPARISON_FUNC d3d11_compare(VkCompareOp op);
D3D11_STENCIL_OP d3d11_stencil_op(VkStencilOp op);
D3D11_BLEND d3d11_blend_factor(VkBlendFactor f, bool alpha);
D3D11_BLEND_OP d3d11_blend_op(VkBlendOp op);

/* Eight colour attachments' blending (VulkanPipelineKey_Blend), alpha to
 * coverage on or off */
void d3d11_blend_desc(D3D11_BLEND_DESC *out, const VkPipelineColorBlendAttachmentState att[8], bool alpha_to_coverage);

/* Depth and stencil; the stencil masks are Latte's per draw (the reference
 * is set with the state, OMSetDepthStencilState) */
void d3d11_depth_desc(D3D11_DEPTH_STENCIL_DESC *out, const d3d11_vk_depth *ds, uint8_t read_mask, uint8_t write_mask);

/* The rasterizer: cull and front face as Vulkan has them, with clip space's
 * y turned (d3d11_shader_make) - which turns the winding - when @flipped;
 * depth bias in Vulkan's terms (constant in units of the depth format's
 * least step, slope, clamp); depth clip; scissor always on */
void d3d11_raster_desc(D3D11_RASTERIZER_DESC *out, const d3d11_vk_depth *ds, bool flipped,
      bool depth_bias, float bias_constant, float bias_slope, float bias_clamp, bool depth_clip, bool wireframe);

/* A sampler from Vulkan's create info (as LatteTextureViewVk and the draws
 * make them) */
void d3d11_sampler_desc(D3D11_SAMPLER_DESC *out, const VkSamplerCreateInfo *info, const float border[4]);

/* A vertex format (VulkanPipelineKey_VertexFormat's: all raw integers, the
 * shader decodes them) as DXGI; the 3-component 8 and 16-bit ones, which
 * DXGI has not, as the 4-component ones (the shader reads three). */
DXGI_FORMAT d3d11_vertex_format(VkFormat f);

/* The input elements of Vulkan's bindings and attributes: semantic
 * TEXCOORD<location> (rslc's names for a vertex stage's inputs by
 * location), a binding's slot and step. @out room for 32; the count. */
uint32_t d3d11_input_elements(D3D11_INPUT_ELEMENT_DESC *out,
      const VkVertexInputBindingDescription *bindings, uint32_t binding_count,
      const VkVertexInputAttributeDescription *attributes, uint32_t attribute_count);

/* A topology; restart needs nothing in Direct3D 11 (a strip restarts at the
 * index type's all-ones) */
D3D11_PRIMITIVE_TOPOLOGY d3d11_topology(VkPrimitiveTopology t);

#ifdef __cplusplus
}
#endif

#endif
