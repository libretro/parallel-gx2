/* A frontend of the test's that runs a title in the core and checks one of
 * its frames: the core's own renderer for each graphics API, through the
 * interface a frontend gives it (libretro_vulkan.h, version 2 of
 * libretro_d3d11.h and libretro_d3d12.h), the frame read back from what
 * the core hands over.
 *
 *   title_frames <core> <title> <vulkan|d3d11|d3d12> <frames> <out.ppm>
 *
 * The core's directories are TITLE_FRAMES_DIR (made beforehand). The frame
 * checked is the last one handed over by the time <frames> have run,
 * written as a binary PPM; nothing handed over is a failure. The checks
 * are the pixels title/main.c draws (s_probes), at the output's own size.
 * Then the core is unloaded: a teardown that has not returned in a minute
 * is a failure (none with TITLE_FRAMES_SKIP_TEARDOWN: the process ends
 * there). Direct3D only on Windows, on WARP unless
 * TITLE_FRAMES_HARDWARE is set (wine has no WARP). C89. */

#ifdef _WIN32
#define COBJMACROS
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <initguid.h>
#include <d3d11.h>
#include <d3d12.h>
#include <dxgi1_4.h>
#else
#include <dlfcn.h>
#include <pthread.h>
#endif
#ifdef _WIN32
#include <process.h>
#else
#include <unistd.h>
#endif
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define VK_NO_PROTOTYPES
#include <vulkan/vulkan.h>
#include <libretro.h>
#include "libretro/libretro_vulkan.h"
#ifdef _WIN32
#include <libretro_d3d11.h>
#include <libretro_d3d12.h>
#endif

enum api { API_VULKAN, API_D3D11, API_D3D12 };

static enum api s_api;
static const char *s_dir;
static struct retro_hw_render_callback s_hw;
static int s_hw_set;
static const struct retro_hw_render_context_negotiation_interface_vulkan *s_vk_neg;
static int s_verbose;

/* the frame last handed over, as RGBA rows */
static unsigned char *s_frame;
static unsigned s_frame_w, s_frame_h, s_frames_valid;
static int s_capture;

/* ---- the core ---------------------------------------------------------- */

typedef void (*pfn_void)(void);
static void (*core_set_environment)(retro_environment_t);
static void (*core_set_video_refresh)(retro_video_refresh_t);
static void (*core_set_audio_sample)(retro_audio_sample_t);
static void (*core_set_audio_sample_batch)(retro_audio_sample_batch_t);
static void (*core_set_input_poll)(retro_input_poll_t);
static void (*core_set_input_state)(retro_input_state_t);
static void (*core_init)(void);
static void (*core_deinit)(void);
static bool (*core_load_game)(const struct retro_game_info *);
static void (*core_unload_game)(void);
static void (*core_run)(void);

#ifdef _WIN32
static HMODULE s_core;
static pfn_void sym(const char *name) { return (pfn_void)GetProcAddress(s_core, name); }
#else
static void *s_core;
static pfn_void sym(const char *name)
{
   pfn_void f;
   void *p = dlsym(s_core, name);
   memcpy(&f, &p, sizeof(f));
   return f;
}
#endif

/* ---- Vulkan -------------------------------------------------------------- */

static PFN_vkGetInstanceProcAddr s_gipa;
static PFN_vkGetDeviceProcAddr s_gdpa;
static VkInstance s_instance;
static struct retro_vulkan_context s_vk;
static struct retro_hw_render_interface_vulkan s_vk_iface;
static struct retro_vulkan_image s_vk_image;
static int s_vk_image_set;
static unsigned s_vk_index;
#ifdef _WIN32
static CRITICAL_SECTION s_queue_lock;
#else
static pthread_mutex_t s_queue_lock = PTHREAD_MUTEX_INITIALIZER;
#endif

static void vk_set_image(void *h, const struct retro_vulkan_image *image, uint32_t n, const VkSemaphore *sem,
      uint32_t family)
{
   (void)h; (void)n; (void)sem; (void)family;
   s_vk_image = *image;
   s_vk_image_set = 1;
}
static uint32_t vk_sync_index(void *h) { (void)h; return s_vk_index; }
static uint32_t vk_sync_mask(void *h) { (void)h; return 3u; }
static void vk_set_cmd(void *h, uint32_t n, const VkCommandBuffer *c) { (void)h; (void)n; (void)c; }
static void vk_wait_index(void *h) { (void)h; }
static void vk_lock(void *h)
{
   (void)h;
#ifdef _WIN32
   EnterCriticalSection(&s_queue_lock);
#else
   pthread_mutex_lock(&s_queue_lock);
#endif
}
static void vk_unlock(void *h)
{
   (void)h;
#ifdef _WIN32
   LeaveCriticalSection(&s_queue_lock);
#else
   pthread_mutex_unlock(&s_queue_lock);
#endif
}
static void vk_signal(void *h, VkSemaphore s) { (void)h; (void)s; }

