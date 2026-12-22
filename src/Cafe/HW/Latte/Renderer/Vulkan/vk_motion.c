/* The temporal upscaler's motion vector pass on Vulkan (vk_motion.h). C89. */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <retro_atomic.h>
#include <rthreads/rthreads.h>
#include <rthreads/retro_eventcount.h>
#include <gfx/shaders/rslc.h>

#include "vk_motion.h"
#include "util/helpers/lf_ring.h"
#include "util/spirv/spirv_motion.h"

#define VK_MOTION_PIPELINES  4096u
#define VK_MOTION_LAYOUTS    256u
#define VK_MOTION_MAX_DRAWS  8192u
#define VK_MOTION_LOCATIONS  32u
#define VK_MOTION_FORMATS    5u
#define VK_MOTION_VECTOR_FORMAT VK_FORMAT_R16G16_SFLOAT

/* The depth formats a scene may have: a render pass for each */
static const VkFormat s_depth_formats[VK_MOTION_FORMATS] = {
   VK_FORMAT_D16_UNORM, VK_FORMAT_X8_D24_UNORM_PACK32, VK_FORMAT_D32_SFLOAT,
   VK_FORMAT_D24_UNORM_S8_UINT, VK_FORMAT_D32_SFLOAT_S8_UINT };

enum { SLOT_EMPTY = 0, SLOT_QUEUED, SLOT_READY, SLOT_FAILED };

struct vk_motion_pipeline_slot
{
   uint64_t key;
   retro_atomic_int_t state;
   VkPipeline pipeline;
   VkPipelineLayout layout;
   unsigned format;
   vk_motion_recipe recipe;
};

struct vk_motion_layout_slot
{
   VkDescriptorSetLayout set;
   VkPipelineLayout layout;
};

struct vk_motion_image
{
   VkImage image;
   VkImageView view;
   VkDeviceMemory memory;
};

struct vk_motion_slot
{
   struct vk_motion_image vectors, depth;
   VkFramebuffer framebuffer;
   VkImageView framebuffer_depth;  /* the scene's view it was made with */
   uint32_t width, height;
   VkFormat format;
};

struct vk_motion
{
   VkDevice device;
   VkPhysicalDeviceMemoryProperties memory;
   /* entry points */
   PFN_vkGetDeviceProcAddr GetDeviceProcAddr;
   PFN_vkCreateShaderModule CreateShaderModule;
   PFN_vkDestroyShaderModule DestroyShaderModule;
   PFN_vkCreateGraphicsPipelines CreateGraphicsPipelines;
   PFN_vkDestroyPipeline DestroyPipeline;
   PFN_vkCreatePipelineLayout CreatePipelineLayout;
   PFN_vkDestroyPipelineLayout DestroyPipelineLayout;
   PFN_vkCreateDescriptorSetLayout CreateDescriptorSetLayout;
   PFN_vkDestroyDescriptorSetLayout DestroyDescriptorSetLayout;
   PFN_vkCreateDescriptorPool CreateDescriptorPool;
   PFN_vkDestroyDescriptorPool DestroyDescriptorPool;
   PFN_vkAllocateDescriptorSets AllocateDescriptorSets;
   PFN_vkUpdateDescriptorSets UpdateDescriptorSets;
   PFN_vkCreateRenderPass CreateRenderPass;
   PFN_vkDestroyRenderPass DestroyRenderPass;
   PFN_vkCreateFramebuffer CreateFramebuffer;
   PFN_vkDestroyFramebuffer DestroyFramebuffer;
   PFN_vkCreateBuffer CreateBuffer;
   PFN_vkDestroyBuffer DestroyBuffer;
   PFN_vkCreateImage CreateImage;
   PFN_vkDestroyImage DestroyImage;
   PFN_vkCreateImageView CreateImageView;
   PFN_vkDestroyImageView DestroyImageView;
   PFN_vkAllocateMemory AllocateMemory;
   PFN_vkFreeMemory FreeMemory;
   PFN_vkBindBufferMemory BindBufferMemory;
   PFN_vkBindImageMemory BindImageMemory;
   PFN_vkGetBufferMemoryRequirements GetBufferMemoryRequirements;
   PFN_vkGetImageMemoryRequirements GetImageMemoryRequirements;
   PFN_vkCmdBeginRenderPass CmdBeginRenderPass;
   PFN_vkCmdEndRenderPass CmdEndRenderPass;
   PFN_vkCmdBindPipeline CmdBindPipeline;
   PFN_vkCmdBindDescriptorSets CmdBindDescriptorSets;
   PFN_vkCmdBindVertexBuffers CmdBindVertexBuffers;
   PFN_vkCmdBindIndexBuffer CmdBindIndexBuffer;
   PFN_vkCmdPushConstants CmdPushConstants;
   PFN_vkCmdSetViewport CmdSetViewport;
   PFN_vkCmdSetScissor CmdSetScissor;
   PFN_vkCmdDraw CmdDraw;
   PFN_vkCmdDrawIndexed CmdDrawIndexed;
   PFN_vkCmdPipelineBarrier CmdPipelineBarrier;
   PFN_vkCmdCopyImage CmdCopyImage;
   PFN_vkCmdFillBuffer CmdFillBuffer;

