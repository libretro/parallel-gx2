/* What the Direct3D 11 renderer binds for a draw (d3d11_bind.h). C89. */

#include <string.h>

#include "d3d11_bind.h"

void d3d11_bind_init(d3d11_binds *b, d3d11_device *d)
{
   memset(b, 0, sizeof(*b));
   b->d = d;
   b->want.topology = D3D11_PRIMITIVE_TOPOLOGY_UNDEFINED;
   b->known = false;
}

void d3d11_bind_reset(d3d11_binds *b)
{
   memset(&b->want, 0, sizeof(b->want));
   b->want.topology = D3D11_PRIMITIVE_TOPOLOGY_UNDEFINED;
}

void d3d11_bind_forget(d3d11_binds *b)
{
   b->known = false;
}

void d3d11_bind_shader(d3d11_binds *b, enum d3d11_stage stage, ID3D11DeviceChild *shader)
{
   b->want.shader[stage] = shader;
}

void d3d11_bind_input(d3d11_binds *b, ID3D11InputLayout *layout, D3D11_PRIMITIVE_TOPOLOGY topology)
{
   b->want.layout = layout;
   b->want.topology = topology;
}

void d3d11_bind_vertex_buffer(d3d11_binds *b, unsigned slot, ID3D11Buffer *buffer, UINT stride, UINT offset)
{
   if (slot >= D3D11_BIND_VBS)
      return;
   b->want.vb[slot] = buffer;
   b->want.vb_stride[slot] = buffer ? stride : 0;
   b->want.vb_offset[slot] = buffer ? offset : 0;
}

void d3d11_bind_index_buffer(d3d11_binds *b, ID3D11Buffer *buffer, DXGI_FORMAT format, UINT offset)
{
   b->want.ib = buffer;
   b->want.ib_format = buffer ? format : DXGI_FORMAT_UNKNOWN;
   b->want.ib_offset = buffer ? offset : 0;
}

void d3d11_bind_constants(d3d11_binds *b, enum d3d11_stage stage, unsigned slot, ID3D11Buffer *buffer,
      UINT first, UINT num)
{
   if (slot >= D3D11_BIND_CBS)
      return;
   b->want.cb[stage][slot] = buffer;
   b->want.cb_first[stage][slot] = buffer ? first : 0;
   b->want.cb_num[stage][slot] = buffer ? num : 0;
}

void d3d11_bind_texture(d3d11_binds *b, enum d3d11_stage stage, unsigned slot, ID3D11ShaderResourceView *view,
      ID3D11Resource *resource)
{
   if (slot >= D3D11_BIND_SRVS)
      return;
   b->want.srv[stage][slot].view = view;
   b->want.srv[stage][slot].resource = view ? resource : NULL;
}

void d3d11_bind_sampler(d3d11_binds *b, enum d3d11_stage stage, unsigned slot, ID3D11SamplerState *sampler)
{
   if (slot < D3D11_BIND_SAMPLERS)
      b->want.sampler[stage][slot] = sampler;
}

void d3d11_bind_target(d3d11_binds *b, unsigned slot, ID3D11RenderTargetView *view, ID3D11Resource *resource)
{
   if (slot >= D3D11_BIND_RTVS)
      return;
   b->want.rtv[slot] = view;
   b->want.rt_resource[slot] = view ? resource : NULL;
}

void d3d11_bind_depth_target(d3d11_binds *b, ID3D11DepthStencilView *view, ID3D11Resource *resource)
{
   b->want.dsv = view;
   b->want.ds_resource = view ? resource : NULL;
}

void d3d11_bind_storage(d3d11_binds *b, unsigned slot, ID3D11UnorderedAccessView *view)
{
   b->want.uav = slot < D3D11_1_UAV_SLOT_COUNT ? view : NULL;
   b->want.uav_slot = b->want.uav ? slot : 0;
}

void d3d11_bind_viewport(d3d11_binds *b, const D3D11_VIEWPORT *viewport, const D3D11_RECT *scissor)
{
   b->want.viewport = *viewport;
   b->want.scissor = *scissor;
}

