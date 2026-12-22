/* The temporal upscaler's motion vector pass on Vulkan (upscaler.h). C89.
 *
 * The scene's draws are recorded as they are drawn and drawn again at the
 * frame's end, each with its vertex shader's motion variant
 * (spirv_motion.h) into a two-channel float image the scene's size, tested
 * against the depth the scene left: every pixel gets the vector from where
 * its surface is to where it was, in pixels. The depth is copied beside it,
 * so both outlive the frame as the frontend reads them. A draw whose
 * pipeline is not made yet is left out (it stands still) and its pipeline is
 * made on a thread of the pass's own: nothing is compiled where a frame is
 * drawn, and nothing allocated. */

#ifndef VK_MOTION_H
#define VK_MOTION_H

#include <stdint.h>
#include <boolean.h>
#include <vulkan/vulkan.h>
#include <libretro.h>

#ifdef __cplusplus
extern "C" {
#endif

#define VK_MOTION_MAX_BINDINGS   16
#define VK_MOTION_MAX_ATTRIBUTES 32
#define VK_MOTION_MAX_OFFSETS    20
#define VK_MOTION_MAX_IMAGES     8

/* What a draw's motion pipeline is made of */
typedef struct vk_motion_recipe
{
   VkShaderModule vertex;              /* the motion variant */
   unsigned location;                  /* of its two added outputs */
   VkDescriptorSetLayout vertex_set;   /* the vertex shader's, set 0 */
   uint32_t binding_count, attribute_count;
   VkVertexInputBindingDescription bindings[VK_MOTION_MAX_BINDINGS];
   VkVertexInputAttributeDescription attributes[VK_MOTION_MAX_ATTRIBUTES];
   VkPrimitiveTopology topology;
   VkBool32 restart;
   VkCullModeFlags cull;
   VkFrontFace front;
   VkBool32 depth_test;
   VkCompareOp depth_op;
   VkFormat depth_format;              /* the scene's */
} vk_motion_recipe;

/* A draw, as recorded */
typedef struct vk_motion_draw
{
   VkPipeline pipeline;
   VkPipelineLayout layout;
   VkDescriptorSet vertex_set;
   uint32_t offset_count;
   uint32_t offsets[VK_MOTION_MAX_OFFSETS];
   uint32_t buffer_mask;               /* the vertex bindings below set */
   VkBuffer buffers[VK_MOTION_MAX_BINDINGS];
   VkDeviceSize buffer_offsets[VK_MOTION_MAX_BINDINGS];
   VkBuffer index_buffer;              /* VK_NULL_HANDLE: not indexed */
   VkDeviceSize index_offset;
   VkIndexType index_type;
   uint32_t count, instances, first_vertex_or_base, first_instance;
   VkViewport viewport;
   VkRect2D scissor;
   uint32_t push[8];                   /* struct spirv_motion_push */
} vk_motion_draw;

typedef struct vk_motion vk_motion;

/* The pass for @device, its history @places vec4 long. Its pixel shaders
 * are compiled here (rslc), its thread started. NULL on failure. */
vk_motion *vk_motion_new(VkInstance instance, VkPhysicalDevice gpu, VkDevice device,
      PFN_vkGetInstanceProcAddr get_instance_proc, uint32_t places);
/* After the device is idle */
void vk_motion_free(vk_motion *m);

/* The motion pipeline for @recipe (zeroed, then filled: its bytes are its
 * key), or VK_NULL_HANDLE where it is not made yet (asked for, made on the
 * pass's thread) or cannot be; its layout in @layout */
VkPipeline vk_motion_pipeline(vk_motion *m, const vk_motion_recipe *recipe, VkPipelineLayout *layout);

/* A frame's draws: begun as the frame is, one recorded per scene draw */
void vk_motion_begin_frame(vk_motion *m);
void vk_motion_record(vk_motion *m, const vk_motion_draw *draw);

/* The pass, recorded into @cmd outside a render pass: the draws against
 * @depth (in VK_IMAGE_LAYOUT_GENERAL, as the renderer keeps its images, and
 * left so), the vectors and a copy of the depth in images of the pass's for
 * @slot (a sync index). Their handles for the frontend in @vectors and
 * @depth_out. False where nothing could be made (the frame goes without). */
bool vk_motion_run(vk_motion *m, VkCommandBuffer cmd, VkImage depth, VkImageView depth_view,
      VkFormat depth_format, VkImageAspectFlags depth_aspect, uint32_t width, uint32_t height, unsigned slot,
      struct retro_hw_upscaler_image *vectors, struct retro_hw_upscaler_image *depth_out);

#ifdef __cplusplus
}
#endif

#endif
