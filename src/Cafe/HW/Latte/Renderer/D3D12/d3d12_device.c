/* The Direct3D 12 renderer's device layer (d3d12_device.h). C89. */

#include <stdlib.h>
#include <string.h>

#include <initguid.h>
#include "d3d12_device.h"
#include <gfx/shaders/rslc.h>

#define RING_MARKS 64
#define RELEASES 4096
#define NULL_SLOTS 2          /* the views heap's: a null SRV, a null UAV */

/* A ring handed out a piece at a time, positions counted up: what is free
 * is the size less what lies between the tail (what the GPU is done with)
 * and the head. Each submit marks where its pieces end. */
struct ring
{
   uint64_t head, tail;
   uint32_t size;
   struct { uint64_t fence, head; } marks[RING_MARKS];
   unsigned first, count;
};

struct heap
{
   ID3D12DescriptorHeap *heap;
   D3D12_CPU_DESCRIPTOR_HANDLE cpu;
   D3D12_GPU_DESCRIPTOR_HANDLE gpu;
   uint32_t increment, capacity;
   uint32_t *free_list;
   uint32_t free_count;
};

struct d3d12_device
{
   ID3D12Device *device;
   ID3D12CommandQueue *queue;
   ID3D12Fence *fence;
   HANDLE event;
   uint64_t fence_value, completed;
   ID3D12CommandAllocator *allocators[D3D12_FRAMES];
   uint64_t allocator_fence[D3D12_FRAMES];
   unsigned allocator_next;
   ID3D12GraphicsCommandList *list;
   bool recording;
   uint32_t epoch;
   /* the upload ring, mapped for good */
   ID3D12Resource *upload;
   unsigned char *upload_cpu;
   D3D12_GPU_VIRTUAL_ADDRESS upload_gpu;
   struct ring rings[3];          /* upload, views, samplers */
   struct heap visible[2];        /* shader-visible: views, samplers */
   struct heap cpu[D3D12_HEAP_KINDS];
   uint32_t null_sampler;
   ID3D12RootSignature *root;
   struct { IUnknown *object; uint64_t fence; } released[RELEASES];
   unsigned released_first, released_count;
};

/* ---- the struct returns, called as Microsoft's ABI has them ---- */

static D3D12_CPU_DESCRIPTOR_HANDLE heap_cpu_start(ID3D12DescriptorHeap *h)
{
   D3D12_CPU_DESCRIPTOR_HANDLE out;
   ((void (STDMETHODCALLTYPE *)(ID3D12DescriptorHeap *, D3D12_CPU_DESCRIPTOR_HANDLE *))
      (void (*)(void))h->lpVtbl->GetCPUDescriptorHandleForHeapStart)(h, &out);
   return out;
}

static D3D12_GPU_DESCRIPTOR_HANDLE heap_gpu_start(ID3D12DescriptorHeap *h)
{
   D3D12_GPU_DESCRIPTOR_HANDLE out;
   ((void (STDMETHODCALLTYPE *)(ID3D12DescriptorHeap *, D3D12_GPU_DESCRIPTOR_HANDLE *))
      (void (*)(void))h->lpVtbl->GetGPUDescriptorHandleForHeapStart)(h, &out);
   return out;
}

static bool heap_make(ID3D12Device *dev, struct heap *h, D3D12_DESCRIPTOR_HEAP_TYPE type, uint32_t count, bool visible)
{
   D3D12_DESCRIPTOR_HEAP_DESC desc;
   uint32_t i;
   memset(&desc, 0, sizeof(desc));
   desc.Type = type;
   desc.NumDescriptors = count;
   desc.Flags = visible ? D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE : D3D12_DESCRIPTOR_HEAP_FLAG_NONE;
   if (FAILED(ID3D12Device_CreateDescriptorHeap(dev, &desc, &IID_ID3D12DescriptorHeap, (void **)&h->heap)))
   {
      h->heap = NULL;
      return false;
   }
   h->cpu = heap_cpu_start(h->heap);
   if (visible)
      h->gpu = heap_gpu_start(h->heap);
   h->increment = ID3D12Device_GetDescriptorHandleIncrementSize(dev, type);
   h->capacity = count;
   if (!visible)
   {
      h->free_list = (uint32_t *)malloc(count * sizeof(uint32_t));
      if (!h->free_list)
         return false;
      /* the lowest first */
      for (i = count; i > 0; i--)
         h->free_list[h->free_count++] = i - 1;
   }
   return true;
}