   /* what every pipeline shares */
   VkShaderModule fragment[VK_MOTION_LOCATIONS];
   VkDescriptorSetLayout empty_set, history_set;
   VkRenderPass passes[VK_MOTION_FORMATS];
   VkDescriptorPool pool;
   VkDescriptorSet history;
   VkBuffer history_buffer;
   VkDeviceMemory history_memory;
   bool history_cleared;

   /* the pipelines, made on the thread */
   struct vk_motion_pipeline_slot *pipelines;
   struct vk_motion_layout_slot layouts[VK_MOTION_LAYOUTS];
   lf_ring_t queue;
   unsigned char *queue_cells;
   retro_eventcount_t wake;
   retro_atomic_int_t stop;
   sthread_t *thread;

   /* the frame */
   vk_motion_draw *draws;
   uint32_t draw_count;
   struct vk_motion_slot slots[VK_MOTION_MAX_IMAGES];
};

#define LOAD(m, name) ((m)->name = (PFN_vk##name)(m)->GetDeviceProcAddr((m)->device, "vk" #name))

static bool load_entry_points(vk_motion *m)
{
   LOAD(m, CreateShaderModule); LOAD(m, DestroyShaderModule);
   LOAD(m, CreateGraphicsPipelines); LOAD(m, DestroyPipeline);
   LOAD(m, CreatePipelineLayout); LOAD(m, DestroyPipelineLayout);
   LOAD(m, CreateDescriptorSetLayout); LOAD(m, DestroyDescriptorSetLayout);
   LOAD(m, CreateDescriptorPool); LOAD(m, DestroyDescriptorPool);
   LOAD(m, AllocateDescriptorSets); LOAD(m, UpdateDescriptorSets);
   LOAD(m, CreateRenderPass); LOAD(m, DestroyRenderPass);
   LOAD(m, CreateFramebuffer); LOAD(m, DestroyFramebuffer);
   LOAD(m, CreateBuffer); LOAD(m, DestroyBuffer);
   LOAD(m, CreateImage); LOAD(m, DestroyImage);
   LOAD(m, CreateImageView); LOAD(m, DestroyImageView);
   LOAD(m, AllocateMemory); LOAD(m, FreeMemory);
   LOAD(m, BindBufferMemory); LOAD(m, BindImageMemory);
   LOAD(m, GetBufferMemoryRequirements); LOAD(m, GetImageMemoryRequirements);
   LOAD(m, CmdBeginRenderPass); LOAD(m, CmdEndRenderPass);
   LOAD(m, CmdBindPipeline); LOAD(m, CmdBindDescriptorSets);
   LOAD(m, CmdBindVertexBuffers); LOAD(m, CmdBindIndexBuffer);
   LOAD(m, CmdPushConstants); LOAD(m, CmdSetViewport); LOAD(m, CmdSetScissor);
   LOAD(m, CmdDraw); LOAD(m, CmdDrawIndexed); LOAD(m, CmdPipelineBarrier);
   LOAD(m, CmdCopyImage); LOAD(m, CmdFillBuffer);
   return m->CreateShaderModule && m->CreateGraphicsPipelines && m->CmdDrawIndexed
         && m->CmdCopyImage && m->CmdFillBuffer && m->CreateRenderPass;
}

/* ------------------------------------------------------------------ */
/* Memory                                                              */
/* ------------------------------------------------------------------ */

static bool allocate(vk_motion *m, VkMemoryRequirements req, VkDeviceMemory *memory)
{
   VkMemoryAllocateInfo info;
   uint32_t i;
   memset(&info, 0, sizeof(info));
   info.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
   info.allocationSize = req.size;
   for (i = 0; i < m->memory.memoryTypeCount; i++)
      if ((req.memoryTypeBits & (1u << i))
            && (m->memory.memoryTypes[i].propertyFlags & VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT))
         break;
   if (i == m->memory.memoryTypeCount)
      for (i = 0; i < m->memory.memoryTypeCount; i++)
         if (req.memoryTypeBits & (1u << i))
            break;
   if (i == m->memory.memoryTypeCount)
      return false;
   info.memoryTypeIndex = i;
   return m->AllocateMemory(m->device, &info, NULL, memory) == VK_SUCCESS;
}

static void image_free(vk_motion *m, struct vk_motion_image *im)
{
   if (im->view)
      m->DestroyImageView(m->device, im->view, NULL);
   if (im->image)
      m->DestroyImage(m->device, im->image, NULL);
   if (im->memory)
      m->FreeMemory(m->device, im->memory, NULL);
   memset(im, 0, sizeof(*im));
}

