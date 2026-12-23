/* The temporal upscaler's motion vector pass on Direct3D 12 (d3d12_motion.h).
 * C89. */

#include <stdlib.h>
#include <string.h>

#include "d3d12_motion.h"
#include "../dxgi_format.h"

#define MOTION_PIXELS (GLSL_MOTION_LOCATIONS - 1)

struct d3d12_motion_slot
{
   d3d12_texture vectors, depth;
   DXGI_FORMAT depth_format;   /* the scene's (typeless) the copy was made for */
};

struct d3d12_motion
{
   d3d12_device *d;
   d3d12_shader pixel[MOTION_PIXELS];
   /* the history, raw, at u7 */
   ID3D12Resource *history;
   D3D12_RESOURCE_STATES history_state;
   uint32_t history_uav;       /* a views slot */
   uint32_t history_bytes;
   bool history_cleared;
   /* the frame */
   d3d12_motion_draw *draws;
   uint32_t draw_count;
   /* the vertex stage's tables of the draw recorded last, kept while they
    * are the same */
   D3D12_CPU_DESCRIPTOR_HANDLE last_srv[D3D12_BIND_SRVS];
   D3D12_CPU_DESCRIPTOR_HANDLE last_sampler[D3D12_BIND_SAMPLERS];
   D3D12_GPU_DESCRIPTOR_HANDLE last_srvs, last_samplers;
   uint32_t last_epoch;
   bool last_known;
   struct d3d12_motion_slot slots[D3D12_MOTION_SLOTS];
};

static bool make_history(d3d12_motion *m, uint32_t places)
{
   D3D12_HEAP_PROPERTIES hp;
   D3D12_RESOURCE_DESC rd;
   D3D12_UNORDERED_ACCESS_VIEW_DESC uav;
   m->history_bytes = places * 16u;
   memset(&hp, 0, sizeof(hp));
   hp.Type = D3D12_HEAP_TYPE_DEFAULT;
   memset(&rd, 0, sizeof(rd));
   rd.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
   rd.Width = m->history_bytes;
   rd.Height = 1;
   rd.DepthOrArraySize = 1;
   rd.MipLevels = 1;
   rd.SampleDesc.Count = 1;
   rd.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
   rd.Flags = D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;
   m->history_state = D3D12_RESOURCE_STATE_UNORDERED_ACCESS;
   if (FAILED(ID3D12Device_CreateCommittedResource(d3d12_device_get(m->d), &hp, D3D12_HEAP_FLAG_NONE, &rd,
         m->history_state, NULL, &IID_ID3D12Resource, (void **)&m->history)))
   {
      m->history = NULL;
      return false;
   }
   m->history_uav = d3d12_slot_alloc(m->d, D3D12_HEAP_VIEWS);
   if (m->history_uav == ~0u)
      return false;
   memset(&uav, 0, sizeof(uav));
   uav.Format = DXGI_FORMAT_R32_TYPELESS;
   uav.ViewDimension = D3D12_UAV_DIMENSION_BUFFER;
   uav.Buffer.NumElements = m->history_bytes / 4u;
   uav.Buffer.Flags = D3D12_BUFFER_UAV_FLAG_RAW;
   ID3D12Device_CreateUnorderedAccessView(d3d12_device_get(m->d), m->history, NULL, &uav,
         d3d12_slot_cpu(m->d, D3D12_HEAP_VIEWS, m->history_uav));
   return true;
}

d3d12_motion *d3d12_motion_new(d3d12_device *d, uint32_t places)
{
   d3d12_motion *m = (d3d12_motion *)calloc(1, sizeof(*m));
   d3d12_shader_scratch sc;
   unsigned i;
   if (!m)
      return NULL;
   m->d = d;
   m->history_uav = ~0u;
   m->draws = (d3d12_motion_draw *)calloc(D3D12_MOTION_MAX_DRAWS, sizeof(*m->draws));
   if (!m->draws || !places || !make_history(m, places))
   {
      d3d12_motion_free(m);
      return NULL;
   }
   memset(&sc, 0, sizeof(sc));
   for (i = 0; i < MOTION_PIXELS; i++)
   {
      char src[2048];
      char err[256];
      const size_t n = glsl_motion_pixel(i, src, sizeof(src));
      if (!n || !d3d12_shader_make(&m->pixel[i], D3D12_STAGE_PIXEL, src, n, &sc, err, sizeof(err)))
         memset(&m->pixel[i], 0, sizeof(m->pixel[i]));
   }
   d3d12_shader_scratch_free(&sc);
   return m;
}

