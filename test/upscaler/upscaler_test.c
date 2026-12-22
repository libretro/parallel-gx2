/* The temporal upscaler (upscaler.c, spirv_motion.c, vk_motion.c):
 *  - the request, the jitter, the reset, the frame time and the scene
 *    chosen, against a frontend of the test's;
 *  - draws matched frame to frame by signature and ordinal;
 *  - a vertex shader's motion variant, written for spirv-val (argv[1]);
 *  - on a Vulkan device (lavapipe in CI), a quad's depth drawn in two frames
 *    at two places and the motion vector pass run after each: the second
 *    frame's vectors, read back, are the quad's move in pixels where it is
 *    and zero elsewhere, and the first's zero (nothing before it).
 * C89. */

#if !defined(_WIN32) && !defined(__APPLE__)
#define _POSIX_C_SOURCE 200809L
#endif

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#else
#include <dlfcn.h>
#endif

#ifndef _WIN32
#include <retro_timers.h>
#endif
#include <retro_atomic.h>
#include <rthreads/rthreads.h>

#include <gfx/shaders/rslc.h>

#include "Cafe/HW/Latte/Renderer/upscaler.h"
#include "Cafe/HW/Latte/Renderer/Vulkan/vk_motion.h"
#include "util/spirv/spirv_motion.h"

static int s_failures;
#define CHECK(x) do { if (!(x)) { printf("%s:%d: CHECK(%s)\n", __FILE__, __LINE__, #x); s_failures++; } } while (0)

/* ------------------------------------------------------------------ */
/* A frontend                                                          */
/* ------------------------------------------------------------------ */

static bool s_give;
static struct retro_hw_upscaler_request s_req;
static struct retro_hw_upscaler_inputs s_got;
static int s_inputs;

static bool fake_get_request(void *handle, struct retro_hw_upscaler_request *r)
{
   (void)handle;
   if (s_give)
      *r = s_req;
   return s_give;
}

static void fake_set_inputs(void *handle, const struct retro_hw_upscaler_inputs *in)
{
   (void)handle;
   if (!in)
      return;
   s_got = *in;
   s_inputs++;
}

static struct retro_hw_render_upscaler_interface s_iface = {
   RETRO_HW_RENDER_UPSCALER_INTERFACE_VERSION, NULL, fake_get_request, fake_set_inputs };

/* the frontend's poll, taken by the drawing thread */
static bool poll(void)
{
   upscaler_poll();
   return upscaler_begin_frame();
}

/* the depth target every frame draws into (the scene stays the same) */
static uint64_t s_target = 7;
static unsigned s_tw = 1280, s_th = 720;

static void submit(void)
{
   struct retro_hw_upscaler_image a, b;
   upscaler_scene_draw(s_target, s_tw, s_th);
   memset(&a, 0, sizeof(a));
   memset(&b, 0, sizeof(b));
   upscaler_submit(&a, &b, 0);
   upscaler_hand_over();
}