static void heap_free(struct heap *h)
{
   if (h->heap)
      ID3D12DescriptorHeap_Release(h->heap);
   free(h->free_list);
   memset(h, 0, sizeof(*h));
}

static D3D12_CPU_DESCRIPTOR_HANDLE heap_at(const struct heap *h, uint32_t i)
{
   D3D12_CPU_DESCRIPTOR_HANDLE out;
   out.ptr = h->cpu.ptr + (SIZE_T)i * h->increment;
   return out;
}

typedef HRESULT (WINAPI *pfn_serialize_root)(const D3D12_ROOT_SIGNATURE_DESC *, D3D_ROOT_SIGNATURE_VERSION,
      ID3DBlob **, ID3DBlob **);

/* (made of d3d12.dll's serializer: the frontend has it loaded, the core
 * does not link it) */
static ID3D12RootSignature *root_make(ID3D12Device *dev)
{
   static const D3D12_SHADER_VISIBILITY vis[3] = {
      D3D12_SHADER_VISIBILITY_VERTEX, D3D12_SHADER_VISIBILITY_PIXEL, D3D12_SHADER_VISIBILITY_GEOMETRY };
   D3D12_DESCRIPTOR_RANGE ranges[7];
   D3D12_ROOT_PARAMETER params[D3D12_ROOT_PARAMS];
   D3D12_ROOT_SIGNATURE_DESC desc;
   ID3DBlob *blob = NULL;
   ID3D12RootSignature *rs = NULL;
   HMODULE lib = GetModuleHandleA("d3d12.dll");
   pfn_serialize_root serialize = lib
      ? (pfn_serialize_root)(void (*)(void))GetProcAddress(lib, "D3D12SerializeRootSignature") : NULL;
   unsigned i;
   if (!serialize)
      return NULL;
   memset(ranges, 0, sizeof(ranges));
   memset(params, 0, sizeof(params));
   for (i = 0; i < 3; i++)
   {
      params[D3D12_ROOT_CBV + i].ParameterType = D3D12_ROOT_PARAMETER_TYPE_CBV;
      params[D3D12_ROOT_CBV + i].ShaderVisibility = vis[i];
      ranges[i].RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
      ranges[i].NumDescriptors = D3D12_BIND_SRVS;
      params[D3D12_ROOT_SRVS + i].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
      params[D3D12_ROOT_SRVS + i].DescriptorTable.NumDescriptorRanges = 1;
      params[D3D12_ROOT_SRVS + i].DescriptorTable.pDescriptorRanges = &ranges[i];
      params[D3D12_ROOT_SRVS + i].ShaderVisibility = vis[i];
      ranges[3 + i].RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_SAMPLER;
      ranges[3 + i].NumDescriptors = D3D12_BIND_SAMPLERS;
      params[D3D12_ROOT_SAMPLERS + i].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
      params[D3D12_ROOT_SAMPLERS + i].DescriptorTable.NumDescriptorRanges = 1;
      params[D3D12_ROOT_SAMPLERS + i].DescriptorTable.pDescriptorRanges = &ranges[3 + i];
      params[D3D12_ROOT_SAMPLERS + i].ShaderVisibility = vis[i];
   }
   ranges[6].RangeType = D3D12_DESCRIPTOR_RANGE_TYPE_UAV;
   ranges[6].NumDescriptors = D3D12_BIND_UAVS;
   params[D3D12_ROOT_UAVS].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
   params[D3D12_ROOT_UAVS].DescriptorTable.NumDescriptorRanges = 1;
   params[D3D12_ROOT_UAVS].DescriptorTable.pDescriptorRanges = &ranges[6];
   params[D3D12_ROOT_UAVS].ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
   memset(&desc, 0, sizeof(desc));
   desc.NumParameters = D3D12_ROOT_PARAMS;
   desc.pParameters = params;
   desc.Flags = D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT;
   if (FAILED(serialize(&desc, D3D_ROOT_SIGNATURE_VERSION_1, &blob, NULL)) || !blob)
      return NULL;
   if (FAILED(ID3D12Device_CreateRootSignature(dev, 0, ID3D10Blob_GetBufferPointer(blob),
         ID3D10Blob_GetBufferSize(blob), &IID_ID3D12RootSignature, (void **)&rs)))
      rs = NULL;
   ID3D10Blob_Release(blob);
   return rs;
}

