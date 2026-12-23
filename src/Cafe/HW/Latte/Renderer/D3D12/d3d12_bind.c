/* What the Direct3D 12 renderer binds for a draw (d3d12_bind.h). C89. */

#include <string.h>

#include "d3d12_bind.h"

void d3d12_bind_init(d3d12_binds *b, d3d12_device *d)
{
   memset(b, 0, sizeof(*b));
   b->d = d;
}

void d3d12_bind_reset(d3d12_binds *b)
{
   memset(&b->want, 0, sizeof(b->want));
}

void d3d12_bind_forget(d3d12_binds *b)
{
   b->known = false;
}

void d3d12_bind_pipeline(d3d12_binds *b, ID3D12PipelineState *pso, D3D_PRIMITIVE_TOPOLOGY topology)
{
   b->want.pso = pso;
   b->want.topology = topology;
}

void d3d12_bind_vertex_buffer(d3d12_binds *b, unsigned slot, D3D12_GPU_VIRTUAL_ADDRESS address, UINT size, UINT stride)
{
   if (slot >= D3D12_BIND_VBS)
      return;
   b->want.vb[slot].BufferLocation = address;
   b->want.vb[slot].SizeInBytes = address ? size : 0;
   b->want.vb[slot].StrideInBytes = address ? stride : 0;
}

void d3d12_bind_index_buffer(d3d12_binds *b, D3D12_GPU_VIRTUAL_ADDRESS address, UINT size, DXGI_FORMAT format)
{
   b->want.ib.BufferLocation = address;
   b->want.ib.SizeInBytes = address ? size : 0;
   b->want.ib.Format = address ? format : DXGI_FORMAT_UNKNOWN;
}

void d3d12_bind_constants(d3d12_binds *b, enum d3d12_stage stage, D3D12_GPU_VIRTUAL_ADDRESS address)
{
   if ((unsigned)stage < D3D12_BIND_STAGES)
      b->want.cbv[stage] = address;
}

void d3d12_bind_texture(d3d12_binds *b, enum d3d12_stage stage, unsigned slot, D3D12_CPU_DESCRIPTOR_HANDLE view)
{
   if ((unsigned)stage < D3D12_BIND_STAGES && slot < D3D12_BIND_SRVS)
      b->want.srv[stage][slot] = view;
}

void d3d12_bind_sampler(d3d12_binds *b, enum d3d12_stage stage, unsigned slot, D3D12_CPU_DESCRIPTOR_HANDLE sampler)
{
   if ((unsigned)stage < D3D12_BIND_STAGES && slot < D3D12_BIND_SAMPLERS)
      b->want.sampler[stage][slot] = sampler;
}

void d3d12_bind_storage(d3d12_binds *b, unsigned slot, D3D12_CPU_DESCRIPTOR_HANDLE view)
{
   if (slot < D3D12_BIND_UAVS)
      b->want.uav[slot] = view;
}

void d3d12_bind_target(d3d12_binds *b, unsigned slot, D3D12_CPU_DESCRIPTOR_HANDLE view)
{
   if (slot < D3D12_BIND_RTVS)
      b->want.rtv[slot] = view;
}

void d3d12_bind_depth_target(d3d12_binds *b, D3D12_CPU_DESCRIPTOR_HANDLE view)
{
   b->want.dsv = view;
}

void d3d12_bind_viewport(d3d12_binds *b, const D3D12_VIEWPORT *viewport, const D3D12_RECT *scissor)
{
   b->want.viewport = *viewport;
   b->want.scissor = *scissor;
}

void d3d12_bind_states(d3d12_binds *b, const float blend_factor[4], UINT stencil_ref)
{
   memcpy(b->want.blend_factor, blend_factor, sizeof(b->want.blend_factor));
   b->want.stencil_ref = stencil_ref;
}