static void test_rules(void)
{
   float x, y, seen_x[16], seen_y[16];
   unsigned i, w, h;
   uint32_t first, first2;
   int32_t prev;

   upscaler_set_interface(NULL);
   CHECK(!upscaler_available());
   CHECK(!poll());
   upscaler_set_interface(&s_iface);
   CHECK(upscaler_available());
   upscaler_set_history(1000);

   /* no request: nothing is jittered, nothing is the scene */
   s_give = false;
   CHECK(!poll());
   upscaler_jitter(&x, &y);
   CHECK(x == 0.f && y == 0.f);
   CHECK(!upscaler_scene_draw(7, 1280, 720));
   CHECK(!upscaler_draw(1, 10, &first, &prev));

   memset(&s_req, 0, sizeof(s_req));
   s_req.output_width = 2560;
   s_req.output_height = 1440;
   s_req.render_width = 1280;
   s_req.render_height = 720;
   s_req.mip_bias = -1.f;
   s_give = true;
   CHECK(poll());
   upscaler_output_size(&w, &h);
   CHECK(w == 2560 && h == 1440);
   upscaler_render_size(&w, &h);
   CHECK(w == 1280 && h == 720);
   CHECK(upscaler_mip_bias() == -1.f);

   /* the scene: the most drawn depth target of the picture's size, from the
    * frame after */
   upscaler_scanned_out(1280, 720);
   CHECK(!upscaler_scene_draw(7, 1280, 720));
   CHECK(!upscaler_scene_draw(7, 1280, 720));
   CHECK(!upscaler_scene_draw(9, 640, 360));
   CHECK(!upscaler_scene_draw(9, 640, 360));
   CHECK(!upscaler_scene_draw(9, 640, 360));
   CHECK(!upscaler_scene_draw(8, 1280, 720));
   s_inputs = 0;
   submit();
   CHECK(s_inputs == 1);
   CHECK(s_got.flags & RETRO_HW_UPSCALER_RESET); /* the first frame */
   CHECK(upscaler_scene() == 7);
   CHECK(upscaler_scene_draw(7, 1280, 720));
   CHECK(!upscaler_scene_draw(8, 1280, 720));

   /* the jitter: in [-0.5, 0.5), not the same two frames running, the
    * frame's handed over with it */
   for (i = 0; i < 16; i++)
   {
      upscaler_jitter(&seen_x[i], &seen_y[i]);
      CHECK(seen_x[i] >= -0.5f && seen_x[i] < 0.5f && seen_y[i] >= -0.5f && seen_y[i] < 0.5f);
      submit();
      CHECK(s_got.jitter_x == seen_x[i] && s_got.jitter_y == seen_y[i]);
      if (i)
         CHECK(seen_x[i] != seen_x[i - 1] || seen_y[i] != seen_y[i - 1]);
   }
   /* Halton (2, 3): the first sample is (1/2, 1/3) less a half */
   upscaler_reset();
   upscaler_jitter(&x, &y);
   CHECK(fabs(x - 0.f) < 1e-6 && fabs(y - (1.f / 3.f - 0.5f)) < 1e-6);
   submit();
   /* ... the second (1/4, 2/3) */
   upscaler_jitter(&x, &y);
   CHECK(fabs(x - (0.25f - 0.5f)) < 1e-6 && fabs(y - (2.f / 3.f - 0.5f)) < 1e-6);
   CHECK(s_got.flags & RETRO_HW_UPSCALER_RESET);
   submit();
   CHECK(!(s_got.flags & RETRO_HW_UPSCALER_RESET));

   /* the frame time: the time since the picture before */
   upscaler_frame_shown(60.0);
   upscaler_frame_shown(60.0);
   submit();
   CHECK(fabs(s_got.frame_time_ms - 2000.0 / 60.0) < 1e-3);

   /* the draws: matched by signature and ordinal, with as many vertices */
   upscaler_scene_draw(7, 1280, 720);
   CHECK(upscaler_draw(100, 10, &first, &prev));
   CHECK(upscaler_draw(100, 20, &first2, &prev));
   CHECK(upscaler_draw(200, 30, &first, &prev));
   submit();
   upscaler_scene_draw(7, 1280, 720);
   CHECK(upscaler_draw(200, 30, &first, &prev)); /* the same, first of its kind */
   CHECK(prev >= 0);
   CHECK(upscaler_draw(100, 10, &first, &prev)); /* 100's first */
   CHECK(prev >= 0);
   CHECK(upscaler_draw(100, 21, &first, &prev)); /* 100's second, another count */
   CHECK(prev == -1);
   CHECK(upscaler_draw(100, 10, &first, &prev)); /* 100's third: none before */
   CHECK(prev == -1);
   {
      /* the halves: this frame's places are not the frame before's */
      const unsigned half = upscaler_history_half();
      CHECK(first / 500 == half);
   }
   /* full: no motion for what does not fit */
   CHECK(!upscaler_draw(300, 1000, &first, &prev));
   submit();
   /* a reset: nothing matched in the frame after it */
   upscaler_scene_draw(7, 1280, 720);
   upscaler_reset();
   CHECK(upscaler_draw(200, 30, &first, &prev));
   CHECK(prev == -1);
   submit();
   /* a restart the frontend's thread asks for: taken with the poll, the
    * frame after it matches nothing and is handed over as a reset */
   CHECK(upscaler_draw(200, 30, &first, &prev));
   submit();
   upscaler_restart();
   CHECK(poll());
   CHECK(upscaler_draw(200, 30, &first, &prev));
   CHECK(prev == -1);
   submit();
   CHECK(s_got.flags & RETRO_HW_UPSCALER_RESET);
   CHECK(upscaler_draw(200, 30, &first, &prev));
   CHECK(prev >= 0);
   submit();
   CHECK(!(s_got.flags & RETRO_HW_UPSCALER_RESET));
   /* another scene: the frame after matches nothing and resets */
   s_target = 9;
   s_tw = 640;
   s_th = 360;
   upscaler_scanned_out(640, 360);
   upscaler_scene_draw(9, 640, 360);
   CHECK(upscaler_draw(200, 30, &first, &prev));
   submit();
   CHECK(upscaler_scene() == 9);
   CHECK(upscaler_draw(200, 30, &first, &prev));
   CHECK(prev == -1);
   submit();
   CHECK(s_got.flags & RETRO_HW_UPSCALER_RESET);

   /* the request withdrawn: nothing is drawn for it */
   s_give = false;
   CHECK(!poll());
   CHECK(!upscaler_scene_draw(9, 640, 360));
   s_inputs = 0;
   submit();
   CHECK(s_inputs == 0);
   upscaler_set_interface(NULL);
}