void d3d12_motion_free(d3d12_motion *m)
{
   unsigned i;
   if (!m)
      return;
   for (i = 0; i < MOTION_PIXELS; i++)
      d3d12_shader_free(&m->pixel[i]);
   for (i = 0; i < D3D12_MOTION_SLOTS; i++)
   {
      if (m->slots[i].vectors.resource)
         d3d12_texture_free(m->d, &m->slots[i].vectors);
      if (m->slots[i].depth.resource)
         d3d12_texture_free(m->d, &m->slots[i].depth);
   }
   if (m->history_uav != ~0u)
      d3d12_slot_free(m->d, D3D12_HEAP_VIEWS, m->history_uav);
   if (m->history)
      d3d12_device_release(m->d, (IUnknown *)m->history);
   free(m->draws);
   free(m);
}

const d3d12_shader *d3d12_motion_pixel(const d3d12_motion *m, unsigned location)
{
   if (location >= MOTION_PIXELS || !m->pixel[location].code)
      return NULL;
   return &m->pixel[location];
}

ID3D12Resource *d3d12_motion_history(const d3d12_motion *m)
{
   return m->history;
}

d3d12_texture *d3d12_motion_target(d3d12_motion *m, unsigned slot, bool depth)
{
   if (slot >= D3D12_MOTION_SLOTS)
      return NULL;
   return depth ? &m->slots[slot].depth : &m->slots[slot].vectors;
}

void d3d12_motion_push(struct glsl_motion_push *out, uint32_t first, int32_t prev, uint32_t per_instance,
      uint32_t base_vertex, uint32_t base_instance)
{
   (void)base_vertex;
   (void)base_instance;
   memset(out, 0, sizeof(*out));
   out->first = first;
   out->prev = prev;
   out->base_vertex = 0;
   out->base_instance = 0;
   out->per_instance = per_instance;
}

void d3d12_motion_pipeline_state(d3d12_pipeline_state *out, const d3d12_pipeline_state *draw)
{
   unsigned i;
   d3d12_pipeline_state_init(out);
   memcpy(out->elements, draw->elements, sizeof(out->elements));
   out->element_count = draw->element_count;
   out->topology = draw->topology;
   out->strip_cut = draw->strip_cut;
   out->raster = draw->raster;
   out->raster.DepthBias = 0;
   out->raster.DepthBiasClamp = 0.0f;
   out->raster.SlopeScaledDepthBias = 0.0f;
   out->raster.FillMode = D3D12_FILL_MODE_SOLID;
   out->depth.DepthEnable = draw->depth.DepthEnable;
   out->depth.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ZERO;
   /* the surface the scene left: as near as it, or nearer */
   out->depth.DepthFunc = draw->depth.DepthFunc == D3D12_COMPARISON_FUNC_LESS ? D3D12_COMPARISON_FUNC_LESS_EQUAL
      : draw->depth.DepthFunc == D3D12_COMPARISON_FUNC_GREATER ? D3D12_COMPARISON_FUNC_GREATER_EQUAL
      : draw->depth.DepthFunc;
   out->depth.StencilEnable = FALSE;
   for (i = 0; i < 8; i++)
      out->targets[i] = DXGI_FORMAT_UNKNOWN;
   out->targets[0] = D3D12_MOTION_VECTOR_FORMAT;
   out->blend.RenderTarget[0].RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_RED | D3D12_COLOR_WRITE_ENABLE_GREEN;
   out->depth_format = draw->depth_format;
}