/* ---- the device ---- */

d3d12_device *d3d12_device_new(ID3D12Device *device, ID3D12CommandQueue *queue, uint32_t upload_bytes,
      uint32_t view_ring, uint32_t sampler_ring, uint32_t views, uint32_t targets, uint32_t samplers)
{
   d3d12_device *d = (d3d12_device *)calloc(1, sizeof(*d));
   D3D12_HEAP_PROPERTIES hp;
   D3D12_RESOURCE_DESC rd;
   D3D12_RANGE none;
   unsigned i;
   if (!d)
      return NULL;
   d->device = device;
   d->queue = queue;
   ID3D12Device_AddRef(device);
   ID3D12CommandQueue_AddRef(queue);
   d->event = CreateEventA(NULL, FALSE, FALSE, NULL);
   if (!d->event || FAILED(ID3D12Device_CreateFence(device, 0, D3D12_FENCE_FLAG_NONE, &IID_ID3D12Fence, (void **)&d->fence)))
      goto fail;
   for (i = 0; i < D3D12_FRAMES; i++)
      if (FAILED(ID3D12Device_CreateCommandAllocator(device, D3D12_COMMAND_LIST_TYPE_DIRECT,
            &IID_ID3D12CommandAllocator, (void **)&d->allocators[i])))
         goto fail;
   if (FAILED(ID3D12Device_CreateCommandList(device, 0, D3D12_COMMAND_LIST_TYPE_DIRECT, d->allocators[0], NULL,
         &IID_ID3D12GraphicsCommandList, (void **)&d->list)))
      goto fail;
   ID3D12GraphicsCommandList_Close(d->list);
   /* the upload ring */
   memset(&hp, 0, sizeof(hp));
   hp.Type = D3D12_HEAP_TYPE_UPLOAD;
   memset(&rd, 0, sizeof(rd));
   rd.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
   rd.Width = upload_bytes;
   rd.Height = 1;
   rd.DepthOrArraySize = 1;
   rd.MipLevels = 1;
   rd.SampleDesc.Count = 1;
   rd.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
   if (FAILED(ID3D12Device_CreateCommittedResource(device, &hp, D3D12_HEAP_FLAG_NONE, &rd,
         D3D12_RESOURCE_STATE_GENERIC_READ, NULL, &IID_ID3D12Resource, (void **)&d->upload)))
      goto fail;
   none.Begin = none.End = 0;
   if (FAILED(ID3D12Resource_Map(d->upload, 0, &none, (void **)&d->upload_cpu)))
      goto fail;
   d->upload_gpu = ID3D12Resource_GetGPUVirtualAddress(d->upload);
   d->rings[0].size = upload_bytes;
   d->rings[1].size = view_ring;
   d->rings[2].size = sampler_ring;
   if (!heap_make(device, &d->visible[0], D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV, view_ring, true)
         || !heap_make(device, &d->visible[1], D3D12_DESCRIPTOR_HEAP_TYPE_SAMPLER, sampler_ring, true)
         || !heap_make(device, &d->cpu[D3D12_HEAP_VIEWS], D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV, views + NULL_SLOTS, false)
         || !heap_make(device, &d->cpu[D3D12_HEAP_SAMPLERS], D3D12_DESCRIPTOR_HEAP_TYPE_SAMPLER, samplers + 1, false)
         || !heap_make(device, &d->cpu[D3D12_HEAP_RTV], D3D12_DESCRIPTOR_HEAP_TYPE_RTV, targets, false)
         || !heap_make(device, &d->cpu[D3D12_HEAP_DSV], D3D12_DESCRIPTOR_HEAP_TYPE_DSV, targets, false))
      goto fail;
   d->root = root_make(device);
   if (!d->root)
      goto fail;
   /* the null descriptors, in slots of their own */
   {
      D3D12_SHADER_RESOURCE_VIEW_DESC srv;
      D3D12_UNORDERED_ACCESS_VIEW_DESC uav;
      D3D12_SAMPLER_DESC smp;
      const uint32_t s0 = d3d12_slot_alloc(d, D3D12_HEAP_VIEWS), s1 = d3d12_slot_alloc(d, D3D12_HEAP_VIEWS);
      memset(&srv, 0, sizeof(srv));
      srv.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
      srv.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
      srv.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
      srv.Texture2D.MipLevels = 1;
      ID3D12Device_CreateShaderResourceView(device, NULL, &srv, heap_at(&d->cpu[D3D12_HEAP_VIEWS], s0));
      memset(&uav, 0, sizeof(uav));
      uav.Format = DXGI_FORMAT_R32_TYPELESS;
      uav.ViewDimension = D3D12_UAV_DIMENSION_BUFFER;
      uav.Buffer.Flags = D3D12_BUFFER_UAV_FLAG_RAW;
      ID3D12Device_CreateUnorderedAccessView(device, NULL, NULL, &uav, heap_at(&d->cpu[D3D12_HEAP_VIEWS], s1));
      memset(&smp, 0, sizeof(smp));
      smp.Filter = D3D12_FILTER_MIN_MAG_MIP_POINT;
      smp.AddressU = smp.AddressV = smp.AddressW = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
      smp.ComparisonFunc = D3D12_COMPARISON_FUNC_NEVER;
      smp.MaxLOD = D3D12_FLOAT32_MAX;
      d->null_sampler = d3d12_slot_alloc(d, D3D12_HEAP_SAMPLERS);
      ID3D12Device_CreateSampler(device, &smp, heap_at(&d->cpu[D3D12_HEAP_SAMPLERS], d->null_sampler));
   }
   return d;
fail:
   d3d12_device_free(d);
   return NULL;
}