static int vk_make(void)
{
   PFN_vkCreateInstance create_instance;
   VkApplicationInfo app;
   VkInstanceCreateInfo ici;
#ifdef _WIN32
   HMODULE loader = LoadLibraryA("vulkan-1.dll");
   s_gipa = loader ? (PFN_vkGetInstanceProcAddr)(void (*)(void))GetProcAddress(loader, "vkGetInstanceProcAddr") : NULL;
   InitializeCriticalSection(&s_queue_lock);
#else
   void *loader = dlopen("libvulkan.so.1", RTLD_NOW);
   void *p = loader ? dlsym(loader, "vkGetInstanceProcAddr") : NULL;
   memcpy(&s_gipa, &p, sizeof(p));
#endif
   if (!s_gipa || !s_vk_neg || !s_vk_neg->create_device)
   {
      printf("title_frames: no Vulkan loader, or no negotiation from the core\n");
      return 0;
   }
   create_instance = (PFN_vkCreateInstance)s_gipa(NULL, "vkCreateInstance");
   memset(&app, 0, sizeof(app));
   app.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
   app.apiVersion = VK_API_VERSION_1_1;
   if (s_vk_neg->get_application_info && s_vk_neg->get_application_info())
      app = *s_vk_neg->get_application_info();
   if (app.apiVersion < VK_API_VERSION_1_1)
      app.apiVersion = VK_API_VERSION_1_1;
   memset(&ici, 0, sizeof(ici));
   ici.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
   ici.pApplicationInfo = &app;
   if (create_instance(&ici, NULL, &s_instance) != VK_SUCCESS)
   {
      printf("title_frames: no Vulkan instance\n");
      return 0;
   }
   memset(&s_vk, 0, sizeof(s_vk));
   if (!s_vk_neg->create_device(&s_vk, s_instance, VK_NULL_HANDLE, VK_NULL_HANDLE, s_gipa, NULL, 0, NULL, 0, NULL))
   {
      printf("title_frames: the core made no Vulkan device\n");
      return 0;
   }
   s_gdpa = (PFN_vkGetDeviceProcAddr)s_gipa(s_instance, "vkGetDeviceProcAddr");
   memset(&s_vk_iface, 0, sizeof(s_vk_iface));
   s_vk_iface.interface_type = RETRO_HW_RENDER_INTERFACE_VULKAN;
   s_vk_iface.interface_version = RETRO_HW_RENDER_INTERFACE_VULKAN_VERSION;
   s_vk_iface.instance = s_instance;
   s_vk_iface.gpu = s_vk.gpu;
   s_vk_iface.device = s_vk.device;
   s_vk_iface.get_device_proc_addr = s_gdpa;
   s_vk_iface.get_instance_proc_addr = s_gipa;
   s_vk_iface.queue = s_vk.queue;
   s_vk_iface.queue_index = s_vk.queue_family_index;
   s_vk_iface.set_image = vk_set_image;
   s_vk_iface.get_sync_index = vk_sync_index;
   s_vk_iface.get_sync_index_mask = vk_sync_mask;
   s_vk_iface.set_command_buffers = vk_set_cmd;
   s_vk_iface.wait_sync_index = vk_wait_index;
   s_vk_iface.lock_queue = vk_lock;
   s_vk_iface.unlock_queue = vk_unlock;
   s_vk_iface.set_signal_semaphore = vk_signal;
   return 1;
}

#define VKF(name) PFN_##name name = (PFN_##name)s_gdpa(dev, #name)

/* The image handed over, read back: copied into a buffer on the core's
 * queue (after all the core has submitted), waited for */