static bool image_make(vk_motion *m, struct vk_motion_image *im, VkFormat format, VkImageUsageFlags usage,
      VkImageAspectFlags aspect, uint32_t width, uint32_t height)
{
   VkImageCreateInfo info;
   VkImageViewCreateInfo view;
   VkMemoryRequirements req;
   memset(&info, 0, sizeof(info));
   info.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
   info.imageType = VK_IMAGE_TYPE_2D;
   info.format = format;
   info.extent.width = width;
   info.extent.height = height;
   info.extent.depth = 1;
   info.mipLevels = 1;
   info.arrayLayers = 1;
   info.samples = VK_SAMPLE_COUNT_1_BIT;
   info.tiling = VK_IMAGE_TILING_OPTIMAL;
   info.usage = usage;
   info.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
   if (m->CreateImage(m->device, &info, NULL, &im->image) != VK_SUCCESS)
      return false;
   m->GetImageMemoryRequirements(m->device, im->image, &req);
   if (!allocate(m, req, &im->memory) || m->BindImageMemory(m->device, im->image, im->memory, 0) != VK_SUCCESS)
      return false;
   memset(&view, 0, sizeof(view));
   view.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
   view.image = im->image;
   view.viewType = VK_IMAGE_VIEW_TYPE_2D;
   view.format = format;
   view.subresourceRange.aspectMask = aspect;
   view.subresourceRange.levelCount = 1;
   view.subresourceRange.layerCount = 1;
   return m->CreateImageView(m->device, &view, NULL, &im->view) == VK_SUCCESS;
}

/* ------------------------------------------------------------------ */
/* What every pipeline shares                                          */
/* ------------------------------------------------------------------ */

/* The pixel shader for vertex outputs at @location: the vector from
 * where the surface is to where it was, in pixels */
static VkShaderModule make_fragment(vk_motion *m, unsigned location)
{
   char src[640];
   char err[256];
   struct rslc_opts opts;
   struct rslc_result res;
   VkShaderModuleCreateInfo info;
   VkShaderModule module = VK_NULL_HANDLE;
   int n = sprintf(src,
         "#version 450\n"
         "layout(location = %u) in vec4 now_pos;\n"
         "layout(location = %u) in vec4 then_pos;\n"
         "layout(location = 0) out vec2 motion;\n"
         "layout(push_constant) uniform Push { layout(offset = 32) vec2 scale; } p;\n"
         "void main()\n"
         "{\n"
         "   motion = (then_pos.xy / then_pos.w - now_pos.xy / now_pos.w) * p.scale;\n"
         "}\n", location, location + 1);
   memset(&opts, 0, sizeof(opts));
   memset(&res, 0, sizeof(res));
   opts.dst = RSLC_DST_SPIRV;
   opts.err = err;
   opts.err_cap = sizeof(err);
   if (!rslc_compile(src, (size_t)n, RSLC_STAGE_FRAGMENT, &opts, &res))
      return VK_NULL_HANDLE;
   memset(&info, 0, sizeof(info));
   info.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
   info.codeSize = res.spirv_len * 4;
   info.pCode = res.spirv;
   if (m->CreateShaderModule(m->device, &info, NULL, &module) != VK_SUCCESS)
      module = VK_NULL_HANDLE;
   rslc_result_free(&res, &opts);
   return module;
}

static VkRenderPass make_pass(vk_motion *m, VkFormat depth_format)
{
   VkAttachmentDescription att[2];
   VkAttachmentReference color, depth;
   VkSubpassDescription sub;
   VkRenderPassCreateInfo info;
   VkRenderPass pass = VK_NULL_HANDLE;
   memset(att, 0, sizeof(att));
   att[0].format = VK_MOTION_VECTOR_FORMAT;
   att[0].samples = VK_SAMPLE_COUNT_1_BIT;
   att[0].loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
   att[0].storeOp = VK_ATTACHMENT_STORE_OP_STORE;
   att[0].stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
   att[0].stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
   att[0].initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
   att[0].finalLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
   /* the scene's depth, kept as it is */
   att[1].format = depth_format;
   att[1].samples = VK_SAMPLE_COUNT_1_BIT;
   att[1].loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
   att[1].storeOp = VK_ATTACHMENT_STORE_OP_STORE;
   att[1].stencilLoadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
   att[1].stencilStoreOp = VK_ATTACHMENT_STORE_OP_STORE;
   att[1].initialLayout = VK_IMAGE_LAYOUT_GENERAL;
   att[1].finalLayout = VK_IMAGE_LAYOUT_GENERAL;
   color.attachment = 0;
   color.layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
   depth.attachment = 1;
   depth.layout = VK_IMAGE_LAYOUT_GENERAL;
   memset(&sub, 0, sizeof(sub));
   sub.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
   sub.colorAttachmentCount = 1;
   sub.pColorAttachments = &color;
   sub.pDepthStencilAttachment = &depth;
   memset(&info, 0, sizeof(info));
   info.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
   info.attachmentCount = 2;
   info.pAttachments = att;
   info.subpassCount = 1;
   info.pSubpasses = &sub;
   if (m->CreateRenderPass(m->device, &info, NULL, &pass) != VK_SUCCESS)
      pass = VK_NULL_HANDLE;
   return pass;
}