void d3d12_device_free(d3d12_device *d)
{
   unsigned i;
   if (!d)
      return;
   if (d->fence && d->list)
   {
      d3d12_device_submit(d);
      d3d12_device_wait(d, d->fence_value);
   }
   d3d12_device_completed(d);
   /* (whatever is left: the GPU is done) */
   while (d->released_count)
   {
      IUnknown_Release(d->released[d->released_first].object);
      d->released_first = (d->released_first + 1) % RELEASES;
      d->released_count--;
   }
   for (i = 0; i < 2; i++)
      heap_free(&d->visible[i]);
   for (i = 0; i < D3D12_HEAP_KINDS; i++)
      heap_free(&d->cpu[i]);
   if (d->root)
      ID3D12RootSignature_Release(d->root);
   if (d->upload)
      ID3D12Resource_Release(d->upload);
   if (d->list)
      ID3D12GraphicsCommandList_Release(d->list);
   for (i = 0; i < D3D12_FRAMES; i++)
      if (d->allocators[i])
         ID3D12CommandAllocator_Release(d->allocators[i]);
   if (d->fence)
      ID3D12Fence_Release(d->fence);
   if (d->event)
      CloseHandle(d->event);
   ID3D12CommandQueue_Release(d->queue);
   ID3D12Device_Release(d->device);
   free(d);
}

ID3D12Device *d3d12_device_get(d3d12_device *d)
{
   return d->device;
}

ID3D12CommandQueue *d3d12_device_queue(d3d12_device *d)
{
   return d->queue;
}

/* ---- command lists ---- */

ID3D12GraphicsCommandList *d3d12_device_list(d3d12_device *d)
{
   const unsigned slot = d->allocator_next % D3D12_FRAMES;
   ID3D12DescriptorHeap *heaps[2];
   if (d->recording)
      return d->list;
   /* the allocator's lists of D3D12_FRAMES submits back done */
   d3d12_device_wait(d, d->allocator_fence[slot]);
   ID3D12CommandAllocator_Reset(d->allocators[slot]);
   ID3D12GraphicsCommandList_Reset(d->list, d->allocators[slot], NULL);
   heaps[0] = d->visible[0].heap;
   heaps[1] = d->visible[1].heap;
   ID3D12GraphicsCommandList_SetDescriptorHeaps(d->list, 2, heaps);
   d->recording = true;
   return d->list;
}