static int vk_read(unsigned w, unsigned h)
{
   VkDevice dev = s_vk.device;
   VKF(vkCreateBuffer); VKF(vkGetBufferMemoryRequirements); VKF(vkAllocateMemory); VKF(vkBindBufferMemory);
   VKF(vkCreateCommandPool); VKF(vkAllocateCommandBuffers); VKF(vkBeginCommandBuffer); VKF(vkEndCommandBuffer);
   VKF(vkCmdPipelineBarrier); VKF(vkCmdCopyImageToBuffer); VKF(vkQueueSubmit); VKF(vkQueueWaitIdle);
   VKF(vkMapMemory); VKF(vkUnmapMemory); VKF(vkDestroyBuffer); VKF(vkFreeMemory); VKF(vkDestroyCommandPool);
   PFN_vkGetPhysicalDeviceMemoryProperties mem_props =
      (PFN_vkGetPhysicalDeviceMemoryProperties)s_gipa(s_instance, "vkGetPhysicalDeviceMemoryProperties");
   VkPhysicalDeviceMemoryProperties mp;
   VkBufferCreateInfo bci;
   VkMemoryRequirements req;
   VkMemoryAllocateInfo mai;
   VkCommandPoolCreateInfo pci;
   VkCommandBufferAllocateInfo cai;
   VkCommandBufferBeginInfo cbi;
   VkImageMemoryBarrier b;
   VkBufferImageCopy copy;
   VkSubmitInfo si;
   VkBuffer buf;
   VkDeviceMemory mem;
   VkCommandPool pool;
   VkCommandBuffer cb;
   void *p;
   uint32_t i;
   memset(&bci, 0, sizeof(bci));
   bci.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
   bci.size = (VkDeviceSize)w * h * 4;
   bci.usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT;
   if (vkCreateBuffer(dev, &bci, NULL, &buf) != VK_SUCCESS)
      return 0;
   vkGetBufferMemoryRequirements(dev, buf, &req);
   mem_props(s_vk.gpu, &mp);
   memset(&mai, 0, sizeof(mai));
   mai.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
   mai.allocationSize = req.size;
   for (i = 0; i < mp.memoryTypeCount; i++)
      if ((req.memoryTypeBits >> i & 1) && (mp.memoryTypes[i].propertyFlags
            & (VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT))
            == (VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT))
         break;
   mai.memoryTypeIndex = i;
   if (i == mp.memoryTypeCount || vkAllocateMemory(dev, &mai, NULL, &mem) != VK_SUCCESS)
      return 0;
   vkBindBufferMemory(dev, buf, mem, 0);
   memset(&pci, 0, sizeof(pci));
   pci.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
   pci.queueFamilyIndex = s_vk.queue_family_index;
   vkCreateCommandPool(dev, &pci, NULL, &pool);
   memset(&cai, 0, sizeof(cai));
   cai.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
   cai.commandPool = pool;
   cai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
   cai.commandBufferCount = 1;
   vkAllocateCommandBuffers(dev, &cai, &cb);
   memset(&cbi, 0, sizeof(cbi));
   cbi.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
   vkBeginCommandBuffer(cb, &cbi);
   memset(&b, 0, sizeof(b));
   b.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
   b.srcAccessMask = VK_ACCESS_MEMORY_WRITE_BIT;
   b.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
   b.oldLayout = s_vk_image.image_layout;
   b.newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
   b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
   b.image = s_vk_image.create_info.image;
   b.subresourceRange = s_vk_image.create_info.subresourceRange;
   vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, NULL, 0, NULL, 1, &b);
   memset(&copy, 0, sizeof(copy));
   copy.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
   copy.imageSubresource.layerCount = 1;
   copy.imageExtent.width = w;
   copy.imageExtent.height = h;
   copy.imageExtent.depth = 1;
   vkCmdCopyImageToBuffer(cb, b.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, buf, 1, &copy);
   b.srcAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
   b.dstAccessMask = VK_ACCESS_MEMORY_READ_BIT;
   b.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
   b.newLayout = s_vk_image.image_layout;
   vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, NULL, 0, NULL, 1, &b);
   vkEndCommandBuffer(cb);
   memset(&si, 0, sizeof(si));
   si.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
   si.commandBufferCount = 1;
   si.pCommandBuffers = &cb;
   vk_lock(NULL);
   vkQueueSubmit(s_vk.queue, 1, &si, VK_NULL_HANDLE);
   vkQueueWaitIdle(s_vk.queue);
   vk_unlock(NULL);
   if (vkMapMemory(dev, mem, 0, bci.size, 0, &p) == VK_SUCCESS)
   {
      memcpy(s_frame, p, (size_t)bci.size);
      vkUnmapMemory(dev, mem);
   }
   vkDestroyCommandPool(dev, pool, NULL);
   vkDestroyBuffer(dev, buf, NULL);
   vkFreeMemory(dev, mem, NULL);
   return 1;
}

/* ---- Direct3D -------------------------------------------------------------- */

#ifdef _WIN32
static ID3D11Device *s_d11;
static ID3D11DeviceContext *s_c11;
static struct retro_hw_render_interface_d3d11 s_d11_iface;
static ID3D11Texture2D *s_d11_tex;
static CRITICAL_SECTION s_ctx_lock;
static int s_ctx_used;
static unsigned s_d11_index;

static bool d11_lock(void *h)
{
   int used;
   (void)h;
   EnterCriticalSection(&s_ctx_lock);
   used = s_ctx_used;
   s_ctx_used = 0;
   return used != 0;
}
static void d11_unlock(void *h) { (void)h; LeaveCriticalSection(&s_ctx_lock); }
static unsigned s_d11_sets;
static void d11_set_texture(void *h, ID3D11Texture2D *t) { (void)h; s_d11_tex = t; s_d11_sets++; }
static unsigned d11_index(void *h) { (void)h; return s_d11_index; }
static unsigned d11_mask(void *h) { (void)h; return 3u; }
static void d11_wait(void *h) { (void)h; }

typedef HRESULT (WINAPI *pfn_d3d11_create)(IDXGIAdapter *, D3D_DRIVER_TYPE, HMODULE, UINT, const D3D_FEATURE_LEVEL *,
      UINT, UINT, ID3D11Device **, D3D_FEATURE_LEVEL *, ID3D11DeviceContext **);

