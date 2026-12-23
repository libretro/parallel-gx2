/* The Direct3D 12 renderer's device layer. C89.
 *
 * What the renderer above it asks of Direct3D 12 on the frontend's device
 * and queue: a command list recorded and submitted, the next one on the
 * next of D3D12_FRAMES allocators; an upload ring, a ring of shader-visible
 * view descriptors and one of samplers, each handing out room the GPU may
 * still read only once the submit that read it is done (positions counted
 * up, never back, so what is free is the size less what the GPU has not
 * finished); views and samplers in heaps the CPU writes, from free lists;
 * objects let go of once the work that may use them is done; a texture's
 * state, moved by barriers; stages from the decompiler's GLSL compiled by
 * rslc to DXIL. Nothing is allocated where a frame is drawn: every table is
 * made with the device. All of it on the thread that records (the GPU
 * thread); the queue is the frontend's, which it may submit to from
 * another. */

#ifndef CEMU_D3D12_DEVICE_H
#define CEMU_D3D12_DEVICE_H

#ifndef COBJMACROS
#define COBJMACROS
#endif
#include <stdint.h>
#include <boolean.h>
#include <d3d12.h>

#ifdef __cplusplus
extern "C" {
#endif

/* command allocators in turn: a list is recorded on one while the GPU may
 * still be working through the lists of the others */
#define D3D12_FRAMES 3

typedef struct d3d12_device d3d12_device;

/* Over the frontend's @device and @queue: an upload ring of @upload_bytes,
 * a shader-visible ring of @view_ring view descriptors and one of
 * @sampler_ring samplers, CPU heaps of @views views, @targets render
 * target and depth views each, @samplers samplers. NULL on failure. */
d3d12_device *d3d12_device_new(ID3D12Device *device, ID3D12CommandQueue *queue, uint32_t upload_bytes,
      uint32_t view_ring, uint32_t sampler_ring, uint32_t views, uint32_t targets, uint32_t samplers);
/* Waits for everything submitted (teardown only), then frees it all */
void d3d12_device_free(d3d12_device *d);

ID3D12Device *d3d12_device_get(d3d12_device *d);
ID3D12CommandQueue *d3d12_device_queue(d3d12_device *d);

/* ---- command lists ---- */

/* The list being recorded, opened where none is: with the shader-visible
 * heaps set on it */
ID3D12GraphicsCommandList *d3d12_device_list(d3d12_device *d);
/* The list recorded so far submitted, signalling the device's fence: the
 * value it signals (that of the last submit where nothing was recorded).
 * The next list opens on the next allocator, waiting only where the GPU
 * is still on the lists that allocator had, D3D12_FRAMES submits back.
 * What was bound on the list is gone: the epoch moves on. */
uint64_t d3d12_device_submit(d3d12_device *d);
uint32_t d3d12_device_epoch(const d3d12_device *d);
/* Something else set the list's pipeline, root arguments or targets (a
 * copy's draw): the epoch moves on as at a submit */
void d3d12_device_forget_bindings(d3d12_device *d);
/* The last value the GPU has reached (never past the last submitted);
 * what the rings and releases had up to it is reclaimed */
uint64_t d3d12_device_completed(d3d12_device *d);
/* The value the list being recorded will signal, once submitted */
uint64_t d3d12_device_pending(const d3d12_device *d);
/* The value by which everything recorded so far is done: the pending one
 * while a list is being recorded, the last submitted otherwise */
uint64_t d3d12_device_retire(const d3d12_device *d);
ID3D12Fence *d3d12_device_fence(d3d12_device *d);
/* Until the GPU has reached @value: where something must be read now (a
 * read the guest waits on) or at teardown */
void d3d12_device_wait(d3d12_device *d, uint64_t value);

/* @object let go of (one reference) once what was recorded so far is done */
void d3d12_device_release(d3d12_device *d, IUnknown *object);

/* ---- the rings ---- */

/* @size octets of the upload ring at @align: where the CPU writes them and
 * the GPU reads them (the buffer, the offset in it, its address). False
 * where the ring has no room even after what the GPU finished: the caller
 * submits and asks again; false then too means larger than the ring. */
typedef struct d3d12_upload
{
   void *cpu;
   ID3D12Resource *buffer;
   uint64_t offset;
   D3D12_GPU_VIRTUAL_ADDRESS gpu;
} d3d12_upload;
bool d3d12_upload_alloc(d3d12_device *d, uint32_t size, uint32_t align, d3d12_upload *out);
/* The upload ring's size: what one piece of it can at most be */
uint32_t d3d12_upload_capacity(const d3d12_device *d);

enum d3d12_table_kind
{
   D3D12_TABLE_VIEWS = 0,  /* shader resource and unordered access views */
   D3D12_TABLE_SAMPLERS
};
/* @count descriptors copied from the CPU heap's @src into the
 * shader-visible ring: the table's GPU handle. False as d3d12_upload_alloc. */
bool d3d12_table(d3d12_device *d, enum d3d12_table_kind kind, const D3D12_CPU_DESCRIPTOR_HANDLE *src,
      uint32_t count, D3D12_GPU_DESCRIPTOR_HANDLE *out);

/* ---- descriptors the CPU writes ---- */

enum d3d12_heap_kind
{
   D3D12_HEAP_VIEWS = 0,   /* CBV/SRV/UAV */
   D3D12_HEAP_SAMPLERS,
   D3D12_HEAP_RTV,
   D3D12_HEAP_DSV,
   D3D12_HEAP_KINDS
};
/* A slot of the heap, ~0 where none is free; given back at once (Direct3D
 * 12 copies a descriptor where it is used: a table copied, a target set) */
uint32_t d3d12_slot_alloc(d3d12_device *d, enum d3d12_heap_kind kind);
void d3d12_slot_free(d3d12_device *d, enum d3d12_heap_kind kind, uint32_t slot);
D3D12_CPU_DESCRIPTOR_HANDLE d3d12_slot_cpu(d3d12_device *d, enum d3d12_heap_kind kind, uint32_t slot);
/* A null view descriptor, for a table's unused entries: of a 2D texture
 * (SRV), of a raw buffer (UAV), a point sampler (in slots of their own,
 * past the counts asked for) */
D3D12_CPU_DESCRIPTOR_HANDLE d3d12_null_srv(d3d12_device *d);
D3D12_CPU_DESCRIPTOR_HANDLE d3d12_null_uav(d3d12_device *d);
D3D12_CPU_DESCRIPTOR_HANDLE d3d12_null_sampler(d3d12_device *d);
/* A null render target view, for a gap between bound targets */
D3D12_CPU_DESCRIPTOR_HANDLE d3d12_null_rtv(d3d12_device *d);

/* ---- resources ---- */

/* A barrier moving @resource (all its subresources) from *@state to @to,
 * on the list being recorded; *@state then @to. None where they match.
 * (Textures follow their subresources' states: d3d12_texture.h.) */
void d3d12_transition(d3d12_device *d, ID3D12Resource *resource, D3D12_RESOURCE_STATES *state, D3D12_RESOURCE_STATES to);

/* ---- the root signature ---- */

/* One for every pipeline, made with the device, as the decompiler's
 * Direct3D registers are: for each stage (enum d3d12_stage) the uniform
 * variables at b0 (a root view of constants) and tables of its textures
 * (t0 on, uniform blocks among them as raw buffers) and samplers (s0 on);
 * for all stages a table of unordered access views (u0 on: transform
 * feedback's buffer, the upscaler's history at u7), and for all stages
 * D3D12_ROOT_MOTION_WORDS constants at b1 (the motion pass's draw:
 * glsl_motion.h). The parameters: */
#define D3D12_ROOT_CBV 0        /* + stage */
#define D3D12_ROOT_SRVS 3       /* + stage */
#define D3D12_ROOT_SAMPLERS 6   /* + stage */
#define D3D12_ROOT_UAVS 9
#define D3D12_ROOT_MOTION 10
#define D3D12_ROOT_PARAMS 11
#define D3D12_ROOT_MOTION_WORDS 8
#define D3D12_BIND_SRVS 32
#define D3D12_BIND_SAMPLERS 16
#define D3D12_BIND_UAVS 8
ID3D12RootSignature *d3d12_device_root_signature(d3d12_device *d);

/* ---- shaders ---- */

enum d3d12_stage
{
   D3D12_STAGE_VERTEX = 0,
   D3D12_STAGE_PIXEL,
   D3D12_STAGE_GEOMETRY
};

/* A thread's room for d3d12_shader_make: the arena rslc works in and the
 * container it returns, grown only past the largest stage the thread has
 * made (the arena doubled, from 2 MiB up to 64 MiB). Zeroed to start. */
typedef struct d3d12_shader_scratch
{
   void *arena;
   size_t arena_len;
   void *blob;
   size_t blob_cap;
   bool blob_lent;
   unsigned grown;
} d3d12_shader_scratch;
void d3d12_shader_scratch_free(d3d12_shader_scratch *sc);

/* A stage's DXIL, as a pipeline takes it */
typedef struct d3d12_shader
{
   enum d3d12_stage stage;
   void *code;
   uint32_t size;
} d3d12_shader;

/* A stage from GLSL as the decompiler writes it for Vulkan (#version 450,
 * descriptor bindings as Direct3D registers), compiled by rslc to DXIL in
 * @sc: on any thread. False with a message in @err where rslc refuses it. */
bool d3d12_shader_make(d3d12_shader *s, enum d3d12_stage stage, const char *glsl, size_t len,
      d3d12_shader_scratch *sc, char *err, size_t err_cap);
void d3d12_shader_free(d3d12_shader *s);

#ifdef __cplusplus
}
#endif

#endif