static bool all_none(const D3D12_CPU_DESCRIPTOR_HANDLE *h, unsigned n)
{
   unsigned i;
   for (i = 0; i < n; i++)
      if (h[i].ptr)
         return false;
   return true;
}

/* A table of @want (the device's @null where none) copied into the ring
 * and set at @param, where it differs from @bound (or nothing is known);
 * a table of none is not set (no stage reads what it does not have).
 * False where the ring has no room. */
static bool table_set(d3d12_binds *b, ID3D12GraphicsCommandList *l, enum d3d12_table_kind kind, UINT param,
      const D3D12_CPU_DESCRIPTOR_HANDLE *want, D3D12_CPU_DESCRIPTOR_HANDLE *bound, unsigned n,
      D3D12_CPU_DESCRIPTOR_HANDLE null)
{
   D3D12_CPU_DESCRIPTOR_HANDLE src[D3D12_BIND_SRVS];
   D3D12_GPU_DESCRIPTOR_HANDLE table;
   unsigned i;
   if (!memcmp(want, bound, n * sizeof(*want)))
      return true;
   if (all_none(want, n))
   {
      memcpy(bound, want, n * sizeof(*want));
      return true;
   }
   for (i = 0; i < n; i++)
      src[i] = want[i].ptr ? want[i] : null;
   if (!d3d12_table(b->d, kind, src, n, &table))
      return false;
   ID3D12GraphicsCommandList_SetGraphicsRootDescriptorTable(l, param, table);
   memcpy(bound, want, n * sizeof(*want));
   b->calls++;
   b->tables++;
   return true;
}