void d3d11_bind_states(d3d11_binds *b, ID3D11BlendState *blend, const float factor[4],
      ID3D11DepthStencilState *depth, UINT stencil_ref, ID3D11RasterizerState *raster)
{
   b->want.blend = blend;
   memcpy(b->want.blend_factor, factor, sizeof(b->want.blend_factor));
   b->want.depth = depth;
   b->want.stencil_ref = stencil_ref;
   b->want.raster = raster;
}

void d3d11_bind_streamout(d3d11_binds *b, unsigned count, ID3D11Buffer *const *buffers, const UINT *offsets)
{
   unsigned i;
   for (i = 0; i < D3D11_BIND_SO; i++)
   {
      b->so[i] = i < count ? buffers[i] : NULL;
      b->so_offset[i] = i < count ? offsets[i] : 0;
   }
   b->so_dirty = true;
}

/* ------------------------------------------------------------------ */
/* Flushing                                                            */
/* ------------------------------------------------------------------ */

/* A resource the next draw renders to */
static bool is_target(const d3d11_bind_side *s, const ID3D11Resource *r)
{
   unsigned i;
   if (!r)
      return false;
   if (s->ds_resource == r)
      return true;
   for (i = 0; i < D3D11_BIND_RTVS; i++)
      if (s->rt_resource[i] == r)
         return true;
   return false;
}

static void set_shader(ID3D11DeviceContext1 *c, enum d3d11_stage stage, ID3D11DeviceChild *s)
{
   switch (stage)
   {
      case D3D11_STAGE_VERTEX:   ID3D11DeviceContext1_VSSetShader(c, (ID3D11VertexShader *)s, NULL, 0); break;
      case D3D11_STAGE_GEOMETRY: ID3D11DeviceContext1_GSSetShader(c, (ID3D11GeometryShader *)s, NULL, 0); break;
      default:                   ID3D11DeviceContext1_PSSetShader(c, (ID3D11PixelShader *)s, NULL, 0); break;
   }
}

static void set_constants(ID3D11DeviceContext1 *c, enum d3d11_stage stage, UINT start, UINT n,
      ID3D11Buffer *const *bufs, const UINT *first, const UINT *num)
{
   switch (stage)
   {
      case D3D11_STAGE_VERTEX:   ID3D11DeviceContext1_VSSetConstantBuffers1(c, start, n, bufs, first, num); break;
      case D3D11_STAGE_GEOMETRY: ID3D11DeviceContext1_GSSetConstantBuffers1(c, start, n, bufs, first, num); break;
      default:                   ID3D11DeviceContext1_PSSetConstantBuffers1(c, start, n, bufs, first, num); break;
   }
}

static void set_views(ID3D11DeviceContext1 *c, enum d3d11_stage stage, UINT start, UINT n,
      ID3D11ShaderResourceView *const *v)
{
   switch (stage)
   {
      case D3D11_STAGE_VERTEX:   ID3D11DeviceContext1_VSSetShaderResources(c, start, n, v); break;
      case D3D11_STAGE_GEOMETRY: ID3D11DeviceContext1_GSSetShaderResources(c, start, n, v); break;
      default:                   ID3D11DeviceContext1_PSSetShaderResources(c, start, n, v); break;
   }
}

static void set_samplers(ID3D11DeviceContext1 *c, enum d3d11_stage stage, UINT start, UINT n,
      ID3D11SamplerState *const *s)
{
   switch (stage)
   {
      case D3D11_STAGE_VERTEX:   ID3D11DeviceContext1_VSSetSamplers(c, start, n, s); break;
      case D3D11_STAGE_GEOMETRY: ID3D11DeviceContext1_GSSetSamplers(c, start, n, s); break;
      default:                   ID3D11DeviceContext1_PSSetSamplers(c, start, n, s); break;
   }
}