uint64_t d3d12_device_submit(d3d12_device *d)
{
   ID3D12CommandList *lists[1];
   unsigned r;
   bool moved = false;
   for (r = 0; r < 3; r++)
      moved |= d->rings[r].head != (d->rings[r].count
            ? d->rings[r].marks[(d->rings[r].first + d->rings[r].count - 1) % RING_MARKS].head
            : d->rings[r].tail);
   /* nothing recorded and nothing of the rings handed out: nothing to
    * signal (pieces handed out with no list are given back by a signal) */
   if (!d->recording && !moved)
      return d->fence_value;
   d->fence_value++;
   if (d->recording)
   {
      d->recording = false;
      ID3D12GraphicsCommandList_Close(d->list);
      lists[0] = (ID3D12CommandList *)d->list;
      ID3D12CommandQueue_ExecuteCommandLists(d->queue, 1, lists);
      d->allocator_fence[d->allocator_next % D3D12_FRAMES] = d->fence_value;
      d->allocator_next++;
      d->epoch++;
   }
   ID3D12CommandQueue_Signal(d->queue, d->fence, d->fence_value);
   /* where each ring's pieces for this list end */
   for (r = 0; r < 3; r++)
   {
      struct ring *g = &d->rings[r];
      if (g->count == RING_MARKS)
      {
         /* (the oldest merged into the next: its room freed later) */
         g->first = (g->first + 1) % RING_MARKS;
         g->count--;
      }
      g->marks[(g->first + g->count) % RING_MARKS].fence = d->fence_value;
      g->marks[(g->first + g->count) % RING_MARKS].head = g->head;
      g->count++;
   }
   return d->fence_value;
}

uint32_t d3d12_device_epoch(const d3d12_device *d)
{
   return d->epoch;
}

uint64_t d3d12_device_pending(const d3d12_device *d)
{
   return d->fence_value + 1;
}

uint64_t d3d12_device_retire(const d3d12_device *d)
{
   return d->recording ? d->fence_value + 1 : d->fence_value;
}

ID3D12Fence *d3d12_device_fence(d3d12_device *d)
{
   return d->fence;
}

uint64_t d3d12_device_completed(d3d12_device *d)
{
   uint64_t done = ID3D12Fence_GetCompletedValue(d->fence);
   unsigned r;
   /* (a device removed answers all ones) */
   d->completed = done < d->fence_value ? done : d->fence_value;
   for (r = 0; r < 3; r++)
   {
      struct ring *g = &d->rings[r];
      while (g->count && g->marks[g->first].fence <= d->completed)
      {
         g->tail = g->marks[g->first].head;
         g->first = (g->first + 1) % RING_MARKS;
         g->count--;
      }
   }
   while (d->released_count && d->released[d->released_first].fence <= d->completed)
   {
      IUnknown_Release(d->released[d->released_first].object);
      d->released_first = (d->released_first + 1) % RELEASES;
      d->released_count--;
   }
   return d->completed;
}

void d3d12_device_wait(d3d12_device *d, uint64_t value)
{
   if (value > d->fence_value)
      value = d->fence_value;
   if (ID3D12Fence_GetCompletedValue(d->fence) < value
         && SUCCEEDED(ID3D12Fence_SetEventOnCompletion(d->fence, value, d->event)))
      WaitForSingleObject(d->event, INFINITE);
   d3d12_device_completed(d);
}

void d3d12_device_release(d3d12_device *d, IUnknown *object)
{
   const uint64_t last = d3d12_device_retire(d);
   if (!object)
      return;
   if (last <= d3d12_device_completed(d))
   {
      IUnknown_Release(object);
      return;
   }
   if (d->released_count == RELEASES)
      d3d12_device_wait(d, d->released[d->released_first].fence);
   d->released[(d->released_first + d->released_count) % RELEASES].object = object;
   d->released[(d->released_first + d->released_count) % RELEASES].fence = last;
   d->released_count++;
}

/* ---- the rings ---- */

/* @n units at @align of ring @g: its position, ~0 where there is no room
 * but what the list being recorded holds */
static uint64_t ring_alloc(d3d12_device *d, struct ring *g, uint32_t n, uint32_t align)
{
   uint64_t pos;
   if (!n || n > g->size)
      return ~(uint64_t)0;
   pos = (g->head + align - 1) / align * align;
   /* never across the end: from the start again */
   if (pos % g->size + n > g->size)
      pos = (pos / g->size + 1) * g->size;
   /* (what was skipped is the list's: the next submit's mark is past it) */
   g->head = pos;
   while (pos + n - g->tail > g->size)
   {
      if (!g->count)
         return ~(uint64_t)0;
      if (d3d12_device_completed(d) < g->marks[g->first].fence)
         d3d12_device_wait(d, g->marks[g->first].fence);
   }
   g->head = pos + n;
   return pos % g->size;
}