static int d11_make(void)
{
   HMODULE m = LoadLibraryA("d3d11.dll");
   pfn_d3d11_create create = m ? (pfn_d3d11_create)(void (*)(void))GetProcAddress(m, "D3D11CreateDevice") : NULL;
   D3D_FEATURE_LEVEL want = D3D_FEATURE_LEVEL_11_1, got;
   const D3D_DRIVER_TYPE type = getenv("TITLE_FRAMES_HARDWARE") ? D3D_DRIVER_TYPE_HARDWARE : D3D_DRIVER_TYPE_WARP;
   if (!create || FAILED(create(NULL, type, NULL, 0, &want, 1, D3D11_SDK_VERSION, &s_d11, &got, &s_c11)))
   {
      printf("title_frames: no Direct3D 11.1 device\n");
      return 0;
   }
   InitializeCriticalSection(&s_ctx_lock);
   memset(&s_d11_iface, 0, sizeof(s_d11_iface));
   s_d11_iface.interface_type = RETRO_HW_RENDER_INTERFACE_D3D11;
   s_d11_iface.interface_version = RETRO_HW_RENDER_INTERFACE_D3D11_VERSION_2;
   s_d11_iface.device = s_d11;
   s_d11_iface.context = s_c11;
   s_d11_iface.featureLevel = got;
   s_d11_iface.lock_context = d11_lock;
   s_d11_iface.unlock_context = d11_unlock;
   s_d11_iface.set_texture = d11_set_texture;
   s_d11_iface.get_sync_index = d11_index;
   s_d11_iface.get_sync_index_mask = d11_mask;
   s_d11_iface.wait_sync_index = d11_wait;
   return 1;
}

static int d11_read(unsigned w, unsigned h)
{
   D3D11_TEXTURE2D_DESC desc;
   ID3D11Texture2D *staging = NULL;
   D3D11_MAPPED_SUBRESOURCE m;
   D3D11_BOX box;
   unsigned y;
   if (!s_d11_tex)
      return 0;
   ID3D11Texture2D_GetDesc(s_d11_tex, &desc);
   if (s_verbose)
      printf("title_frames: d3d11 texture %ux%u format %d, %u handed over\n", desc.Width, desc.Height, (int)desc.Format, s_d11_sets);
   desc.Width = w;
   desc.Height = h;
   desc.MipLevels = desc.ArraySize = 1;
   desc.Usage = D3D11_USAGE_STAGING;
   desc.BindFlags = 0;
   desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
   desc.MiscFlags = 0;
   EnterCriticalSection(&s_ctx_lock);
   s_ctx_used = 1;
   if (FAILED(ID3D11Device_CreateTexture2D(s_d11, &desc, NULL, &staging)))
   {
      LeaveCriticalSection(&s_ctx_lock);
      return 0;
   }
   box.left = box.top = box.front = 0;
   box.right = w;
   box.bottom = h;
   box.back = 1;
   ID3D11DeviceContext_CopySubresourceRegion(s_c11, (ID3D11Resource *)staging, 0, 0, 0, 0, (ID3D11Resource *)s_d11_tex, 0, &box);
   if (SUCCEEDED(ID3D11DeviceContext_Map(s_c11, (ID3D11Resource *)staging, 0, D3D11_MAP_READ, 0, &m)))
   {
      for (y = 0; y < h; y++)
         memcpy(s_frame + (size_t)y * w * 4, (unsigned char *)m.pData + (size_t)y * m.RowPitch, (size_t)w * 4);
      ID3D11DeviceContext_Unmap(s_c11, (ID3D11Resource *)staging, 0);
   }
   ID3D11Texture2D_Release(staging);
   LeaveCriticalSection(&s_ctx_lock);
   return 1;
}

static ID3D12Device *s_d12;
static ID3D12CommandQueue *s_q12;
static struct retro_hw_render_interface_d3d12 s_d12_iface;
static ID3D12Resource *s_d12_tex;
static ID3D12Fence *s_d12_fence;
static UINT64 s_d12_value;
static unsigned s_d12_index;

static void d12_set_texture(void *h, ID3D12Resource *t, DXGI_FORMAT f) { (void)h; (void)f; s_d12_tex = t; s_d12_fence = NULL; }
static void d12_set_fenced(void *h, ID3D12Resource *t, DXGI_FORMAT f, ID3D12Fence *fence, UINT64 v)
{
   (void)h; (void)f;
   s_d12_tex = t;
   s_d12_fence = fence;
   s_d12_value = v;
}
static unsigned d12_index(void *h) { (void)h; return s_d12_index; }
static unsigned d12_mask(void *h) { (void)h; return 3u; }
static void d12_wait(void *h) { (void)h; }

typedef HRESULT (WINAPI *pfn_d3d12_create)(IUnknown *, D3D_FEATURE_LEVEL, REFIID, void **);
typedef HRESULT (WINAPI *pfn_create_factory)(REFIID, void **);