static bool make_history(vk_motion *m, uint32_t places)
{
   VkBufferCreateInfo info;
   VkMemoryRequirements req;
   VkDescriptorSetLayoutBinding binding;
   VkDescriptorSetLayoutCreateInfo set;
   VkDescriptorPoolSize size;
   VkDescriptorPoolCreateInfo pool;
   VkDescriptorSetAllocateInfo alloc;
   VkDescriptorBufferInfo buffer;
   VkWriteDescriptorSet write;
   memset(&info, 0, sizeof(info));
   info.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
   info.size = (VkDeviceSize)places * 16;
   info.usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT;
   if (m->CreateBuffer(m->device, &info, NULL, &m->history_buffer) != VK_SUCCESS)
      return false;
   m->GetBufferMemoryRequirements(m->device, m->history_buffer, &req);
   if (!allocate(m, req, &m->history_memory)
         || m->BindBufferMemory(m->device, m->history_buffer, m->history_memory, 0) != VK_SUCCESS)
      return false;
   memset(&binding, 0, sizeof(binding));
   binding.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
   binding.descriptorCount = 1;
   binding.stageFlags = VK_SHADER_STAGE_VERTEX_BIT;
   memset(&set, 0, sizeof(set));
   set.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
   if (m->CreateDescriptorSetLayout(m->device, &set, NULL, &m->empty_set) != VK_SUCCESS)
      return false;
   set.bindingCount = 1;
   set.pBindings = &binding;
   if (m->CreateDescriptorSetLayout(m->device, &set, NULL, &m->history_set) != VK_SUCCESS)
      return false;
   size.type = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
   size.descriptorCount = 1;
   memset(&pool, 0, sizeof(pool));
   pool.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
   pool.maxSets = 1;
   pool.poolSizeCount = 1;
   pool.pPoolSizes = &size;
   if (m->CreateDescriptorPool(m->device, &pool, NULL, &m->pool) != VK_SUCCESS)
      return false;
   memset(&alloc, 0, sizeof(alloc));
   alloc.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
   alloc.descriptorPool = m->pool;
   alloc.descriptorSetCount = 1;
   alloc.pSetLayouts = &m->history_set;
   if (m->AllocateDescriptorSets(m->device, &alloc, &m->history) != VK_SUCCESS)
      return false;
   buffer.buffer = m->history_buffer;
   buffer.offset = 0;
   buffer.range = VK_WHOLE_SIZE;
   memset(&write, 0, sizeof(write));
   write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
   write.dstSet = m->history;
   write.descriptorCount = 1;
   write.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
   write.pBufferInfo = &buffer;
   m->UpdateDescriptorSets(m->device, 1, &write, 0, NULL);
   return true;
}

/* ------------------------------------------------------------------ */
/* Pipelines, made on the pass's thread                                */
/* ------------------------------------------------------------------ */

/* The layout for a vertex shader's set, made the first time (the thread's
 * alone) */
static VkPipelineLayout layout_for(vk_motion *m, VkDescriptorSetLayout set)
{
   unsigned i;
   VkDescriptorSetLayout sets[4];
   VkPushConstantRange push;
   VkPipelineLayoutCreateInfo info;
   if (!set)
      set = m->empty_set; /* (a vertex shader with no resources) */
   for (i = 0; i < VK_MOTION_LAYOUTS && m->layouts[i].set; i++)
      if (m->layouts[i].set == set)
         return m->layouts[i].layout;
   if (i == VK_MOTION_LAYOUTS)
      return VK_NULL_HANDLE;
   sets[0] = set;
   sets[1] = m->empty_set;
   sets[2] = m->empty_set;
   sets[3] = m->history_set;
   push.stageFlags = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
   push.offset = 0;
   push.size = 40;
   memset(&info, 0, sizeof(info));
   info.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
   info.setLayoutCount = 4;
   info.pSetLayouts = sets;
   info.pushConstantRangeCount = 1;
   info.pPushConstantRanges = &push;
   if (m->CreatePipelineLayout(m->device, &info, NULL, &m->layouts[i].layout) != VK_SUCCESS)
      return VK_NULL_HANDLE;
   m->layouts[i].set = set;
   return m->layouts[i].layout;
}