/* ------------------------------------------------------------------ */
/* Two threads                                                         */
/* ------------------------------------------------------------------ */

/* The frontend's thread polls and hands over, the drawing one begins frames
 * and submits: every request taken and every input handed over is whole
 * (its two halves agree), each newer than the one before */
static retro_atomic_int_t s_stop;
static unsigned s_torn, s_older;

static bool threaded_get_request(void *handle, struct retro_hw_upscaler_request *r)
{
   static unsigned n;
   (void)handle;
   n++;
   memset(r, 0, sizeof(*r));
   r->output_width = 1000 + n;
   r->output_height = 2 * (1000 + n);
   r->render_width = 1000 + n;
   return true;
}

static void threaded_set_inputs(void *handle, const struct retro_hw_upscaler_inputs *in)
{
   static unsigned last;
   (void)handle;
   if (!in)
      return;
   if (in->depth.width * 3 != in->motion_vectors.width)
      s_torn++;
   if (in->depth.width < last)
      s_older++;
   last = in->depth.width;
}

static const struct retro_hw_render_upscaler_interface s_threaded = {
   RETRO_HW_RENDER_UPSCALER_INTERFACE_VERSION, NULL, threaded_get_request, threaded_set_inputs };

static void drawing_thread(void *data)
{
   unsigned frame = 0, last = 0;
   (void)data;
   while (!retro_atomic_load_acquire_int(&s_stop))
   {
      struct retro_hw_upscaler_image a, b;
      unsigned w, h;
      if (upscaler_begin_frame())
      {
         upscaler_output_size(&w, &h);
         if (h != 2 * w)
            s_torn++;
         if (w < last)
            s_older++;
         last = w;
      }
      frame++;
      memset(&a, 0, sizeof(a));
      memset(&b, 0, sizeof(b));
      b.width = frame;
      a.width = 3 * frame;
      upscaler_submit(&a, &b, 0);
   }
}

static void test_threads(void)
{
   sthread_t *t;
   int i;
   upscaler_set_interface(&s_threaded);
   upscaler_set_history(1000);
   s_torn = s_older = 0;
   retro_atomic_store_release_int(&s_stop, 0);
   t = sthread_create(drawing_thread, NULL);
   CHECK(t != NULL);
   if (!t)
      return;
   for (i = 0; i < 20000; i++)
   {
      upscaler_poll();
      upscaler_hand_over();
   }
   retro_atomic_store_release_int(&s_stop, 1);
   sthread_join(t);
   printf("upscaler: 20000 polls and hand-overs beside a drawing thread, %u torn, %u out of order\n", s_torn, s_older);
   CHECK(s_torn == 0 && s_older == 0);
   upscaler_set_interface(NULL);
}

/* ------------------------------------------------------------------ */
/* The motion variant                                                  */
/* ------------------------------------------------------------------ */

/* A vertex shader as the decompiler's GLSL path has it: a block's position,
 * a uniform block with a dynamic offset, a varying of its own */
static const char s_vs[] =
   "#version 450\n"
   "layout(location = 0) in vec2 pos;\n"
   "layout(set = 0, binding = 0) uniform U { vec4 offset; } u;\n"
   "layout(location = 0) out vec4 colour;\n"
   "void main()\n"
   "{\n"
   "   gl_Position = vec4(pos + u.offset.xy, 0.5, 1.0);\n"
   "   colour = vec4(1.0);\n"
   "}\n";

static uint32_t *compile_vs(size_t *words)
{
   char err[256];
   struct rslc_opts opts;
   struct rslc_result res;
   uint32_t *out;
   memset(&opts, 0, sizeof(opts));
   memset(&res, 0, sizeof(res));
   opts.dst = RSLC_DST_SPIRV;
   opts.err = err;
   opts.err_cap = sizeof(err);
   if (!rslc_compile(s_vs, sizeof(s_vs) - 1, RSLC_STAGE_VERTEX, &opts, &res))
   {
      printf("rslc: %s\n", err);
      return NULL;
   }
   *words = res.spirv_len;
   out = (uint32_t *)malloc(res.spirv_len * 4);
   memcpy(out, res.spirv, res.spirv_len * 4);
   rslc_result_free(&res, &opts);
   return out;
}

static uint32_t *s_variant;
static size_t s_variant_words;
static unsigned s_location;