void d3d12_motion_begin_frame(d3d12_motion *m)
{
   m->draw_count = 0;
}

uint32_t d3d12_motion_draws(const d3d12_motion *m)
{
   return m->draw_count;
}

/* The vertex stage's tables as @b has them, copied into the rings where
 * they differ from the last recorded */
static bool vertex_tables(d3d12_motion *m, const d3d12_binds *b)
{
   const d3d12_bind_side *w = &b->want;
   D3D12_CPU_DESCRIPTOR_HANDLE srv[D3D12_BIND_SRVS], sampler[D3D12_BIND_SAMPLERS];
   const D3D12_CPU_DESCRIPTOR_HANDLE null_srv = d3d12_null_srv(m->d), null_sampler = d3d12_null_sampler(m->d);
   unsigned i;
   if (m->last_known && !memcmp(m->last_srv, w->srv[D3D12_STAGE_VERTEX], sizeof(m->last_srv))
         && !memcmp(m->last_sampler, w->sampler[D3D12_STAGE_VERTEX], sizeof(m->last_sampler)))
      return true;
   for (i = 0; i < D3D12_BIND_SRVS; i++)
      srv[i] = w->srv[D3D12_STAGE_VERTEX][i].ptr ? w->srv[D3D12_STAGE_VERTEX][i] : null_srv;
   for (i = 0; i < D3D12_BIND_SAMPLERS; i++)
      sampler[i] = w->sampler[D3D12_STAGE_VERTEX][i].ptr ? w->sampler[D3D12_STAGE_VERTEX][i] : null_sampler;
   m->last_known = false;
   if (!d3d12_table(m->d, D3D12_TABLE_VIEWS, srv, D3D12_BIND_SRVS, &m->last_srvs)
         || !d3d12_table(m->d, D3D12_TABLE_SAMPLERS, sampler, D3D12_BIND_SAMPLERS, &m->last_samplers))
      return false;
   memcpy(m->last_srv, w->srv[D3D12_STAGE_VERTEX], sizeof(m->last_srv));
   memcpy(m->last_sampler, w->sampler[D3D12_STAGE_VERTEX], sizeof(m->last_sampler));
   m->last_known = true;
   return true;
}

bool d3d12_motion_record(d3d12_motion *m, const d3d12_binds *b, ID3D12PipelineState *pso, uint32_t count,
      uint32_t instances, uint32_t base, uint32_t first_instance, const struct glsl_motion_push *push)
{
   const d3d12_bind_side *w = &b->want;
   d3d12_motion_draw *dr;
   if (m->draw_count >= D3D12_MOTION_MAX_DRAWS || !pso || !vertex_tables(m, b))
      return false;
   dr = &m->draws[m->draw_count++];
   dr->pso = pso;
   dr->topology = w->topology;
   memcpy(dr->vb, w->vb, sizeof(dr->vb));
   dr->ib = w->ib;
   dr->vars = w->cbv[D3D12_STAGE_VERTEX];
   dr->srvs = m->last_srvs;
   dr->samplers = m->last_samplers;
   dr->count = count;
   dr->instances = instances;
   dr->base = base;
   dr->first_instance = first_instance;
   dr->viewport = w->viewport;
   dr->scissor = w->scissor;
   dr->push = *push;
   dr->push.width = w->viewport.Width;
   dr->push.height = w->viewport.Height;
   return true;
}

/* The slot's targets for a scene of this size and depth format, made
 * again when they change */