bool d3d12_upload_alloc(d3d12_device *d, uint32_t size, uint32_t align, d3d12_upload *out)
{
   const uint64_t at = ring_alloc(d, &d->rings[0], size, align ? align : 1);
   if (at == ~(uint64_t)0)
      return false;
   out->cpu = d->upload_cpu + at;
   out->buffer = d->upload;
   out->offset = at;
   out->gpu = d->upload_gpu + at;
   return true;
}

bool d3d12_table(d3d12_device *d, enum d3d12_table_kind kind, const D3D12_CPU_DESCRIPTOR_HANDLE *src,
      uint32_t count, D3D12_GPU_DESCRIPTOR_HANDLE *out)
{
   struct heap *h = &d->visible[kind];
   const uint64_t at = ring_alloc(d, &d->rings[1 + kind], count, 1);
   D3D12_CPU_DESCRIPTOR_HANDLE dst;
   uint32_t i;
   if (at == ~(uint64_t)0)
      return false;
   dst.ptr = h->cpu.ptr + (SIZE_T)at * h->increment;
   /* one at a time: the sources are anywhere in the CPU heap */
   for (i = 0; i < count; i++)
   {
      D3D12_CPU_DESCRIPTOR_HANDLE to;
      to.ptr = dst.ptr + (SIZE_T)i * h->increment;
      ID3D12Device_CopyDescriptorsSimple(d->device, 1, to, src[i],
            kind == D3D12_TABLE_VIEWS ? D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV : D3D12_DESCRIPTOR_HEAP_TYPE_SAMPLER);
   }
   out->ptr = h->gpu.ptr + (UINT64)at * h->increment;
   return true;
}

/* ---- descriptors the CPU writes ---- */

uint32_t d3d12_slot_alloc(d3d12_device *d, enum d3d12_heap_kind kind)
{
   struct heap *h = &d->cpu[kind];
   if (!h->free_count)
      return ~0u;
   return h->free_list[--h->free_count];
}

void d3d12_slot_free(d3d12_device *d, enum d3d12_heap_kind kind, uint32_t slot)
{
   struct heap *h = &d->cpu[kind];
   if (slot < h->capacity && h->free_count < h->capacity)
      h->free_list[h->free_count++] = slot;
}

D3D12_CPU_DESCRIPTOR_HANDLE d3d12_slot_cpu(d3d12_device *d, enum d3d12_heap_kind kind, uint32_t slot)
{
   return heap_at(&d->cpu[kind], slot);
}

D3D12_CPU_DESCRIPTOR_HANDLE d3d12_null_srv(d3d12_device *d)
{
   return heap_at(&d->cpu[D3D12_HEAP_VIEWS], 0);
}

D3D12_CPU_DESCRIPTOR_HANDLE d3d12_null_uav(d3d12_device *d)
{
   return heap_at(&d->cpu[D3D12_HEAP_VIEWS], 1);
}

D3D12_CPU_DESCRIPTOR_HANDLE d3d12_null_sampler(d3d12_device *d)
{
   return heap_at(&d->cpu[D3D12_HEAP_SAMPLERS], d->null_sampler);
}

/* ---- resources ---- */

void d3d12_transition(d3d12_device *d, ID3D12Resource *resource, D3D12_RESOURCE_STATES *state, D3D12_RESOURCE_STATES to)
{
   D3D12_RESOURCE_BARRIER b;
   if (*state == to)
      return;
   memset(&b, 0, sizeof(b));
   b.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
   b.Transition.pResource = resource;
   b.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
   b.Transition.StateBefore = *state;
   b.Transition.StateAfter = to;
   ID3D12GraphicsCommandList_ResourceBarrier(d3d12_device_list(d), 1, &b);
   *state = to;
}

bool d3d12_texture_make(d3d12_device *d, d3d12_texture *t, DXGI_FORMAT format, uint32_t width, uint32_t height,
      uint32_t levels, bool target, D3D12_RESOURCE_STATES state)
{
   const bool depth = format == DXGI_FORMAT_D16_UNORM || format == DXGI_FORMAT_D24_UNORM_S8_UINT
      || format == DXGI_FORMAT_D32_FLOAT || format == DXGI_FORMAT_D32_FLOAT_S8X24_UINT;
   D3D12_HEAP_PROPERTIES hp;
   D3D12_RESOURCE_DESC rd;
   memset(t, 0, sizeof(*t));
   memset(&hp, 0, sizeof(hp));
   hp.Type = D3D12_HEAP_TYPE_DEFAULT;
   memset(&rd, 0, sizeof(rd));
   rd.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
   rd.Width = width;
   rd.Height = height;
   rd.DepthOrArraySize = 1;
   rd.MipLevels = (UINT16)levels;
   rd.Format = format;
   rd.SampleDesc.Count = 1;
   if (target)
      rd.Flags = depth ? D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL : D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
   if (FAILED(ID3D12Device_CreateCommittedResource(d->device, &hp, D3D12_HEAP_FLAG_NONE, &rd, state, NULL,
         &IID_ID3D12Resource, (void **)&t->resource)))
   {
      t->resource = NULL;
      return false;
   }
   t->state = state;
   t->width = width;
   t->height = height;
   t->levels = levels;
   t->format = format;
   return true;
}