void d3d11_bind_flush(d3d11_binds *b)
{
   ID3D11DeviceContext1 *c = d3d11_device_context(b->d);
   d3d11_bind_side *w = &b->want, *o = &b->bound;
   const uint32_t epoch = d3d11_device_bindings_epoch(b->d);
   const bool all = !b->known || b->epoch != epoch;
   unsigned st, i, lo, hi;

   for (st = 0; st < D3D11_BIND_STAGES; st++)
      if (all || w->shader[st] != o->shader[st])
      {
         set_shader(c, (enum d3d11_stage)st, w->shader[st]);
         o->shader[st] = w->shader[st];
         b->calls++;
      }

   /* the input assembler */
   if (all || w->layout != o->layout)
   {
      ID3D11DeviceContext1_IASetInputLayout(c, w->layout);
      o->layout = w->layout;
      b->calls++;
   }
   if (all || w->topology != o->topology)
   {
      ID3D11DeviceContext1_IASetPrimitiveTopology(c, w->topology);
      o->topology = w->topology;
      b->calls++;
   }
   lo = D3D11_BIND_VBS;
   hi = 0;
   for (i = 0; i < D3D11_BIND_VBS; i++)
      if (all || w->vb[i] != o->vb[i] || w->vb_stride[i] != o->vb_stride[i] || w->vb_offset[i] != o->vb_offset[i])
      {
         if (i < lo)
            lo = i;
         hi = i + 1;
      }
   if (lo < hi)
   {
      ID3D11DeviceContext1_IASetVertexBuffers(c, lo, hi - lo, w->vb + lo, w->vb_stride + lo, w->vb_offset + lo);
      for (i = lo; i < hi; i++)
      {
         o->vb[i] = w->vb[i];
         o->vb_stride[i] = w->vb_stride[i];
         o->vb_offset[i] = w->vb_offset[i];
      }
      b->calls++;
   }
   if (all || w->ib != o->ib || w->ib_format != o->ib_format || w->ib_offset != o->ib_offset)
   {
      ID3D11DeviceContext1_IASetIndexBuffer(c, w->ib, w->ib_format, w->ib_offset);
      o->ib = w->ib;
      o->ib_format = w->ib_format;
      o->ib_offset = w->ib_offset;
      b->calls++;
   }

   /* the targets first: the runtime unbinds, wherever they are bound to be
    * read, the textures they render to */
   {
      bool differ = all || w->dsv != o->dsv || w->uav != o->uav || w->uav_slot != o->uav_slot;
      /* (the targets the storage buffer's slot drops are none) */
      for (i = 0; i < D3D11_BIND_RTVS && !differ; i++)
         differ = (w->uav && i >= w->uav_slot ? NULL : w->rtv[i]) != o->rtv[i];
      if (differ)
      {
         /* the storage buffer at its slot, the targets before it; none at
          * all past the targets, which unbinds one bound before */
         const UINT targets = w->uav && w->uav_slot < D3D11_BIND_RTVS ? w->uav_slot : D3D11_BIND_RTVS;
         const UINT slot = w->uav ? w->uav_slot : D3D11_BIND_RTVS;
         ID3D11DeviceContext1_OMSetRenderTargetsAndUnorderedAccessViews(c, targets, w->rtv, w->dsv, slot, 1, &w->uav, NULL);
         for (i = 0; i < D3D11_BIND_RTVS; i++)
         {
            o->rtv[i] = i < targets ? w->rtv[i] : NULL;
            o->rt_resource[i] = i < targets ? w->rt_resource[i] : NULL;
         }
         o->uav = w->uav;
         o->uav_slot = w->uav_slot;
         o->dsv = w->dsv;
         o->ds_resource = w->ds_resource;
         b->calls++;
         for (st = 0; st < D3D11_BIND_STAGES; st++)
            for (i = 0; i < D3D11_BIND_SRVS; i++)
               if (is_target(o, o->srv[st][i].resource))
               {
                  o->srv[st][i].view = NULL;
                  o->srv[st][i].resource = NULL;
               }
      }
   }

   for (st = 0; st < D3D11_BIND_STAGES; st++)
   {
      ID3D11ShaderResourceView *views[D3D11_BIND_SRVS];
      /* constants */
      lo = D3D11_BIND_CBS;
      hi = 0;
      for (i = 0; i < D3D11_BIND_CBS; i++)
         if (all || w->cb[st][i] != o->cb[st][i] || w->cb_first[st][i] != o->cb_first[st][i]
               || w->cb_num[st][i] != o->cb_num[st][i])
         {
            if (i < lo)
               lo = i;
            hi = i + 1;
         }
      if (lo < hi)
      {
         set_constants(c, (enum d3d11_stage)st, lo, hi - lo, w->cb[st] + lo, w->cb_first[st] + lo, w->cb_num[st] + lo);
         for (i = lo; i < hi; i++)
         {
            o->cb[st][i] = w->cb[st][i];
            o->cb_first[st][i] = w->cb_first[st][i];
            o->cb_num[st][i] = w->cb_num[st][i];
         }
         b->calls++;
      }
      /* textures: one that is a target of this draw is bound as none, as
       * the runtime would have it anyway */
      lo = D3D11_BIND_SRVS;
      hi = 0;
      for (i = 0; i < D3D11_BIND_SRVS; i++)
      {
         const bool blocked = is_target(w, w->srv[st][i].resource);
         views[i] = blocked ? NULL : w->srv[st][i].view;
         if (all || views[i] != o->srv[st][i].view)
         {
            if (i < lo)
               lo = i;
            hi = i + 1;
         }
      }
      if (lo < hi)
      {
         set_views(c, (enum d3d11_stage)st, lo, hi - lo, views + lo);
         for (i = lo; i < hi; i++)
         {
            o->srv[st][i].view = views[i];
            o->srv[st][i].resource = views[i] ? w->srv[st][i].resource : NULL;
         }
         b->calls++;
      }
      /* samplers */
      lo = D3D11_BIND_SAMPLERS;
      hi = 0;
      for (i = 0; i < D3D11_BIND_SAMPLERS; i++)
         if (all || w->sampler[st][i] != o->sampler[st][i])
         {
            if (i < lo)
               lo = i;
            hi = i + 1;
         }
      if (lo < hi)
      {
         set_samplers(c, (enum d3d11_stage)st, lo, hi - lo, w->sampler[st] + lo);
         for (i = lo; i < hi; i++)
            o->sampler[st][i] = w->sampler[st][i];
         b->calls++;
      }
   }

   /* the rasterizer and output merger */
   if (all || memcmp(&w->viewport, &o->viewport, sizeof(w->viewport)))
   {
      ID3D11DeviceContext1_RSSetViewports(c, 1, &w->viewport);
      o->viewport = w->viewport;
      b->calls++;
   }
   if (all || memcmp(&w->scissor, &o->scissor, sizeof(w->scissor)))
   {
      ID3D11DeviceContext1_RSSetScissorRects(c, 1, &w->scissor);
      o->scissor = w->scissor;
      b->calls++;
   }
   if (all || w->raster != o->raster)
   {
      ID3D11DeviceContext1_RSSetState(c, w->raster);
      o->raster = w->raster;
      b->calls++;
   }
   if (all || w->blend != o->blend || memcmp(w->blend_factor, o->blend_factor, sizeof(w->blend_factor)))
   {
      ID3D11DeviceContext1_OMSetBlendState(c, w->blend, w->blend_factor, 0xFFFFFFFFu);
      o->blend = w->blend;
      memcpy(o->blend_factor, w->blend_factor, sizeof(o->blend_factor));
      b->calls++;
   }
   if (all || w->depth != o->depth || w->stencil_ref != o->stencil_ref)
   {
      ID3D11DeviceContext1_OMSetDepthStencilState(c, w->depth, w->stencil_ref);
      o->depth = w->depth;
      o->stencil_ref = w->stencil_ref;
      b->calls++;
   }
   if (all || b->so_dirty)
   {
      ID3D11DeviceContext1_SOSetTargets(c, D3D11_BIND_SO, b->so, b->so_offset);
      b->so_dirty = false;
      b->calls++;
   }
   b->known = true;
   b->epoch = epoch;
}
