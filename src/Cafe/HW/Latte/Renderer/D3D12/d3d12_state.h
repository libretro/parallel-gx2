/* The Direct3D 12 renderer's state translation. C89.
 *
 * Cemu's pipeline state, in Vulkan's terms as the Vulkan renderer reads it
 * from the registers, as Direct3D 12's descriptions: translated by the
 * Direct3D 11 renderer's d3d11_state (Direct3D 12's blend, depth-stencil,
 * rasterizer, sampler and input element descriptions are Direct3D 11's,
 * value for value), so the two renderers cannot drift apart. A pipeline is
 * made of a d3d12_pipeline_state and its stages under the device's root
 * signature, on any thread (the device is free threaded): the renderer
 * makes them on its compile threads, never where a draw is recorded. */

#ifndef CEMU_D3D12_STATE_H
#define CEMU_D3D12_STATE_H

#include "d3d12_device.h"
#include "../D3D11/d3d11_state.h"

#ifdef __cplusplus
extern "C" {
#endif

#define D3D12_STATE_ELEMENTS 32

void d3d12_blend_desc(D3D12_BLEND_DESC *out, const VkPipelineColorBlendAttachmentState att[8], bool alpha_to_coverage);
void d3d12_depth_desc(D3D12_DEPTH_STENCIL_DESC *out, const d3d11_vk_depth *ds, uint8_t read_mask, uint8_t write_mask);
/* (scissoring is always on in Direct3D 12: a draw without one sets the
 * whole target) */
void d3d12_raster_desc(D3D12_RASTERIZER_DESC *out, const d3d11_vk_depth *ds, bool flipped,
      bool depth_bias, float bias_constant, float bias_slope, float bias_clamp, bool depth_clip, bool wireframe);
void d3d12_sampler_desc(D3D12_SAMPLER_DESC *out, const VkSamplerCreateInfo *info, const float border[4]);
/* At most D3D12_STATE_ELEMENTS */
uint32_t d3d12_input_elements(D3D12_INPUT_ELEMENT_DESC *out,
      const VkVertexInputBindingDescription *bindings, uint32_t binding_count,
      const VkVertexInputAttributeDescription *attributes, uint32_t attribute_count);
/* What a pipeline is made for (the draw sets the topology itself:
 * d3d11_topology, Direct3D 12's values being Direct3D 11's) */
D3D12_PRIMITIVE_TOPOLOGY_TYPE d3d12_topology_type(VkPrimitiveTopology t);

/* Samplers made once for each description and kept: descriptors of the
 * device's CPU heap, found by the description in a table of
 * D3D12_SAMPLER_CACHE (a power of two), made where a draw first asks for
 * one. On the thread that records. */
#define D3D12_SAMPLER_CACHE 1024
typedef struct d3d12_sampler_cache
{
   d3d12_device *d;
   struct
   {
      D3D12_SAMPLER_DESC desc;
      uint32_t slot;            /* ~0: empty */
   } e[D3D12_SAMPLER_CACHE];
   uint32_t count;
} d3d12_sampler_cache;
void d3d12_sampler_cache_init(d3d12_sampler_cache *c, d3d12_device *d);
void d3d12_sampler_cache_free(d3d12_sampler_cache *c);
/* The sampler of @desc: ptr 0 where the table or the heap is full */
D3D12_CPU_DESCRIPTOR_HANDLE d3d12_sampler_get(d3d12_sampler_cache *c, const D3D12_SAMPLER_DESC *desc);

/* Everything of a pipeline but its stages */
typedef struct d3d12_pipeline_state
{
   D3D12_BLEND_DESC blend;
   D3D12_RASTERIZER_DESC raster;
   D3D12_DEPTH_STENCIL_DESC depth;
   D3D12_INPUT_ELEMENT_DESC elements[D3D12_STATE_ELEMENTS];
   uint32_t element_count;
   D3D12_PRIMITIVE_TOPOLOGY_TYPE topology;
   D3D12_INDEX_BUFFER_STRIP_CUT_VALUE strip_cut;
   DXGI_FORMAT targets[8];       /* DXGI_FORMAT_UNKNOWN where none */
   DXGI_FORMAT depth_format;     /* DXGI_FORMAT_UNKNOWN where none */
   UINT sample_mask;
} d3d12_pipeline_state;

/* Defaults: nothing blended, written to all of no target, no depth test,
 * no culling, triangles */
void d3d12_pipeline_state_init(d3d12_pipeline_state *s);
/* A pipeline of @s with @vs, @gs and @ps (each may be NULL but @vs; a NULL
 * @ps draws nothing to the targets), on any thread: NULL where Direct3D
 * refuses it, with its code in @hr where it is not NULL */
ID3D12PipelineState *d3d12_pipeline_make(d3d12_device *d, const d3d12_pipeline_state *s, const d3d12_shader *vs,
      const d3d12_shader *gs, const d3d12_shader *ps, HRESULT *hr);

#ifdef __cplusplus
}
#endif

#endif