static int d12_make(void)
{
   HMODULE m = LoadLibraryA("d3d12.dll"), dxgi = LoadLibraryA("dxgi.dll");
   pfn_d3d12_create create = m ? (pfn_d3d12_create)(void (*)(void))GetProcAddress(m, "D3D12CreateDevice") : NULL;
   pfn_create_factory factory_make = dxgi
      ? (pfn_create_factory)(void (*)(void))GetProcAddress(dxgi, "CreateDXGIFactory1") : NULL;
   IDXGIFactory4 *factory = NULL;
   IUnknown *adapter = NULL;
   D3D12_COMMAND_QUEUE_DESC qd;
   HRESULT hr;
   if (!getenv("TITLE_FRAMES_HARDWARE") && factory_make
         && SUCCEEDED(factory_make(&IID_IDXGIFactory4, (void **)&factory)))
   {
      IDXGIFactory4_EnumWarpAdapter(factory, &IID_IUnknown, (void **)&adapter);
      IDXGIFactory4_Release(factory);
   }
   hr = create ? create(adapter, D3D_FEATURE_LEVEL_11_0, &IID_ID3D12Device, (void **)&s_d12) : E_FAIL;
   if (adapter)
      IUnknown_Release(adapter);
   if (FAILED(hr))
   {
      printf("title_frames: no Direct3D 12 device\n");
      return 0;
   }
   memset(&qd, 0, sizeof(qd));
   qd.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
   if (FAILED(ID3D12Device_CreateCommandQueue(s_d12, &qd, &IID_ID3D12CommandQueue, (void **)&s_q12)))
      return 0;
   memset(&s_d12_iface, 0, sizeof(s_d12_iface));
   s_d12_iface.interface_type = RETRO_HW_RENDER_INTERFACE_D3D12;
   s_d12_iface.interface_version = RETRO_HW_RENDER_INTERFACE_D3D12_VERSION_2;
   s_d12_iface.device = s_d12;
   s_d12_iface.queue = s_q12;
   s_d12_iface.required_state = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
   s_d12_iface.set_texture = d12_set_texture;
   s_d12_iface.get_sync_index = d12_index;
   s_d12_iface.get_sync_index_mask = d12_mask;
   s_d12_iface.wait_sync_index = d12_wait;
   s_d12_iface.set_texture_fenced = d12_set_fenced;
   return 1;
}

/* the texture handed over, read back once the core's fence says it is
 * drawn: copied on the queue into a readback buffer, waited for */
static int d12_read(unsigned w, unsigned h)
{
   D3D12_RESOURCE_DESC desc;
   D3D12_PLACED_SUBRESOURCE_FOOTPRINT fp;
   D3D12_HEAP_PROPERTIES hp;
   D3D12_RESOURCE_DESC bd;
   D3D12_TEXTURE_COPY_LOCATION dst, src;
   D3D12_RESOURCE_BARRIER b;
   D3D12_BOX box;
   ID3D12Resource *rb = NULL;
   ID3D12CommandAllocator *alloc = NULL;
   ID3D12GraphicsCommandList *list = NULL;
   ID3D12Fence *fence = NULL;
   HANDLE ev;
   UINT64 total = 0;
   unsigned char *m;
   unsigned y;
   if (!s_d12_tex)
      return 0;
   ev = CreateEventA(NULL, FALSE, FALSE, NULL);
   if (s_d12_fence && ID3D12Fence_GetCompletedValue(s_d12_fence) < s_d12_value)
   {
      ID3D12Fence_SetEventOnCompletion(s_d12_fence, s_d12_value, ev);
      WaitForSingleObject(ev, INFINITE);
   }
   ((void (STDMETHODCALLTYPE *)(ID3D12Resource *, D3D12_RESOURCE_DESC *))(void (*)(void))s_d12_tex->lpVtbl->GetDesc)(s_d12_tex, &desc);
   ID3D12Device_GetCopyableFootprints(s_d12, &desc, 0, 1, 0, &fp, NULL, NULL, &total);
   memset(&hp, 0, sizeof(hp));
   hp.Type = D3D12_HEAP_TYPE_READBACK;
   memset(&bd, 0, sizeof(bd));
   bd.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
   bd.Width = total;
   bd.Height = bd.DepthOrArraySize = bd.MipLevels = 1;
   bd.SampleDesc.Count = 1;
   bd.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
   if (FAILED(ID3D12Device_CreateCommittedResource(s_d12, &hp, D3D12_HEAP_FLAG_NONE, &bd, D3D12_RESOURCE_STATE_COPY_DEST, NULL,
         &IID_ID3D12Resource, (void **)&rb))
         || FAILED(ID3D12Device_CreateCommandAllocator(s_d12, D3D12_COMMAND_LIST_TYPE_DIRECT, &IID_ID3D12CommandAllocator, (void **)&alloc))
         || FAILED(ID3D12Device_CreateCommandList(s_d12, 0, D3D12_COMMAND_LIST_TYPE_DIRECT, alloc, NULL,
               &IID_ID3D12GraphicsCommandList, (void **)&list))
         || FAILED(ID3D12Device_CreateFence(s_d12, 0, D3D12_FENCE_FLAG_NONE, &IID_ID3D12Fence, (void **)&fence)))
      return 0;
   memset(&b, 0, sizeof(b));
   b.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
   b.Transition.pResource = s_d12_tex;
   b.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
   b.Transition.StateBefore = s_d12_iface.required_state;
   b.Transition.StateAfter = D3D12_RESOURCE_STATE_COPY_SOURCE;
   ID3D12GraphicsCommandList_ResourceBarrier(list, 1, &b);
   memset(&dst, 0, sizeof(dst));
   dst.pResource = rb;
   dst.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
   dst.PlacedFootprint = fp;
   memset(&src, 0, sizeof(src));
   src.pResource = s_d12_tex;
   src.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
   box.left = box.top = box.front = 0;
   box.right = w;
   box.bottom = h;
   box.back = 1;
   ID3D12GraphicsCommandList_CopyTextureRegion(list, &dst, 0, 0, 0, &src, &box);
   b.Transition.StateBefore = D3D12_RESOURCE_STATE_COPY_SOURCE;
   b.Transition.StateAfter = s_d12_iface.required_state;
   ID3D12GraphicsCommandList_ResourceBarrier(list, 1, &b);
   ID3D12GraphicsCommandList_Close(list);
   ID3D12CommandQueue_ExecuteCommandLists(s_q12, 1, (ID3D12CommandList **)&list);
   ID3D12CommandQueue_Signal(s_q12, fence, 1);
   ID3D12Fence_SetEventOnCompletion(fence, 1, ev);
   WaitForSingleObject(ev, INFINITE);
   if (SUCCEEDED(ID3D12Resource_Map(rb, 0, NULL, (void **)&m)))
   {
      for (y = 0; y < h; y++)
         memcpy(s_frame + (size_t)y * w * 4, m + fp.Offset + (size_t)y * fp.Footprint.RowPitch, (size_t)w * 4);
      ID3D12Resource_Unmap(rb, 0, NULL);
   }
   ID3D12GraphicsCommandList_Release(list);
   ID3D12CommandAllocator_Release(alloc);
   ID3D12Fence_Release(fence);
   ID3D12Resource_Release(rb);
   CloseHandle(ev);
   return 1;
}
#endif