/* Everything that differs recorded; false where a table had no room */
static bool flush_once(d3d12_binds *b)
{
   ID3D12GraphicsCommandList *l = d3d12_device_list(b->d);
   d3d12_bind_side *w = &b->want, *o = &b->bound;
   unsigned s, i, first, last;
   if (!b->known || b->epoch != d3d12_device_epoch(b->d))
   {
      /* a new list, or one something else set: nothing is bound. Tables
       * and root views are "none" so that what is wanted is set */
      memset(o, 0, sizeof(*o));
      o->topology = D3D_PRIMITIVE_TOPOLOGY_UNDEFINED;
      o->viewport.Width = -1.0f;
      o->scissor.right = -1;
      o->blend_factor[0] = -1.0f;
      o->stencil_ref = ~0u;
      for (s = 0; s < D3D12_BIND_STAGES; s++)
         for (i = 0; i < D3D12_BIND_SRVS; i++)
            o->srv[s][i].ptr = ~(SIZE_T)0;
      for (s = 0; s < D3D12_BIND_STAGES; s++)
         for (i = 0; i < D3D12_BIND_SAMPLERS; i++)
            o->sampler[s][i].ptr = ~(SIZE_T)0;
      for (i = 0; i < D3D12_BIND_UAVS; i++)
         o->uav[i].ptr = ~(SIZE_T)0;
      o->dsv.ptr = ~(SIZE_T)0;
      ID3D12GraphicsCommandList_SetGraphicsRootSignature(l, d3d12_device_root_signature(b->d));
      b->calls++;
      b->known = true;
      b->epoch = d3d12_device_epoch(b->d);
   }
   if (w->pso && w->pso != o->pso)
   {
      ID3D12GraphicsCommandList_SetPipelineState(l, w->pso);
      o->pso = w->pso;
      b->calls++;
   }
   if (w->topology != o->topology)
   {
      ID3D12GraphicsCommandList_IASetPrimitiveTopology(l, w->topology);
      o->topology = w->topology;
      b->calls++;
   }
   /* the vertex buffers: one call for the run from the first that differs
    * to the last */
   first = D3D12_BIND_VBS;
   last = 0;
   for (i = 0; i < D3D12_BIND_VBS; i++)
      if (memcmp(&w->vb[i], &o->vb[i], sizeof(w->vb[i])))
      {
         if (first == D3D12_BIND_VBS)
            first = i;
         last = i;
      }
   if (first < D3D12_BIND_VBS)
   {
      ID3D12GraphicsCommandList_IASetVertexBuffers(l, first, last - first + 1, &w->vb[first]);
      memcpy(&o->vb[first], &w->vb[first], (last - first + 1) * sizeof(w->vb[0]));
      b->calls++;
   }
   if (memcmp(&w->ib, &o->ib, sizeof(w->ib)))
   {
      ID3D12GraphicsCommandList_IASetIndexBuffer(l, w->ib.BufferLocation ? &w->ib : NULL);
      o->ib = w->ib;
      b->calls++;
   }
   for (s = 0; s < D3D12_BIND_STAGES; s++)
   {
      if (w->cbv[s] && w->cbv[s] != o->cbv[s])
      {
         ID3D12GraphicsCommandList_SetGraphicsRootConstantBufferView(l, D3D12_ROOT_CBV + s, w->cbv[s]);
         o->cbv[s] = w->cbv[s];
         b->calls++;
      }
      if (!table_set(b, l, D3D12_TABLE_VIEWS, D3D12_ROOT_SRVS + s, w->srv[s], o->srv[s], D3D12_BIND_SRVS,
               d3d12_null_srv(b->d))
            || !table_set(b, l, D3D12_TABLE_SAMPLERS, D3D12_ROOT_SAMPLERS + s, w->sampler[s], o->sampler[s],
               D3D12_BIND_SAMPLERS, d3d12_null_sampler(b->d)))
         return false;
   }
   if (!table_set(b, l, D3D12_TABLE_VIEWS, D3D12_ROOT_UAVS, w->uav, o->uav, D3D12_BIND_UAVS, d3d12_null_uav(b->d)))
      return false;
   if (memcmp(w->rtv, o->rtv, sizeof(w->rtv)) || w->dsv.ptr != o->dsv.ptr)
   {
      D3D12_CPU_DESCRIPTOR_HANDLE rtv[D3D12_BIND_RTVS];
      unsigned count = 0;
      for (i = 0; i < D3D12_BIND_RTVS; i++)
         if (w->rtv[i].ptr)
            count = i + 1;
      for (i = 0; i < count; i++)
         rtv[i] = w->rtv[i].ptr ? w->rtv[i] : d3d12_null_rtv(b->d);
      ID3D12GraphicsCommandList_OMSetRenderTargets(l, count, count ? rtv : NULL, FALSE, w->dsv.ptr ? &w->dsv : NULL);
      memcpy(o->rtv, w->rtv, sizeof(o->rtv));
      o->dsv = w->dsv;
      b->calls++;
   }
   if (memcmp(&w->viewport, &o->viewport, sizeof(w->viewport)))
   {
      ID3D12GraphicsCommandList_RSSetViewports(l, 1, &w->viewport);
      o->viewport = w->viewport;
      b->calls++;
   }
   if (memcmp(&w->scissor, &o->scissor, sizeof(w->scissor)))
   {
      ID3D12GraphicsCommandList_RSSetScissorRects(l, 1, &w->scissor);
      o->scissor = w->scissor;
      b->calls++;
   }
   if (memcmp(w->blend_factor, o->blend_factor, sizeof(w->blend_factor)))
   {
      ID3D12GraphicsCommandList_OMSetBlendFactor(l, w->blend_factor);
      memcpy(o->blend_factor, w->blend_factor, sizeof(o->blend_factor));
      b->calls++;
   }
   if (w->stencil_ref != o->stencil_ref)
   {
      ID3D12GraphicsCommandList_OMSetStencilRef(l, w->stencil_ref);
      o->stencil_ref = w->stencil_ref;
      b->calls++;
   }
   return true;
}

bool d3d12_bind_flush(d3d12_binds *b)
{
   if (flush_once(b))
      return true;
   /* the rings the list's: submitted, and all of it again on the next */
   d3d12_device_submit(b->d);
   return flush_once(b);
}