static void make_pipeline(vk_motion *m, struct vk_motion_pipeline_slot *slot)
{
   const vk_motion_recipe *r = &slot->recipe;
   static const VkDynamicState dynamic_states[2] = { VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR };
   VkPipelineShaderStageCreateInfo stages[2];
   VkPipelineVertexInputStateCreateInfo input;
   VkPipelineInputAssemblyStateCreateInfo assembly;
   VkPipelineViewportStateCreateInfo viewport;
   VkPipelineRasterizationStateCreateInfo raster;
   VkPipelineMultisampleStateCreateInfo multisample;
   VkPipelineDepthStencilStateCreateInfo depth;
   VkPipelineColorBlendAttachmentState blend_attachment;
   VkPipelineColorBlendStateCreateInfo blend;
   VkPipelineDynamicStateCreateInfo dynamic;
   VkGraphicsPipelineCreateInfo info;
   VkCompareOp op = r->depth_op;
   slot->layout = layout_for(m, r->vertex_set);
   if (!slot->layout || r->location >= VK_MOTION_LOCATIONS || !m->fragment[r->location])
   {
      retro_atomic_store_release_int(&slot->state, SLOT_FAILED);
      return;
   }
   memset(stages, 0, sizeof(stages));
   stages[0].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
   stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
   stages[0].module = r->vertex;
   stages[0].pName = "main";
   stages[1] = stages[0];
   stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
   stages[1].module = m->fragment[r->location];
   memset(&input, 0, sizeof(input));
   input.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
   input.vertexBindingDescriptionCount = r->binding_count;
   input.pVertexBindingDescriptions = r->bindings;
   input.vertexAttributeDescriptionCount = r->attribute_count;
   input.pVertexAttributeDescriptions = r->attributes;
   memset(&assembly, 0, sizeof(assembly));
   assembly.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
   assembly.topology = r->topology;
   assembly.primitiveRestartEnable = r->restart;
   memset(&viewport, 0, sizeof(viewport));
   viewport.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
   viewport.viewportCount = 1;
   viewport.scissorCount = 1;
   memset(&raster, 0, sizeof(raster));
   raster.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
   raster.depthClampEnable = VK_TRUE; /* as the scene's draws: the device has it */
   raster.polygonMode = VK_POLYGON_MODE_FILL;
   raster.cullMode = r->cull;
   raster.frontFace = r->front;
   raster.lineWidth = 1.f;
   memset(&multisample, 0, sizeof(multisample));
   multisample.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
   multisample.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
   /* the surface the scene left: as near as it, or nearer */
   if (op == VK_COMPARE_OP_LESS)
      op = VK_COMPARE_OP_LESS_OR_EQUAL;
   else if (op == VK_COMPARE_OP_GREATER)
      op = VK_COMPARE_OP_GREATER_OR_EQUAL;
   memset(&depth, 0, sizeof(depth));
   depth.sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO;
   depth.depthTestEnable = r->depth_test;
   depth.depthCompareOp = op;
   memset(&blend_attachment, 0, sizeof(blend_attachment));
   blend_attachment.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT;
   memset(&blend, 0, sizeof(blend));
   blend.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
   blend.attachmentCount = 1;
   blend.pAttachments = &blend_attachment;
   memset(&dynamic, 0, sizeof(dynamic));
   dynamic.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO;
   dynamic.dynamicStateCount = 2;
   dynamic.pDynamicStates = dynamic_states;
   memset(&info, 0, sizeof(info));
   info.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
   info.stageCount = 2;
   info.pStages = stages;
   info.pVertexInputState = &input;
   info.pInputAssemblyState = &assembly;
   info.pViewportState = &viewport;
   info.pRasterizationState = &raster;
   info.pMultisampleState = &multisample;
   info.pDepthStencilState = &depth;
   info.pColorBlendState = &blend;
   info.pDynamicState = &dynamic;
   info.layout = slot->layout;
   info.renderPass = m->passes[slot->format];
   if (!info.renderPass || m->CreateGraphicsPipelines(m->device, VK_NULL_HANDLE, 1, &info, NULL, &slot->pipeline) != VK_SUCCESS)
   {
      slot->pipeline = VK_NULL_HANDLE;
      retro_atomic_store_release_int(&slot->state, SLOT_FAILED);
      return;
   }
   retro_atomic_store_release_int(&slot->state, SLOT_READY);
}

static void pipeline_thread(void *data)
{
   vk_motion *m = (vk_motion *)data;
   for (;;)
   {
      uint32_t index;
      int key;
      if (lf_ring_pop(&m->queue, &index))
      {
         make_pipeline(m, &m->pipelines[index]);
         continue;
      }
      key = retro_eventcount_prepare_wait(&m->wake);
      if (retro_atomic_load_acquire_int(&m->stop))
      {
         retro_eventcount_cancel_wait(&m->wake);
         break;
      }
      if (lf_ring_count(&m->queue))
      {
         retro_eventcount_cancel_wait(&m->wake);
         continue;
      }
      retro_eventcount_commit_wait(&m->wake, key);
   }
}

static uint64_t recipe_key(const vk_motion_recipe *r, unsigned format)
{
   const unsigned char *b = (const unsigned char *)r;
   uint64_t h = 0xcbf29ce484222325ull ^ format;
   size_t i;
   for (i = 0; i < sizeof(*r); i++)
   {
      h ^= b[i];
      h *= 0x100000001b3ull;
   }
   return h ? h : 1;
}