static void test_variant(const char *path)
{
   size_t words = 0;
   uint32_t *vs = compile_vs(&words);
   CHECK(vs != NULL);
   if (!vs)
      return;
   s_variant = (uint32_t *)malloc(SPIRV_MOTION_ROOM(words) * 4);
   s_variant_words = spirv_motion_variant(vs, words, s_variant, SPIRV_MOTION_ROOM(words), &s_location);
   CHECK(s_variant_words > words);
   CHECK(s_location == 1); /* after the shader's own varying */
   /* too little room: refused, nothing written past it */
   CHECK(spirv_motion_variant(vs, words, s_variant, words, NULL) == 0);
   s_variant_words = spirv_motion_variant(vs, words, s_variant, SPIRV_MOTION_ROOM(words), &s_location);
   /* not a module: refused */
   CHECK(spirv_motion_variant(vs, 4, s_variant, SPIRV_MOTION_ROOM(words), NULL) == 0);
   if (path)
   {
      FILE *f = fopen(path, "wb");
      if (f)
      {
         fwrite(s_variant, 4, s_variant_words, f);
         fclose(f);
      }
   }
   free(vs);
}

/* ------------------------------------------------------------------ */
/* The pass on a device                                                */
/* ------------------------------------------------------------------ */

#define W 64
#define H 64

static PFN_vkGetInstanceProcAddr gipa;
#define IFN(name) PFN_vk##name name = (PFN_vk##name)gipa(instance, "vk" #name)
#define DFN(name) PFN_vk##name name = (PFN_vk##name)gdpa(device, "vk" #name)

static uint32_t memory_type(VkPhysicalDeviceMemoryProperties *p, uint32_t bits, VkMemoryPropertyFlags want)
{
   uint32_t i;
   for (i = 0; i < p->memoryTypeCount; i++)
      if ((bits & (1u << i)) && (p->memoryTypes[i].propertyFlags & want) == want)
         return i;
   return 0;
}