static bool slot_targets(d3d12_motion *m, struct d3d12_motion_slot *s, const d3d12_texture *depth,
      uint32_t width, uint32_t height)
{
   if (s->vectors.resource && (s->vectors.width != width || s->vectors.height != height))
      d3d12_texture_free(m->d, &s->vectors);
   if (s->depth.resource && (s->depth_format != depth->format || s->depth.width != depth->width
         || s->depth.height != depth->height))
      d3d12_texture_free(m->d, &s->depth);
   if (!s->vectors.resource && !d3d12_texture_make(m->d, &s->vectors, D3D12_DIM_2D, D3D12_MOTION_VECTOR_FORMAT,
         width, height, 1, 1, D3D12_TEXTURE_TARGET | D3D12_TEXTURE_TYPED))
      return false;
   /* (the copy's whole: Direct3D copies a depth texture's subresource whole) */
   if (!s->depth.resource && !d3d12_texture_make(m->d, &s->depth, D3D12_DIM_2D, depth->format, depth->width,
         depth->height, 1, 1, 0))
      return false;
   s->depth_format = depth->format;
   return true;
}

bool d3d12_motion_run(d3d12_motion *m, d3d12_texture *depth, D3D12_CPU_DESCRIPTOR_HANDLE dsv, uint32_t width,
      uint32_t height, unsigned slot, struct retro_hw_upscaler_image *vectors, struct retro_hw_upscaler_image *depth_out)
{
   static const float zero[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
   const D3D12_RESOURCE_STATES read = (D3D12_RESOURCE_STATES)(D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE
         | D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
   struct d3d12_motion_slot *s;
   ID3D12GraphicsCommandList *l;
   D3D12_CPU_DESCRIPTOR_HANDLE rtv, uavs[D3D12_BIND_UAVS];
   D3D12_GPU_DESCRIPTOR_HANDLE uav_table;
   D3D12_RESOURCE_BARRIER barrier;
   D3D12_TEXTURE_COPY_LOCATION to, from;
   ID3D12PipelineState *pso = NULL;
   D3D_PRIMITIVE_TOPOLOGY topology = D3D_PRIMITIVE_TOPOLOGY_UNDEFINED;
   uint32_t i;
   if (slot >= D3D12_MOTION_SLOTS || !depth || !depth->resource || !dsv.ptr || !width || !height
         || !dxgi_format_is_depth(depth->format))
      return false;
   s = &m->slots[slot];
   if (!slot_targets(m, s, depth, width, height))
      return false;
   rtv = d3d12_texture_rtv(m->d, &s->vectors, 0, 0, 1);
   for (i = 0; i < D3D12_BIND_UAVS; i++)
      uavs[i] = d3d12_null_uav(m->d);
   uavs[GLSL_MOTION_HISTORY_BINDING] = d3d12_slot_cpu(m->d, D3D12_HEAP_VIEWS, m->history_uav);
   if (!rtv.ptr || !d3d12_table(m->d, D3D12_TABLE_VIEWS, uavs, D3D12_BIND_UAVS, &uav_table))
      return false;
   l = d3d12_device_list(m->d);
   d3d12_transition(m->d, m->history, &m->history_state, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
   if (!m->history_cleared)
   {
      /* (the history read before anything is written reads as zero) */
      static const UINT zeros[4] = { 0, 0, 0, 0 };
      D3D12_GPU_DESCRIPTOR_HANDLE at = uav_table;
      at.ptr += (UINT64)GLSL_MOTION_HISTORY_BINDING
            * ID3D12Device_GetDescriptorHandleIncrementSize(d3d12_device_get(m->d), D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
      ID3D12GraphicsCommandList_ClearUnorderedAccessViewUint(l, at, uavs[GLSL_MOTION_HISTORY_BINDING],
            m->history, zeros, 0, NULL);
      m->history_cleared = true;
   }
   /* the history written by the frame before (or cleared), read and
    * written now */
   memset(&barrier, 0, sizeof(barrier));
   barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_UAV;
   barrier.UAV.pResource = m->history;
   ID3D12GraphicsCommandList_ResourceBarrier(l, 1, &barrier);

   d3d12_texture_transition(m->d, &s->vectors, 0, 1, 0, 1, D3D12_RESOURCE_STATE_RENDER_TARGET);
   d3d12_texture_transition(m->d, depth, 0, 1, 0, 1, D3D12_RESOURCE_STATE_DEPTH_WRITE);
   ID3D12GraphicsCommandList_ClearRenderTargetView(l, rtv, zero, 0, NULL);
   ID3D12GraphicsCommandList_OMSetRenderTargets(l, 1, &rtv, FALSE, &dsv);
   ID3D12GraphicsCommandList_SetGraphicsRootSignature(l, d3d12_device_root_signature(m->d));
   ID3D12GraphicsCommandList_SetGraphicsRootDescriptorTable(l, D3D12_ROOT_UAVS, uav_table);
   for (i = 0; i < m->draw_count; i++)
   {
      const d3d12_motion_draw *dr = &m->draws[i];
      if (dr->pso != pso)
      {
         ID3D12GraphicsCommandList_SetPipelineState(l, dr->pso);
         pso = dr->pso;
      }
      if (dr->topology != topology)
      {
         ID3D12GraphicsCommandList_IASetPrimitiveTopology(l, dr->topology);
         topology = dr->topology;
      }
      if (dr->vars)
         ID3D12GraphicsCommandList_SetGraphicsRootConstantBufferView(l, D3D12_ROOT_CBV + D3D12_STAGE_VERTEX, dr->vars);
      ID3D12GraphicsCommandList_SetGraphicsRootDescriptorTable(l, D3D12_ROOT_SRVS + D3D12_STAGE_VERTEX, dr->srvs);
      ID3D12GraphicsCommandList_SetGraphicsRootDescriptorTable(l, D3D12_ROOT_SAMPLERS + D3D12_STAGE_VERTEX, dr->samplers);
      ID3D12GraphicsCommandList_SetGraphicsRoot32BitConstants(l, D3D12_ROOT_MOTION, D3D12_ROOT_MOTION_WORDS, &dr->push, 0);
      ID3D12GraphicsCommandList_IASetVertexBuffers(l, 0, D3D12_BIND_VBS, dr->vb);
      ID3D12GraphicsCommandList_RSSetViewports(l, 1, &dr->viewport);
      ID3D12GraphicsCommandList_RSSetScissorRects(l, 1, &dr->scissor);
      if (dr->ib.BufferLocation)
      {
         ID3D12GraphicsCommandList_IASetIndexBuffer(l, &dr->ib);
         ID3D12GraphicsCommandList_DrawIndexedInstanced(l, dr->count, dr->instances, 0, (INT)dr->base, dr->first_instance);
      }
      else
         ID3D12GraphicsCommandList_DrawInstanced(l, dr->count, dr->instances, dr->base, dr->first_instance);
   }
   d3d12_device_forget_bindings(m->d);

   /* the depth beside the vectors, as the frontend reads them */
   d3d12_texture_transition(m->d, depth, 0, 1, 0, 1, D3D12_RESOURCE_STATE_COPY_SOURCE);
   d3d12_texture_transition(m->d, &s->depth, 0, 1, 0, 1, D3D12_RESOURCE_STATE_COPY_DEST);
   memset(&to, 0, sizeof(to));
   to.pResource = s->depth.resource;
   to.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
   memset(&from, 0, sizeof(from));
   from.pResource = depth->resource;
   from.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
   ID3D12GraphicsCommandList_CopyTextureRegion(l, &to, 0, 0, 0, &from, NULL);
   d3d12_texture_transition(m->d, &s->depth, 0, 1, 0, 1, read);
   d3d12_texture_transition(m->d, &s->vectors, 0, 1, 0, 1, read);

   memset(vectors, 0, sizeof(*vectors));
   vectors->image = (uint64_t)(uintptr_t)s->vectors.resource;
   vectors->format = (unsigned)D3D12_MOTION_VECTOR_FORMAT;
   vectors->state = (unsigned)read;
   vectors->width = width;
   vectors->height = height;
   memset(depth_out, 0, sizeof(*depth_out));
   depth_out->image = (uint64_t)(uintptr_t)s->depth.resource;
   depth_out->format = (unsigned)dxgi_format_shader_view(depth->format, false);
   depth_out->state = (unsigned)read;
   depth_out->width = width;
   depth_out->height = height;
   return true;
}