static int format_index(VkFormat f)
{
   unsigned i;
   for (i = 0; i < VK_MOTION_FORMATS; i++)
      if (s_depth_formats[i] == f)
         return (int)i;
   return -1;
}

/* ------------------------------------------------------------------ */
/* The pass                                                            */
/* ------------------------------------------------------------------ */

vk_motion *vk_motion_new(VkInstance instance, VkPhysicalDevice gpu, VkDevice device,
      PFN_vkGetInstanceProcAddr get_instance_proc, uint32_t places)
{
   PFN_vkGetPhysicalDeviceMemoryProperties memory_properties;
   vk_motion *m = (vk_motion *)calloc(1, sizeof(*m));
   unsigned i;
   if (!m)
      return NULL;
   m->device = device;
   m->GetDeviceProcAddr = (PFN_vkGetDeviceProcAddr)get_instance_proc(instance, "vkGetDeviceProcAddr");
   memory_properties = (PFN_vkGetPhysicalDeviceMemoryProperties)get_instance_proc(instance, "vkGetPhysicalDeviceMemoryProperties");
   if (!m->GetDeviceProcAddr || !memory_properties || !load_entry_points(m))
   {
      free(m);
      return NULL;
   }
   memory_properties(gpu, &m->memory);
   m->pipelines = (struct vk_motion_pipeline_slot *)calloc(VK_MOTION_PIPELINES, sizeof(*m->pipelines));
   m->draws = (vk_motion_draw *)calloc(VK_MOTION_MAX_DRAWS, sizeof(*m->draws));
   m->queue_cells = (unsigned char *)calloc(VK_MOTION_PIPELINES, LF_RING_STRIDE(sizeof(uint32_t)));
   if (!m->pipelines || !m->draws || !m->queue_cells || !make_history(m, places))
      goto fail;
   for (i = 0; i < VK_MOTION_LOCATIONS; i++)
      m->fragment[i] = make_fragment(m, i);
   for (i = 0; i < VK_MOTION_FORMATS; i++)
      m->passes[i] = make_pass(m, s_depth_formats[i]);
   lf_ring_init(&m->queue, m->queue_cells, VK_MOTION_PIPELINES, sizeof(uint32_t));
   if (!retro_eventcount_init(&m->wake))
      goto fail;
   m->thread = sthread_create(pipeline_thread, m);
   if (!m->thread)
   {
      retro_eventcount_free(&m->wake);
      goto fail;
   }
   return m;
fail:
   vk_motion_free(m);
   return NULL;
}

void vk_motion_free(vk_motion *m)
{
   unsigned i;
   if (!m)
      return;
   if (m->thread)
   {
      retro_atomic_store_release_int(&m->stop, 1);
      retro_eventcount_notify(&m->wake);
      sthread_join(m->thread);
      retro_eventcount_free(&m->wake);
   }
   if (m->pipelines)
      for (i = 0; i < VK_MOTION_PIPELINES; i++)
         if (m->pipelines[i].pipeline)
            m->DestroyPipeline(m->device, m->pipelines[i].pipeline, NULL);
   for (i = 0; i < VK_MOTION_LAYOUTS; i++)
      if (m->layouts[i].layout)
         m->DestroyPipelineLayout(m->device, m->layouts[i].layout, NULL);
   for (i = 0; i < VK_MOTION_MAX_IMAGES; i++)
   {
      if (m->slots[i].framebuffer)
         m->DestroyFramebuffer(m->device, m->slots[i].framebuffer, NULL);
      image_free(m, &m->slots[i].vectors);
      image_free(m, &m->slots[i].depth);
   }
   for (i = 0; i < VK_MOTION_FORMATS; i++)
      if (m->passes[i])
         m->DestroyRenderPass(m->device, m->passes[i], NULL);
   for (i = 0; i < VK_MOTION_LOCATIONS; i++)
      if (m->fragment[i])
         m->DestroyShaderModule(m->device, m->fragment[i], NULL);
   if (m->pool)
      m->DestroyDescriptorPool(m->device, m->pool, NULL);
   if (m->history_set)
      m->DestroyDescriptorSetLayout(m->device, m->history_set, NULL);
   if (m->empty_set)
      m->DestroyDescriptorSetLayout(m->device, m->empty_set, NULL);
   if (m->history_buffer)
      m->DestroyBuffer(m->device, m->history_buffer, NULL);
   if (m->history_memory)
      m->FreeMemory(m->device, m->history_memory, NULL);
   free(m->pipelines);
   free(m->draws);
   free(m->queue_cells);
   free(m);
}