/* ---- the checks --------------------------------------------------------------- */

/* Where title/main.c's scenes are, as fractions of the output, and their
 * colours: the triangle's middle, the checker's first texels, the green
 * square kept by the depth test over the red one, the red alone, the blue
 * half seen through over the red and over the cleared black, the four
 * instances, the background */
static const struct probe { float x, y; unsigned char r, g, b; const char *what; } s_probes[] = {
   { 0.25f, 0.3167f, 85, 85, 85, "the triangle's middle, its three colours alike" },
   { 0.575f, 0.075f, 255, 255, 255, "the checker's first texel, white" },
   { 0.625f, 0.075f, 0, 0, 0, "the checker's second texel across, black" },
   { 0.575f, 0.125f, 0, 0, 0, "the checker's second texel down, black" },
   { 0.25f, 0.75f, 0, 255, 0, "the near green square over the far red one" },
   { 0.328f, 0.625f, 255, 0, 0, "the far red square alone" },
   { 0.39f, 0.625f, 127, 0, 128, "the blue square half seen through over the red" },
   { 0.39f, 0.9f, 0, 0, 128, "the blue square half seen through over black" },
   { 0.6f, 0.75f, 64, 255, 128, "the first instance" },
   { 0.7f, 0.75f, 128, 191, 128, "the second instance" },
   { 0.8f, 0.75f, 191, 128, 128, "the third instance" },
   { 0.9f, 0.75f, 255, 64, 128, "the fourth instance" },
   { 0.01f, 0.01f, 0, 0, 0, "the background" } };

static int frame_checked(void)
{
   unsigned i, failures = 0;
   for (i = 0; i < sizeof(s_probes) / sizeof(s_probes[0]); i++)
   {
      const struct probe *p = &s_probes[i];
      const unsigned x = (unsigned)(p->x * (float)s_frame_w), y = (unsigned)(p->y * (float)s_frame_h);
      const unsigned char *px = s_frame + ((size_t)y * s_frame_w + x) * 4;
      if (abs(px[0] - p->r) > 4 || abs(px[1] - p->g) > 4 || abs(px[2] - p->b) > 4)
      {
         printf("FAIL: %s at %u, %u is %u %u %u, not %u %u %u\n", p->what, x, y, px[0], px[1], px[2], p->r, p->g, p->b);
         failures++;
      }
   }
   return failures == 0;
}

/* the teardown's watchdog: a minute, then the process ends with a failure */
#ifdef _WIN32
static DWORD WINAPI watchdog(LPVOID arg)
{
   (void)arg;
   Sleep(60000);
   printf("FAIL: the core's teardown has not returned in a minute\n");
   TerminateProcess(GetCurrentProcess(), 3);
   return 0;
}
#else
static void *watchdog(void *arg)
{
   (void)arg;
   sleep(60);
   printf("FAIL: the core's teardown has not returned in a minute\n");
   _exit(3);
   return NULL;
}
#endif

/* ---- the callbacks --------------------------------------------------------- */

static void RETRO_CALLCONV log_cb(enum retro_log_level level, const char *fmt, ...)
{
   va_list ap;
   if (!s_verbose && level < RETRO_LOG_ERROR)
      return;
   va_start(ap, fmt);
   vprintf(fmt, ap);
   va_end(ap);
}