static void test_pass(void)
{
   void *lib;
   VkInstance instance = VK_NULL_HANDLE;
   VkInstanceCreateInfo ici;
   VkApplicationInfo app;
   VkPhysicalDevice gpus[8];
   uint32_t gpu_count = 8, q;
   VkPhysicalDevice gpu;
   VkDevice device = VK_NULL_HANDLE;
   VkDeviceQueueCreateInfo qci;
   VkDeviceCreateInfo dci;
   VkPhysicalDeviceFeatures features;
   float priority = 1.f;
   VkQueue queue;
   PFN_vkGetDeviceProcAddr gdpa;
   VkPhysicalDeviceMemoryProperties mem;
   vk_motion *motion;
#ifdef _WIN32
   lib = (void *)LoadLibraryA("vulkan-1.dll");
   if (lib)
      gipa = (PFN_vkGetInstanceProcAddr)(void (*)(void))GetProcAddress((HMODULE)lib, "vkGetInstanceProcAddr");
#else
   lib = dlopen("libvulkan.so.1", RTLD_NOW);
   if (lib)
      *(void **)&gipa = dlsym(lib, "vkGetInstanceProcAddr");
#endif
   if (!gipa)
   {
      printf("skip: no Vulkan loader\n");
      CHECK(!getenv("VN_REQUIRE_DEVICE"));
      return;
   }
   {
      PFN_vkCreateInstance CreateInstance = (PFN_vkCreateInstance)gipa(NULL, "vkCreateInstance");
      memset(&app, 0, sizeof(app));
      app.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
      app.apiVersion = VK_API_VERSION_1_1;
      memset(&ici, 0, sizeof(ici));
      ici.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
      ici.pApplicationInfo = &app;
      if (CreateInstance(&ici, NULL, &instance) != VK_SUCCESS)
      {
         printf("skip: no Vulkan instance\n");
         CHECK(!getenv("VN_REQUIRE_DEVICE"));
         return;
      }
   }
   {
      IFN(EnumeratePhysicalDevices);
      IFN(GetPhysicalDeviceQueueFamilyProperties);
      IFN(GetPhysicalDeviceMemoryProperties);
      IFN(CreateDevice);
      IFN(GetPhysicalDeviceFeatures);
      VkQueueFamilyProperties families[16];
      uint32_t family_count = 16;
      EnumeratePhysicalDevices(instance, &gpu_count, gpus);
      if (!gpu_count)
      {
         printf("skip: no Vulkan device\n");
         CHECK(!getenv("VN_REQUIRE_DEVICE"));
         return;
      }
      gpu = gpus[0];
      GetPhysicalDeviceQueueFamilyProperties(gpu, &family_count, families);
      for (q = 0; q < family_count; q++)
         if (families[q].queueFlags & VK_QUEUE_GRAPHICS_BIT)
            break;
      GetPhysicalDeviceFeatures(gpu, &features);
      if (!features.vertexPipelineStoresAndAtomics)
      {
         printf("skip: no vertex stores\n");
         return;
      }
      if (!features.depthClamp)
      {
         printf("skip: no depth clamp\n");
         return;
      }
      /* (what the core's device has: vertex stores, depth clamp) */
      memset(&features, 0, sizeof(features));
      features.vertexPipelineStoresAndAtomics = VK_TRUE;
      features.depthClamp = VK_TRUE;
      memset(&qci, 0, sizeof(qci));
      qci.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
      qci.queueFamilyIndex = q;
      qci.queueCount = 1;
      qci.pQueuePriorities = &priority;
      memset(&dci, 0, sizeof(dci));
      dci.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
      dci.queueCreateInfoCount = 1;
      dci.pQueueCreateInfos = &qci;
      dci.pEnabledFeatures = &features;
      if (CreateDevice(gpu, &dci, NULL, &device) != VK_SUCCESS)
      {
         CHECK(!"device");
         return;
      }
      GetPhysicalDeviceMemoryProperties(gpu, &mem);
   }
   gdpa = (PFN_vkGetDeviceProcAddr)gipa(instance, "vkGetDeviceProcAddr");
   {
      DFN(GetDeviceQueue);
      GetDeviceQueue(device, q, 0, &queue);
   }
   motion = vk_motion_new(instance, gpu, device, gipa, 4096);
   CHECK(motion != NULL);
   if (motion)
   {
      DFN(CreateImage); DFN(CreateImageView); DFN(GetImageMemoryRequirements); DFN(AllocateMemory);
      DFN(BindImageMemory); DFN(CreateBuffer); DFN(GetBufferMemoryRequirements); DFN(BindBufferMemory);
      DFN(MapMemory); DFN(CreateShaderModule); DFN(CreateDescriptorSetLayout); DFN(CreateDescriptorPool);
      DFN(AllocateDescriptorSets); DFN(UpdateDescriptorSets); DFN(CreateCommandPool); DFN(AllocateCommandBuffers);
      DFN(BeginCommandBuffer); DFN(EndCommandBuffer); DFN(QueueSubmit); DFN(QueueWaitIdle); DFN(DeviceWaitIdle);
      DFN(CmdPipelineBarrier); DFN(CmdClearDepthStencilImage); DFN(CmdCopyImageToBuffer); DFN(ResetCommandBuffer);
      DFN(DestroyImage); DFN(DestroyImageView); DFN(FreeMemory); DFN(DestroyBuffer); DFN(DestroyShaderModule);
      DFN(DestroyDescriptorSetLayout); DFN(DestroyDescriptorPool); DFN(DestroyCommandPool);
      VkImage depth;
      VkImageView depth_view;
      VkDeviceMemory depth_mem, vb_mem, ub_mem, rb_mem;
      VkBuffer vb, ub, rb;
      VkShaderModule variant;
      VkDescriptorSetLayout set_layout;
      VkDescriptorPool pool;
      VkDescriptorSet set;
      VkCommandPool cmd_pool;
      VkCommandBuffer cmd;
      float *vertices, *uniforms;
      float *readback;
      void *p;
      int frame, tries;
      {
         VkImageCreateInfo ii;
         VkImageViewCreateInfo vi;
         VkMemoryRequirements req;
         VkMemoryAllocateInfo ai;
         memset(&ii, 0, sizeof(ii));
         ii.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
         ii.imageType = VK_IMAGE_TYPE_2D;
         ii.format = VK_FORMAT_D32_SFLOAT;
         ii.extent.width = W;
         ii.extent.height = H;
         ii.extent.depth = 1;
         ii.mipLevels = 1;
         ii.arrayLayers = 1;
         ii.samples = VK_SAMPLE_COUNT_1_BIT;
         ii.usage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
         CreateImage(device, &ii, NULL, &depth);
         GetImageMemoryRequirements(device, depth, &req);
         memset(&ai, 0, sizeof(ai));
         ai.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
         ai.allocationSize = req.size;
         ai.memoryTypeIndex = memory_type(&mem, req.memoryTypeBits, 0);
         AllocateMemory(device, &ai, NULL, &depth_mem);
         BindImageMemory(device, depth, depth_mem, 0);
         memset(&vi, 0, sizeof(vi));
         vi.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
         vi.image = depth;
         vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
         vi.format = VK_FORMAT_D32_SFLOAT;
         vi.subresourceRange.aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT;
         vi.subresourceRange.levelCount = 1;
         vi.subresourceRange.layerCount = 1;
         CreateImageView(device, &vi, NULL, &depth_view);
      }
      /* host-visible buffers: the quad, the offsets (one 256-byte slot a
       * frame, by dynamic offset), the readback */
      {
         VkBuffer *bufs[3];
         VkDeviceMemory *mems[3];
         VkDeviceSize sizes[3];
         VkBufferUsageFlags usages[3];
         unsigned k;
         bufs[0] = &vb; bufs[1] = &ub; bufs[2] = &rb;
         mems[0] = &vb_mem; mems[1] = &ub_mem; mems[2] = &rb_mem;
         sizes[0] = 4 * 2 * 4; sizes[1] = 512; sizes[2] = W * H * 4;
         usages[0] = VK_BUFFER_USAGE_VERTEX_BUFFER_BIT;
         usages[1] = VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT;
         usages[2] = VK_BUFFER_USAGE_TRANSFER_DST_BIT;
         for (k = 0; k < 3; k++)
         {
            VkBufferCreateInfo bi;
            VkMemoryRequirements req;
            VkMemoryAllocateInfo ai;
            memset(&bi, 0, sizeof(bi));
            bi.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
            bi.size = sizes[k];
            bi.usage = usages[k];
            CreateBuffer(device, &bi, NULL, bufs[k]);
            GetBufferMemoryRequirements(device, *bufs[k], &req);
            memset(&ai, 0, sizeof(ai));
            ai.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
            ai.allocationSize = req.size;
            ai.memoryTypeIndex = memory_type(&mem, req.memoryTypeBits,
                  VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
            AllocateMemory(device, &ai, NULL, mems[k]);
            BindBufferMemory(device, *bufs[k], *mems[k], 0);
         }
      }
      MapMemory(device, vb_mem, 0, VK_WHOLE_SIZE, 0, &p);
      vertices = (float *)p;
      /* a quad 0.5 wide (16 pixels), as a strip */
      vertices[0] = -0.25f; vertices[1] = -0.25f;
      vertices[2] = 0.25f; vertices[3] = -0.25f;
      vertices[4] = -0.25f; vertices[5] = 0.25f;
      vertices[6] = 0.25f; vertices[7] = 0.25f;
      MapMemory(device, ub_mem, 0, VK_WHOLE_SIZE, 0, &p);
      uniforms = (float *)p;
      memset(uniforms, 0, 512);
      /* frame 0 at (0, 0), frame 1 moved 8 pixels right, 4 down (NDC: the
       * viewport below is flipped, as the renderer's) */
      uniforms[64 + 0] = 0.25f;
      uniforms[64 + 1] = -0.125f;
      MapMemory(device, rb_mem, 0, VK_WHOLE_SIZE, 0, &p);
      readback = (float *)p;
      {
         VkShaderModuleCreateInfo si;
         VkDescriptorSetLayoutBinding b;
         VkDescriptorSetLayoutCreateInfo li;
         VkDescriptorPoolSize ps;
         VkDescriptorPoolCreateInfo pi;
         VkDescriptorSetAllocateInfo sa;
         VkDescriptorBufferInfo dbi;
         VkWriteDescriptorSet w;
         VkCommandPoolCreateInfo cpi;
         VkCommandBufferAllocateInfo cai;
         memset(&si, 0, sizeof(si));
         si.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
         si.codeSize = s_variant_words * 4;
         si.pCode = s_variant;
         CHECK(CreateShaderModule(device, &si, NULL, &variant) == VK_SUCCESS);
         memset(&b, 0, sizeof(b));
         b.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC;
         b.descriptorCount = 1;
         b.stageFlags = VK_SHADER_STAGE_VERTEX_BIT;
         memset(&li, 0, sizeof(li));
         li.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
         li.bindingCount = 1;
         li.pBindings = &b;
         CreateDescriptorSetLayout(device, &li, NULL, &set_layout);
         ps.type = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC;
         ps.descriptorCount = 1;
         memset(&pi, 0, sizeof(pi));
         pi.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
         pi.maxSets = 1;
         pi.poolSizeCount = 1;
         pi.pPoolSizes = &ps;
         CreateDescriptorPool(device, &pi, NULL, &pool);
         memset(&sa, 0, sizeof(sa));
         sa.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
         sa.descriptorPool = pool;
         sa.descriptorSetCount = 1;
         sa.pSetLayouts = &set_layout;
         AllocateDescriptorSets(device, &sa, &set);
         dbi.buffer = ub;
         dbi.offset = 0;
         dbi.range = 16;
         memset(&w, 0, sizeof(w));
         w.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
         w.dstSet = set;
         w.descriptorCount = 1;
         w.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC;
         w.pBufferInfo = &dbi;
         UpdateDescriptorSets(device, 1, &w, 0, NULL);
         memset(&cpi, 0, sizeof(cpi));
         cpi.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
         cpi.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
         cpi.queueFamilyIndex = q;
         CreateCommandPool(device, &cpi, NULL, &cmd_pool);
         memset(&cai, 0, sizeof(cai));
         cai.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
         cai.commandPool = cmd_pool;
         cai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
         cai.commandBufferCount = 1;
         AllocateCommandBuffers(device, &cai, &cmd);
      }
      upscaler_set_interface(&s_iface);
      upscaler_set_history(4096);
      s_give = true;
      /* a frame that chooses the scene: the frames after keep it. The
       * second frame's quad is 8 right and 4 down of the first's, the third
       * back where the first was. */
      poll();
      submit();
      for (frame = 0; frame < 3; frame++)
      {
         vk_motion_recipe recipe;
         vk_motion_draw draw;
         VkPipeline pipeline = VK_NULL_HANDLE;
         VkPipelineLayout layout = VK_NULL_HANDLE;
         VkCommandBufferBeginInfo cbi;
         VkSubmitInfo sub;
         VkClearDepthStencilValue cdv;
         VkImageSubresourceRange range;
         VkBufferImageCopy bic;
         struct retro_hw_upscaler_image vec, dep;
         struct spirv_motion_push push;
         uint32_t first;
         int32_t prev;
         poll();
         memset(&recipe, 0, sizeof(recipe));
         recipe.vertex = variant;
         recipe.location = s_location;
         recipe.vertex_set = set_layout;
         recipe.binding_count = 1;
         recipe.bindings[0].binding = 0;
         recipe.bindings[0].stride = 8;
         recipe.attribute_count = 1;
         recipe.attributes[0].format = VK_FORMAT_R32G32_SFLOAT;
         recipe.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP;
         recipe.cull = VK_CULL_MODE_NONE;
         recipe.depth_test = VK_TRUE;
         recipe.depth_op = VK_COMPARE_OP_LESS;
         recipe.depth_format = VK_FORMAT_D32_SFLOAT;
         /* made on the pass's thread: asked again until it is */
         for (tries = 0; tries < 2000 && !(pipeline = vk_motion_pipeline(motion, &recipe, &layout)); tries++)
#ifdef _WIN32
            Sleep(1);
#else
            retro_sleep(1);
#endif
         CHECK(pipeline != VK_NULL_HANDLE);
         if (!pipeline)
            break;
         CHECK(upscaler_draw(0x1234, 4, &first, &prev));
         CHECK(frame ? prev >= 0 : prev == -1);
         memset(&push, 0, sizeof(push));
         push.first = first;
         push.prev = prev;
         push.per_instance = 4;
         vk_motion_begin_frame(motion);
         memset(&draw, 0, sizeof(draw));
         draw.pipeline = pipeline;
         draw.layout = layout;
         draw.vertex_set = set;
         draw.offset_count = 1;
         draw.offsets[0] = frame == 1 ? 256 : 0;
         draw.buffer_mask = 1;
         draw.buffers[0] = vb;
         draw.count = 4;
         draw.instances = 1;
         draw.viewport.x = 0.f;
         draw.viewport.y = (float)H;
         draw.viewport.width = (float)W;
         draw.viewport.height = -(float)H;
         draw.viewport.maxDepth = 1.f;
         draw.scissor.extent.width = W;
         draw.scissor.extent.height = H;
         memcpy(draw.push, &push, sizeof(push));
         vk_motion_record(motion, &draw);

         memset(&cbi, 0, sizeof(cbi));
         cbi.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
         ResetCommandBuffer(cmd, 0);
         BeginCommandBuffer(cmd, &cbi);
         {
            /* the scene's depth, as its draw left it: the quad at 0.5 over
             * a far plane, drawn here as a clear of all at 0.5 (the pass
             * tests LESS_OR_EQUAL, so the quad's own surface passes) */
            VkImageMemoryBarrier ib;
            memset(&ib, 0, sizeof(ib));
            ib.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
            ib.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
            ib.newLayout = VK_IMAGE_LAYOUT_GENERAL;
            ib.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
            ib.srcQueueFamilyIndex = ib.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            ib.image = depth;
            ib.subresourceRange.aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT;
            ib.subresourceRange.levelCount = 1;
            ib.subresourceRange.layerCount = 1;
            CmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, NULL, 0, NULL, 1, &ib);
            cdv.depth = 0.5f;
            cdv.stencil = 0;
            range = ib.subresourceRange;
            CmdClearDepthStencilImage(cmd, depth, VK_IMAGE_LAYOUT_GENERAL, &cdv, 1, &range);
            ib.oldLayout = VK_IMAGE_LAYOUT_GENERAL;
            ib.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
            ib.dstAccessMask = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT;
            CmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT, 0, 0, NULL, 0, NULL, 1, &ib);
         }
         CHECK(vk_motion_run(motion, cmd, depth, depth_view, VK_FORMAT_D32_SFLOAT, VK_IMAGE_ASPECT_DEPTH_BIT,
               W, H, 0, &vec, &dep));
         CHECK(vec.width == W && dep.width == W && vec.format == (unsigned)VK_FORMAT_R16G16_SFLOAT);
         {
            VkImageMemoryBarrier ib;
            memset(&ib, 0, sizeof(ib));
            ib.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
            ib.oldLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
            ib.newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
            ib.srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
            ib.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
            ib.srcQueueFamilyIndex = ib.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            ib.image = (VkImage)(uintptr_t)vec.image;
            ib.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
            ib.subresourceRange.levelCount = 1;
            ib.subresourceRange.layerCount = 1;
            CmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, NULL, 0, NULL, 1, &ib);
            memset(&bic, 0, sizeof(bic));
            bic.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
            bic.imageSubresource.layerCount = 1;
            bic.imageExtent.width = W;
            bic.imageExtent.height = H;
            bic.imageExtent.depth = 1;
            CmdCopyImageToBuffer(cmd, (VkImage)(uintptr_t)vec.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, rb, 1, &bic);
            ib.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
            ib.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
            ib.srcAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
            ib.dstAccessMask = 0;
            CmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, 0, 0, NULL, 0, NULL, 1, &ib);
         }
         EndCommandBuffer(cmd);
         memset(&sub, 0, sizeof(sub));
         sub.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
         sub.commandBufferCount = 1;
         sub.pCommandBuffers = &cmd;
         QueueSubmit(queue, 1, &sub, VK_NULL_HANDLE);
         QueueWaitIdle(queue);
         {
            /* the vectors: two halves (R16G16_SFLOAT), from each pixel to
             * where it was */
            const uint16_t *px = (const uint16_t *)readback;
            int inside = 0, outside = 0, right = 0, still = 0;
            int x, y;
            for (y = 0; y < H; y++)
               for (x = 0; x < W; x++)
               {
                  const uint16_t hx = px[(y * W + x) * 2], hy = px[(y * W + x) * 2 + 1];
                  /* where the quad is this frame: 16 wide, centred at
                   * (32, 32), moved (8, 4) in the second */
                  const int cx = frame == 1 ? 40 : 32, cy = frame == 1 ? 36 : 32;
                  const int in = x >= cx - 7 && x < cx + 7 && y >= cy - 7 && y < cy + 7;
                  /* -8 and -4 as halves: 0xC800 and 0xC400; none as 0 or -0 */
                  const int zero = (hx & 0x7FFF) == 0 && (hy & 0x7FFF) == 0;
                  if (in)
                  {
                     inside++;
                     if (frame == 1 ? (hx == 0xC800 && hy == 0xC400)
                           : frame == 2 ? (hx == 0x4800 && hy == 0x4400) : zero)
                        right++;
                  }
                  else if (x < cx - 9 || x >= cx + 9 || y < cy - 9 || y >= cy + 9)
                  {
                     outside++;
                     if (zero)
                        still++;
                  }
               }
            printf("upscaler: frame %d: %d of %d pixels of the quad with its vector, %d of %d around it still\n",
                  frame, right, inside, still, outside);
            CHECK(inside > 0 && right == inside);
            CHECK(outside > 0 && still == outside);
         }
         submit();
      }
      upscaler_set_interface(NULL);
      DeviceWaitIdle(device);
      vk_motion_free(motion);
      DestroyCommandPool(device, cmd_pool, NULL);
      DestroyDescriptorPool(device, pool, NULL);
      DestroyDescriptorSetLayout(device, set_layout, NULL);
      DestroyShaderModule(device, variant, NULL);
      DestroyBuffer(device, vb, NULL);
      DestroyBuffer(device, ub, NULL);
      DestroyBuffer(device, rb, NULL);
      FreeMemory(device, vb_mem, NULL);
      FreeMemory(device, ub_mem, NULL);
      FreeMemory(device, rb_mem, NULL);
      DestroyImageView(device, depth_view, NULL);
      DestroyImage(device, depth, NULL);
      FreeMemory(device, depth_mem, NULL);
   }
   {
      PFN_vkDestroyDevice DestroyDevice = (PFN_vkDestroyDevice)gdpa(device, "vkDestroyDevice");
      DestroyDevice(device, NULL);
   }
   /* (the instance, and with it the driver, stay to the end: what the
    * driver's own threads keep is named by it, lsan.supp) */
   (void)lib;
}

int main(int argc, char **argv)
{
   test_rules();
   test_threads();
   test_variant(argc > 1 ? argv[1] : NULL);
   if (s_variant)
      test_pass();
   free(s_variant);
   printf(s_failures ? "upscaler_test: %d failure(s)\n" : "upscaler_test: all passed\n", s_failures);
   return s_failures ? 1 : 0;
}