VkPipeline vk_motion_pipeline(vk_motion *m, const vk_motion_recipe *recipe, VkPipelineLayout *layout)
{
   const int format = format_index(recipe->depth_format);
   uint64_t key;
   uint32_t i, probes;
   if (format < 0)
      return VK_NULL_HANDLE;
   key = recipe_key(recipe, (unsigned)format);
   i = (uint32_t)(key >> 20) & (VK_MOTION_PIPELINES - 1);
   for (probes = 0; probes < 32; probes++, i = (i + 1) & (VK_MOTION_PIPELINES - 1))
   {
      struct vk_motion_pipeline_slot *slot = &m->pipelines[i];
      if (slot->key == key)
      {
         if (retro_atomic_load_acquire_int(&slot->state) != SLOT_READY)
            return VK_NULL_HANDLE;
         *layout = slot->layout;
         return slot->pipeline;
      }
      if (!slot->key)
      {
         /* (this thread alone fills a place; the pass's thread takes it
          * from the queue, after it is filled) */
         slot->key = key;
         slot->recipe = *recipe;
         slot->format = (unsigned)format;
         retro_atomic_store_relaxed_int(&slot->state, SLOT_QUEUED);
         if (lf_ring_push(&m->queue, &i))
            retro_eventcount_notify(&m->wake);
         else
            retro_atomic_store_relaxed_int(&slot->state, SLOT_FAILED);
         return VK_NULL_HANDLE;
      }
   }
   return VK_NULL_HANDLE; /* (the table is full there: no motion) */
}

void vk_motion_begin_frame(vk_motion *m)
{
   m->draw_count = 0;
}

void vk_motion_record(vk_motion *m, const vk_motion_draw *draw)
{
   if (m->draw_count < VK_MOTION_MAX_DRAWS)
      m->draws[m->draw_count++] = *draw;
}

/* The slot's images for a scene of this size and format, made again when
 * it changes */
static bool slot_images(vk_motion *m, struct vk_motion_slot *s, VkFormat format, VkImageAspectFlags aspect,
      uint32_t width, uint32_t height)
{
   if (s->vectors.image && s->width == width && s->height == height && s->format == format)
      return true;
   if (s->framebuffer)
      m->DestroyFramebuffer(m->device, s->framebuffer, NULL);
   s->framebuffer = VK_NULL_HANDLE;
   s->framebuffer_depth = VK_NULL_HANDLE;
   image_free(m, &s->vectors);
   image_free(m, &s->depth);
   s->width = width;
   s->height = height;
   s->format = format;
   return image_make(m, &s->vectors, VK_MOTION_VECTOR_FORMAT,
            VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT,
            VK_IMAGE_ASPECT_COLOR_BIT, width, height)
         && image_make(m, &s->depth, format,
            VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
            aspect & VK_IMAGE_ASPECT_DEPTH_BIT, width, height);
}

static void barrier(vk_motion *m, VkCommandBuffer cmd, VkImage image, VkImageAspectFlags aspect,
      VkImageLayout from, VkImageLayout to, VkAccessFlags src_access, VkAccessFlags dst_access,
      VkPipelineStageFlags src, VkPipelineStageFlags dst)
{
   VkImageMemoryBarrier b;
   memset(&b, 0, sizeof(b));
   b.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
   b.srcAccessMask = src_access;
   b.dstAccessMask = dst_access;
   b.oldLayout = from;
   b.newLayout = to;
   b.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
   b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
   b.image = image;
   b.subresourceRange.aspectMask = aspect;
   b.subresourceRange.levelCount = 1;
   b.subresourceRange.layerCount = 1;
   m->CmdPipelineBarrier(cmd, src, dst, 0, 0, NULL, 0, NULL, 1, &b);
}