static bool RETRO_CALLCONV environ_cb(unsigned cmd, void *data)
{
   switch (cmd & 0xFFFFu)
   {
      case RETRO_ENVIRONMENT_GET_LOG_INTERFACE & 0xFFFFu:
         ((struct retro_log_callback *)data)->log = log_cb;
         return true;
      case RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY & 0xFFFFu:
      case RETRO_ENVIRONMENT_GET_SAVE_DIRECTORY & 0xFFFFu:
      case RETRO_ENVIRONMENT_GET_CORE_ASSETS_DIRECTORY & 0xFFFFu:
         *(const char **)data = s_dir;
         return true;
      case RETRO_ENVIRONMENT_SET_PIXEL_FORMAT & 0xFFFFu:
         return *(const enum retro_pixel_format *)data == RETRO_PIXEL_FORMAT_XRGB8888;
      case RETRO_ENVIRONMENT_GET_VARIABLE & 0xFFFFu:
      {
         struct retro_variable *v = (struct retro_variable *)data;
         if (v->key && !strcmp(v->key, "cemu_gpu_api"))
         {
            v->value = s_api == API_D3D11 ? "Direct3D 11" : s_api == API_D3D12 ? "Direct3D 12" : "vulkan";
            return true;
         }
         return false;
      }
      case RETRO_ENVIRONMENT_SET_HW_RENDER & 0xFFFFu:
      {
         const struct retro_hw_render_callback *hw = (const struct retro_hw_render_callback *)data;
         const enum retro_hw_context_type want = s_api == API_D3D11 ? RETRO_HW_CONTEXT_D3D11
            : s_api == API_D3D12 ? RETRO_HW_CONTEXT_D3D12 : RETRO_HW_CONTEXT_VULKAN;
         if (hw->context_type != want)
            return false;
         s_hw = *hw;
         s_hw_set = 1;
         return true;
      }
      case RETRO_ENVIRONMENT_GET_HW_RENDER_CONTEXT_NEGOTIATION_INTERFACE_SUPPORT & 0xFFFFu:
      {
         struct retro_hw_render_context_negotiation_interface *n = (struct retro_hw_render_context_negotiation_interface *)data;
         n->interface_version = 1;
         return true;
      }
      case RETRO_ENVIRONMENT_SET_HW_RENDER_CONTEXT_NEGOTIATION_INTERFACE & 0xFFFFu:
      {
         const struct retro_hw_render_context_negotiation_interface *n = (const struct retro_hw_render_context_negotiation_interface *)data;
         if (n && n->interface_type == RETRO_HW_RENDER_CONTEXT_NEGOTIATION_INTERFACE_VULKAN)
            s_vk_neg = (const struct retro_hw_render_context_negotiation_interface_vulkan *)data;
         return true;
      }
      case RETRO_ENVIRONMENT_GET_HW_RENDER_INTERFACE & 0xFFFFu:
#ifdef _WIN32
         if (s_api == API_D3D11 && s_d11)
         {
            *(const struct retro_hw_render_interface **)data = (const struct retro_hw_render_interface *)&s_d11_iface;
            return true;
         }
         if (s_api == API_D3D12 && s_d12)
         {
            *(const struct retro_hw_render_interface **)data = (const struct retro_hw_render_interface *)&s_d12_iface;
            return true;
         }
#endif
         if (s_api == API_VULKAN && s_vk.device)
         {
            *(const struct retro_hw_render_interface **)data = (const struct retro_hw_render_interface *)&s_vk_iface;
            return true;
         }
         return false;
      case RETRO_ENVIRONMENT_GET_INPUT_BITMASKS & 0xFFFFu:
         return true;
      default:
         return false;
   }
}

static void RETRO_CALLCONV video_cb(const void *data, unsigned w, unsigned h, size_t pitch)
{
   (void)pitch;
   if (data != RETRO_HW_FRAME_BUFFER_VALID || !w || !h)
      return;
   s_frames_valid++;
#ifdef _WIN32
   s_d11_index ^= 1;
   s_d12_index ^= 1;
#endif
   s_vk_index ^= 1;
   if (!s_capture)
      return;
   free(s_frame);
   s_frame = (unsigned char *)calloc((size_t)w * h, 4);
   s_frame_w = w;
   s_frame_h = h;
   if (!s_frame)
      return;
#ifdef _WIN32
   if (s_api == API_D3D11 && !d11_read(w, h))
      s_frame_w = 0;
   if (s_api == API_D3D12 && !d12_read(w, h))
      s_frame_w = 0;
#endif
   if (s_api == API_VULKAN && !(s_vk_image_set && vk_read(w, h)))
      s_frame_w = 0;
}

static void RETRO_CALLCONV audio_cb(int16_t l, int16_t r) { (void)l; (void)r; }
static size_t RETRO_CALLCONV audio_batch_cb(const int16_t *d, size_t n) { (void)d; return n; }
static void RETRO_CALLCONV poll_cb(void) { }
static int16_t RETRO_CALLCONV input_cb(unsigned port, unsigned dev, unsigned idx, unsigned id)
{
   (void)port; (void)dev; (void)idx; (void)id;
   return 0;
}