void d3d12_texture_free(d3d12_device *d, d3d12_texture *t)
{
   if (t->resource)
      d3d12_device_release(d, (IUnknown *)t->resource);
   memset(t, 0, sizeof(*t));
}

ID3D12RootSignature *d3d12_device_root_signature(d3d12_device *d)
{
   return d->root;
}

/* ---- shaders ---- */

#define SHADER_ARENA (2u << 20)
#define SHADER_ARENA_MAX (64u << 20)

static void *scratch_alloc(void *ud, size_t len)
{
   d3d12_shader_scratch *sc = (d3d12_shader_scratch *)ud;
   void *p;
   if (sc->blob_lent)
      return malloc(len);
   if (sc->blob_cap < len)
   {
      p = realloc(sc->blob, len);
      if (!p)
         return NULL;
      sc->blob = p;
      sc->blob_cap = len;
      sc->grown++;
   }
   sc->blob_lent = true;
   return sc->blob;
}

static void scratch_free(void *ud, void *p)
{
   d3d12_shader_scratch *sc = (d3d12_shader_scratch *)ud;
   if (sc->blob_lent && p == sc->blob)
      sc->blob_lent = false;
   else
      free(p);
}

static bool scratch_arena(d3d12_shader_scratch *sc, size_t n)
{
   void *p;
   if (sc->arena_len >= n)
      return true;
   p = realloc(sc->arena, n);
   if (!p)
      return false;
   sc->arena = p;
   sc->arena_len = n;
   sc->grown++;
   return true;
}

void d3d12_shader_scratch_free(d3d12_shader_scratch *sc)
{
   free(sc->arena);
   free(sc->blob);
   memset(sc, 0, sizeof(*sc));
}

bool d3d12_shader_make(d3d12_shader *s, enum d3d12_stage stage, const char *glsl, size_t len,
      d3d12_shader_scratch *sc, char *err, size_t err_cap)
{
   static const enum rslc_stage stages[3] = { RSLC_STAGE_VERTEX, RSLC_STAGE_FRAGMENT, RSLC_STAGE_GEOMETRY };
   struct rslc_opts opts;
   struct rslc_result res;
   bool ok;
   memset(s, 0, sizeof(*s));
   s->stage = stage;
   if (!sc->arena_len && !scratch_arena(sc, SHADER_ARENA))
      return false;
   for (;;)
   {
      memset(&opts, 0, sizeof(opts));
      memset(&res, 0, sizeof(res));
      opts.dst = RSLC_DST_DXIL;
      opts.dx_link_by_location = true;
      opts.err = err;
      opts.err_cap = err_cap;
      opts.arena = sc->arena;
      opts.arena_len = sc->arena_len;
      opts.alloc = scratch_alloc;
      opts.free_fn = scratch_free;
      opts.ud = sc;
      if (err && err_cap)
         err[0] = '\0';
      ok = rslc_compile(glsl, len, stages[stage], &opts, &res);
      if (ok)
         break;
      sc->blob_lent = false;
      /* out of the arena: twice the room, the compile made again */
      if (!err || !strstr(err, "caller arena") || sc->arena_len >= SHADER_ARENA_MAX
            || !scratch_arena(sc, sc->arena_len * 2))
         return false;
   }
   /* kept: a pipeline is made from it */
   s->size = (uint32_t)(res.spirv_len * 4);
   s->code = malloc(s->size);
   if (s->code)
      memcpy(s->code, res.spirv, s->size);
   rslc_result_free(&res, &opts);
   sc->blob_lent = false;
   return s->code != NULL;
}

void d3d12_shader_free(d3d12_shader *s)
{
   free(s->code);
   memset(s, 0, sizeof(*s));
}