bool vk_motion_run(vk_motion *m, VkCommandBuffer cmd, VkImage depth, VkImageView depth_view,
      VkFormat depth_format, VkImageAspectFlags depth_aspect, uint32_t width, uint32_t height, unsigned slot,
      struct retro_hw_upscaler_image *vectors, struct retro_hw_upscaler_image *depth_out)
{
   struct vk_motion_slot *s;
   const int format = format_index(depth_format);
   VkRenderPassBeginInfo begin;
   VkClearValue clear[2];
   VkMemoryBarrier history;
   VkImageCopy copy;
   float scale[2];
   uint32_t d;
   if (slot >= VK_MOTION_MAX_IMAGES || format < 0 || !m->passes[format] || !width || !height)
      return false;
   s = &m->slots[slot];
   if (!slot_images(m, s, depth_format, depth_aspect, width, height))
      return false;
   if (s->framebuffer_depth != depth_view)
   {
      VkImageView views[2];
      VkFramebufferCreateInfo fb;
      if (s->framebuffer)
         m->DestroyFramebuffer(m->device, s->framebuffer, NULL);
      views[0] = s->vectors.view;
      views[1] = depth_view;
      memset(&fb, 0, sizeof(fb));
      fb.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
      fb.renderPass = m->passes[format];
      fb.attachmentCount = 2;
      fb.pAttachments = views;
      fb.width = width;
      fb.height = height;
      fb.layers = 1;
      if (m->CreateFramebuffer(m->device, &fb, NULL, &s->framebuffer) != VK_SUCCESS)
      {
         s->framebuffer = VK_NULL_HANDLE;
         s->framebuffer_depth = VK_NULL_HANDLE;
         return false;
      }
      s->framebuffer_depth = depth_view;
   }
   if (!m->history_cleared)
   {
      /* (the history read before anything is written reads as zero) */
      m->CmdFillBuffer(cmd, m->history_buffer, 0, VK_WHOLE_SIZE, 0);
      m->history_cleared = true;
   }
   /* the history written by the frame before (and filled), read and
    * written now; the scene's depth written as an attachment, read as one */
   memset(&history, 0, sizeof(history));
   history.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
   history.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT | VK_ACCESS_TRANSFER_WRITE_BIT
         | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
   history.dstAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT
         | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT;
   m->CmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_TRANSFER_BIT
         | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT,
         VK_PIPELINE_STAGE_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT, 0, 1, &history, 0, NULL, 0, NULL);

   memset(clear, 0, sizeof(clear));
   memset(&begin, 0, sizeof(begin));
   begin.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
   begin.renderPass = m->passes[format];
   begin.framebuffer = s->framebuffer;
   begin.renderArea.extent.width = width;
   begin.renderArea.extent.height = height;
   begin.clearValueCount = 2;
   begin.pClearValues = clear;
   m->CmdBeginRenderPass(cmd, &begin, VK_SUBPASS_CONTENTS_INLINE);
   for (d = 0; d < m->draw_count; d++)
   {
      const vk_motion_draw *dr = &m->draws[d];
      uint32_t b;
      /* (NDC to pixels, y as the viewport has it: the renderer's is
       * flipped) */
      scale[0] = 0.5f * dr->viewport.width;
      scale[1] = 0.5f * dr->viewport.height;
      m->CmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, dr->pipeline);
      if (dr->vertex_set)
         m->CmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, dr->layout, 0, 1, &dr->vertex_set,
               dr->offset_count, dr->offsets);
      m->CmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, dr->layout, 3, 1, &m->history, 0, NULL);
      m->CmdPushConstants(cmd, dr->layout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
            0, 32, dr->push);
      m->CmdPushConstants(cmd, dr->layout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT,
            32, 8, scale);
      for (b = 0; b < VK_MOTION_MAX_BINDINGS; b++)
         if (dr->buffer_mask & (1u << b))
            m->CmdBindVertexBuffers(cmd, b, 1, &dr->buffers[b], &dr->buffer_offsets[b]);
      m->CmdSetViewport(cmd, 0, 1, &dr->viewport);
      m->CmdSetScissor(cmd, 0, 1, &dr->scissor);
      if (dr->index_buffer)
      {
         m->CmdBindIndexBuffer(cmd, dr->index_buffer, dr->index_offset, dr->index_type);
         m->CmdDrawIndexed(cmd, dr->count, dr->instances, 0, (int32_t)dr->first_vertex_or_base, dr->first_instance);
      }
      else
         m->CmdDraw(cmd, dr->count, dr->instances, dr->first_vertex_or_base, dr->first_instance);
   }
   m->CmdEndRenderPass(cmd);

   /* the depth beside the vectors, as the frontend reads it */
   barrier(m, cmd, s->depth.image, depth_aspect & VK_IMAGE_ASPECT_DEPTH_BIT, VK_IMAGE_LAYOUT_UNDEFINED,
         VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 0, VK_ACCESS_TRANSFER_WRITE_BIT,
         VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
   barrier(m, cmd, depth, depth_aspect, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_GENERAL,
         VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT, VK_ACCESS_TRANSFER_READ_BIT,
         VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
   memset(&copy, 0, sizeof(copy));
   copy.srcSubresource.aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT;
   copy.srcSubresource.layerCount = 1;
   copy.dstSubresource = copy.srcSubresource;
   copy.extent.width = width;
   copy.extent.height = height;
   copy.extent.depth = 1;
   m->CmdCopyImage(cmd, depth, VK_IMAGE_LAYOUT_GENERAL, s->depth.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &copy);
   barrier(m, cmd, s->depth.image, depth_aspect & VK_IMAGE_ASPECT_DEPTH_BIT, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
         VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT,
         VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
   /* the scene's depth written again by the next frame's draws */
   barrier(m, cmd, depth, depth_aspect, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_GENERAL,
         VK_ACCESS_TRANSFER_READ_BIT, VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
         VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT);

   memset(vectors, 0, sizeof(*vectors));
   vectors->image = (uint64_t)(uintptr_t)s->vectors.image;
   vectors->view = (uint64_t)(uintptr_t)s->vectors.view;
   vectors->format = (unsigned)VK_MOTION_VECTOR_FORMAT;
   vectors->state = (unsigned)VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
   vectors->width = width;
   vectors->height = height;
   memset(depth_out, 0, sizeof(*depth_out));
   depth_out->image = (uint64_t)(uintptr_t)s->depth.image;
   depth_out->view = (uint64_t)(uintptr_t)s->depth.view;
   depth_out->format = (unsigned)depth_format;
   depth_out->state = (unsigned)VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
   depth_out->width = width;
   depth_out->height = height;
   return true;
}