int main(int argc, char **argv)
{
   struct retro_game_info game;
   FILE *f;
   int frames, i, checked;
   unsigned y, x;
   if (argc < 6)
   {
      printf("usage: title_frames <core> <title> <vulkan|d3d11|d3d12> <frames> <out.ppm>\n");
      return 2;
   }
   s_api = !strcmp(argv[3], "d3d11") ? API_D3D11 : !strcmp(argv[3], "d3d12") ? API_D3D12 : API_VULKAN;
   frames = atoi(argv[4]);
   setvbuf(stdout, NULL, _IONBF, 0);
   s_dir = getenv("TITLE_FRAMES_DIR") ? getenv("TITLE_FRAMES_DIR") : ".";
   s_verbose = getenv("TITLE_FRAMES_VERBOSE") != NULL;
#ifdef _WIN32
   s_core = LoadLibraryA(argv[1]);
#else
   s_core = dlopen(argv[1], RTLD_NOW | RTLD_LOCAL);
#endif
   if (!s_core)
   {
      printf("FAIL: the core does not load: %s\n", argv[1]);
      return 1;
   }
   core_set_environment = (void (*)(retro_environment_t))sym("retro_set_environment");
   core_set_video_refresh = (void (*)(retro_video_refresh_t))sym("retro_set_video_refresh");
   core_set_audio_sample = (void (*)(retro_audio_sample_t))sym("retro_set_audio_sample");
   core_set_audio_sample_batch = (void (*)(retro_audio_sample_batch_t))sym("retro_set_audio_sample_batch");
   core_set_input_poll = (void (*)(retro_input_poll_t))sym("retro_set_input_poll");
   core_set_input_state = (void (*)(retro_input_state_t))sym("retro_set_input_state");
   core_init = (void (*)(void))sym("retro_init");
   core_deinit = (void (*)(void))sym("retro_deinit");
   core_load_game = (bool (*)(const struct retro_game_info *))sym("retro_load_game");
   core_unload_game = (void (*)(void))sym("retro_unload_game");
   core_run = (void (*)(void))sym("retro_run");
   core_set_environment(environ_cb);
   core_set_video_refresh(video_cb);
   core_set_audio_sample(audio_cb);
   core_set_audio_sample_batch(audio_batch_cb);
   core_set_input_poll(poll_cb);
   core_set_input_state(input_cb);
   core_init();
   memset(&game, 0, sizeof(game));
   game.path = argv[2];
   if (!core_load_game(&game) || !s_hw_set)
   {
      printf("FAIL: the core does not load the title through %s\n", argv[3]);
      return 1;
   }
   if (s_api == API_VULKAN && !vk_make())
      return 1;
#ifdef _WIN32
   if (s_api == API_D3D11 && !d11_make())
      return 1;
   if (s_api == API_D3D12 && !d12_make())
      return 1;
#endif
   if (s_hw.context_reset)
      s_hw.context_reset();
   for (i = 0; i < frames; i++)
   {
      s_capture = i == frames - 1;
      core_run();
   }
   printf("title_frames: %d frames run, %u handed over\n", frames, s_frames_valid);
   if (!s_frame || !s_frame_w)
   {
      printf("FAIL: no frame read back\n");
      return 1;
   }
   checked = frame_checked();
   f = fopen(argv[5], "wb");
   if (!f)
      return 1;
   fprintf(f, "P6\n%u %u\n255\n", s_frame_w, s_frame_h);
   for (y = 0; y < s_frame_h; y++)
      for (x = 0; x < s_frame_w; x++)
         fwrite(s_frame + ((size_t)y * s_frame_w + x) * 4, 1, 3, f);
   fclose(f);
   printf("title_frames: %u x %u written to %s\n", s_frame_w, s_frame_h, argv[5]);
   if (getenv("TITLE_FRAMES_SKIP_TEARDOWN"))
   {
      printf(checked ? "title_frames: all passed (the teardown skipped)\n" : "title_frames: the frame differs\n");
      fflush(stdout);
#ifdef _WIN32
      TerminateProcess(GetCurrentProcess(), checked ? 0 : 1);
#endif
      _exit(checked ? 0 : 1);
   }
   {
#ifdef _WIN32
      CreateThread(NULL, 0, watchdog, NULL, 0, NULL);
#else
      pthread_t t;
      pthread_create(&t, NULL, watchdog, NULL);
#endif
   }
   if (s_hw.context_destroy)
      s_hw.context_destroy();
   core_unload_game();
   core_deinit();
   printf("title_frames: the core is down\n");
   printf(checked ? "title_frames: all passed\n" : "title_frames: the frame differs\n");
#ifdef _WIN32
   if (s_c11)
      ID3D11DeviceContext_Release(s_c11);
   if (s_d11)
      ID3D11Device_Release(s_d11);
   if (s_q12)
      ID3D12CommandQueue_Release(s_q12);
   if (s_d12)
      ID3D12Device_Release(s_d12);
#endif
   return checked ? 0 : 1;
}
