/* The Direct3D 12 renderer's copies between textures by a draw
 * (d3d12_copy.h). C89. */

#include <stdlib.h>
#include <string.h>

#include "d3d12_copy.h"
#include "d3d12_state.h"
#include "../dxgi_copy.h"

#define PIPELINES 128

struct d3d12_copy
{
   d3d12_device *d;
   d3d12_shader vs;
   d3d12_shader ps[DXGI_COPY_PS_COUNT];
   uint32_t point, linear;       /* sampler slots */
   struct
   {
      int ps;
      DXGI_FORMAT format;        /* the target's view format, a depth one's for DXGI_COPY_TO_DEPTH */
      ID3D12PipelineState *pso;
   } pipelines[PIPELINES];
   uint32_t count;
};

uint32_t d3d12_copy_pipelines(const d3d12_copy *c)
{
   return c->count;
}

static bool has_pipeline(const d3d12_copy *c, int ps, DXGI_FORMAT f)
{
   uint32_t i;
   for (i = 0; i < c->count; i++)
      if (c->pipelines[i].ps == ps && c->pipelines[i].format == f)
         return true;
   return false;
}

static ID3D12PipelineState *pipeline_of(const d3d12_copy *c, int ps, DXGI_FORMAT f)
{
   uint32_t i;
   for (i = 0; i < c->count; i++)
      if (c->pipelines[i].ps == ps && c->pipelines[i].format == f)
         return c->pipelines[i].pso;
   return NULL;
}

/* The pipeline of @ps writing @f made, where the device can (one it cannot
 * write has none: its copies are refused) */
static void pipeline_make(d3d12_copy *c, int ps, DXGI_FORMAT f)
{
   d3d12_pipeline_state s;
   ID3D12PipelineState *pso;
   if (f == DXGI_FORMAT_UNKNOWN || c->count == PIPELINES || has_pipeline(c, ps, f))
      return;
   d3d12_pipeline_state_init(&s);
   if (ps == DXGI_COPY_TO_DEPTH)
   {
      s.depth.DepthEnable = TRUE;
      s.depth.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ALL;
      s.depth_format = f;
   }
   else
      s.targets[0] = f;
   pso = d3d12_pipeline_make(c->d, &s, &c->vs, NULL, &c->ps[ps], NULL);
   if (!pso)
      return;
   c->pipelines[c->count].ps = ps;
   c->pipelines[c->count].format = f;
   c->pipelines[c->count].pso = pso;
   c->count++;
}

static bool make_stage(d3d12_shader *s, enum d3d12_stage stage, int which, d3d12_shader_scratch *sc,
      char *err, size_t err_cap)
{
   size_t len;
   char *src = dxgi_copy_source(which, &len);
   bool ok;
   if (!src)
      return false;
   ok = d3d12_shader_make(s, stage, src, len, sc, err, err_cap);
   free(src);
   return ok;
}

d3d12_copy *d3d12_copy_new(d3d12_device *d, char *err, size_t err_cap)
{
   D3D12_SAMPLER_DESC sd;
   d3d12_shader_scratch sc;
   d3d12_copy *c = (d3d12_copy *)calloc(1, sizeof(*c));
   unsigned i, vk;
   bool ok;
   if (!c)
      return NULL;
   c->d = d;
   c->point = c->linear = ~0u;
   memset(&sc, 0, sizeof(sc));
   ok = make_stage(&c->vs, D3D12_STAGE_VERTEX, DXGI_COPY_VS, &sc, err, err_cap);
   for (i = 0; ok && i < DXGI_COPY_PS_COUNT; i++)
      ok = make_stage(&c->ps[i], D3D12_STAGE_PIXEL, (int)i, &sc, err, err_cap);
   d3d12_shader_scratch_free(&sc);
   c->point = d3d12_slot_alloc(d, D3D12_HEAP_SAMPLERS);
   c->linear = d3d12_slot_alloc(d, D3D12_HEAP_SAMPLERS);
   if (!ok || c->point == ~0u || c->linear == ~0u)
   {
      d3d12_copy_free(c);
      return NULL;
   }
   memset(&sd, 0, sizeof(sd));
   sd.Filter = D3D12_FILTER_MIN_MAG_MIP_POINT;
   sd.AddressU = sd.AddressV = sd.AddressW = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
   sd.ComparisonFunc = D3D12_COMPARISON_FUNC_NEVER;
   sd.MaxLOD = D3D12_FLOAT32_MAX;
   ID3D12Device_CreateSampler(d3d12_device_get(d), &sd, d3d12_slot_cpu(d, D3D12_HEAP_SAMPLERS, c->point));
   sd.Filter = D3D12_FILTER_MIN_MAG_MIP_LINEAR;
   ID3D12Device_CreateSampler(d3d12_device_get(d), &sd, d3d12_slot_cpu(d, D3D12_HEAP_SAMPLERS, c->linear));
   /* every format a copy can write: the raw views, every colour format (a
    * red, a blit), every depth format */
   for (vk = 0; vk < 256; vk++)
   {
      const DXGI_FORMAT f = dxgi_format_from_vk(vk);
      DXGI_FORMAT raw;
      if (f == DXGI_FORMAT_UNKNOWN || dxgi_format_block_side(f) > 1)
         continue;
      if (dxgi_format_is_depth(f))
      {
         pipeline_make(c, DXGI_COPY_TO_DEPTH, dxgi_format_depth_view(f));
         continue;
      }
      raw = dxgi_copy_raw_view(f);
      if (raw == DXGI_FORMAT_B5G6R5_UNORM || raw == DXGI_FORMAT_B5G5R5A1_UNORM || raw == DXGI_FORMAT_R11G11B10_FLOAT)
         pipeline_make(c, DXGI_COPY_BITS_FLOAT, raw);
      else
         pipeline_make(c, DXGI_COPY_BITS_UINT, raw);
      pipeline_make(c, DXGI_COPY_TO_COLOUR, f);
      pipeline_make(c, DXGI_COPY_BLIT, f);
   }
   return c;
}

void d3d12_copy_free(d3d12_copy *c)
{
   uint32_t i;
   if (!c)
      return;
   for (i = 0; i < c->count; i++)
      d3d12_device_release(c->d, (IUnknown *)c->pipelines[i].pso);
   if (c->point != ~0u)
      d3d12_slot_free(c->d, D3D12_HEAP_SAMPLERS, c->point);
   if (c->linear != ~0u)
      d3d12_slot_free(c->d, D3D12_HEAP_SAMPLERS, c->linear);
   d3d12_shader_free(&c->vs);
   for (i = 0; i < DXGI_COPY_PS_COUNT; i++)
      d3d12_shader_free(&c->ps[i]);
   free(c);
}

/* What one copy draws: its stage and target */
struct copy_draw
{
   int ps;
   const dxgi_copy_constants *k;
   d3d12_texture *src;
   uint32_t src_mip, src_slice;
   D3D12_CPU_DESCRIPTOR_HANDLE srv;
   unsigned slot;
   bool linear;
   d3d12_texture *dst;
   uint32_t dst_mip, dst_slice;
   D3D12_CPU_DESCRIPTOR_HANDLE target;   /* an RTV, or a DSV for DXGI_COPY_TO_DEPTH */
   DXGI_FORMAT format;
   uint32_t x, y, w, h;
};

static bool copy_draw(d3d12_copy *c, const struct copy_draw *q)
{
   D3D12_CPU_DESCRIPTOR_HANDLE views[D3D12_BIND_SRVS], samplers[D3D12_BIND_SAMPLERS];
   D3D12_GPU_DESCRIPTOR_HANDLE vt, st;
   ID3D12PipelineState *pso = pipeline_of(c, q->ps, q->format);
   const bool depth = q->ps == DXGI_COPY_TO_DEPTH;
   ID3D12GraphicsCommandList *l;
   D3D12_VIEWPORT vp;
   D3D12_RECT sc;
   d3d12_upload k;
   unsigned i;
   if (!pso || !q->srv.ptr || !q->target.ptr)
      return false;
   for (i = 0; i < D3D12_BIND_SRVS; i++)
      views[i] = d3d12_null_srv(c->d);
   views[q->slot] = q->srv;
   for (i = 0; i < D3D12_BIND_SAMPLERS; i++)
      samplers[i] = d3d12_slot_cpu(c->d, D3D12_HEAP_SAMPLERS, q->linear ? c->linear : c->point);
   if (!d3d12_upload_alloc(c->d, sizeof(*q->k), 256, &k))
   {
      d3d12_device_submit(c->d);
      if (!d3d12_upload_alloc(c->d, sizeof(*q->k), 256, &k))
         return false;
   }
   memcpy(k.cpu, q->k, sizeof(*q->k));
   if (!d3d12_table(c->d, D3D12_TABLE_VIEWS, views, D3D12_BIND_SRVS, &vt)
         || !d3d12_table(c->d, D3D12_TABLE_SAMPLERS, samplers, D3D12_BIND_SAMPLERS, &st))
   {
      d3d12_device_submit(c->d);
      if (!d3d12_table(c->d, D3D12_TABLE_VIEWS, views, D3D12_BIND_SRVS, &vt)
            || !d3d12_table(c->d, D3D12_TABLE_SAMPLERS, samplers, D3D12_BIND_SAMPLERS, &st))
         return false;
   }
   /* the source read where it is, the target written (a 3D texture: all
    * of its mip, which has one layer) */
   d3d12_texture_transition(c->d, q->src, q->src_mip, 1, q->src->dim == D3D12_DIM_3D ? 0 : q->src_slice, 1,
         D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
   d3d12_texture_transition(c->d, q->dst, q->dst_mip, 1, q->dst->dim == D3D12_DIM_3D ? 0 : q->dst_slice, 1,
         depth ? D3D12_RESOURCE_STATE_DEPTH_WRITE : D3D12_RESOURCE_STATE_RENDER_TARGET);
   l = d3d12_device_list(c->d);
   vp.TopLeftX = (float)q->x;
   vp.TopLeftY = (float)q->y;
   vp.Width = (float)q->w;
   vp.Height = (float)q->h;
   vp.MinDepth = 0.0f;
   vp.MaxDepth = 1.0f;
   sc.left = (LONG)q->x;
   sc.top = (LONG)q->y;
   sc.right = (LONG)(q->x + q->w);
   sc.bottom = (LONG)(q->y + q->h);
   ID3D12GraphicsCommandList_SetGraphicsRootSignature(l, d3d12_device_root_signature(c->d));
   ID3D12GraphicsCommandList_SetPipelineState(l, pso);
   ID3D12GraphicsCommandList_SetGraphicsRootConstantBufferView(l, D3D12_ROOT_CBV + D3D12_STAGE_PIXEL, k.gpu);
   ID3D12GraphicsCommandList_SetGraphicsRootDescriptorTable(l, D3D12_ROOT_SRVS + D3D12_STAGE_PIXEL, vt);
   ID3D12GraphicsCommandList_SetGraphicsRootDescriptorTable(l, D3D12_ROOT_SAMPLERS + D3D12_STAGE_PIXEL, st);
   ID3D12GraphicsCommandList_IASetPrimitiveTopology(l, D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
   ID3D12GraphicsCommandList_RSSetViewports(l, 1, &vp);
   ID3D12GraphicsCommandList_RSSetScissorRects(l, 1, &sc);
   if (depth)
      ID3D12GraphicsCommandList_OMSetRenderTargets(l, 0, NULL, FALSE, &q->target);
   else
      ID3D12GraphicsCommandList_OMSetRenderTargets(l, 1, &q->target, FALSE, NULL);
   ID3D12GraphicsCommandList_DrawInstanced(l, 3, 1, 0, 0);
   d3d12_device_forget_bindings(c->d);
   return true;
}

bool d3d12_copy_texels(d3d12_copy *c, d3d12_texture *dst, uint32_t dst_mip, uint32_t dst_slice,
      uint32_t dst_x, uint32_t dst_y, d3d12_texture *src, uint32_t src_mip, uint32_t src_slice,
      uint32_t src_x, uint32_t src_y, uint32_t width, uint32_t height)
{
   const bool src3d = src->dim == D3D12_DIM_3D;
   dxgi_copy_plan p;
   struct copy_draw q;
   if (dxgi_copy_same_family(dst->format, src->format) || dxgi_copy_block_pair(dst->format, src->format))
   {
      d3d12_texture_copy(c->d, dst, dst_mip, dst_slice, dst_x, dst_y, src, src_mip, src_slice, src_x, src_y,
            width, height);
      return true;
   }
   if (dxgi_format_is_depth(dst->format) || dxgi_format_is_depth(src->format)
         || !dxgi_copy_texels_plan(&p, dst->format, src->format, src3d, src_slice, dst_x, dst_y, src_x, src_y))
      return false;
   memset(&q, 0, sizeof(q));
   q.ps = p.ps;
   q.k = &p.k;
   q.src = src;
   q.src_mip = src_mip;
   q.src_slice = src_slice;
   q.srv = d3d12_texture_srv_as(c->d, src, src_mip, src3d ? 0 : src_slice, 1, p.src_view);
   q.slot = p.slot;
   q.dst = dst;
   q.dst_mip = dst_mip;
   q.dst_slice = dst_slice;
   q.target = d3d12_texture_rtv_as(c->d, dst, dst_mip, dst_slice, 1, p.dst_view);
   q.format = p.dst_view;
   q.x = dst_x;
   q.y = dst_y;
   q.w = width;
   q.h = height;
   return copy_draw(c, &q);
}

bool d3d12_copy_surface(d3d12_copy *c, d3d12_texture *dst, uint32_t dst_mip, uint32_t dst_slice,
      d3d12_texture *src, uint32_t src_mip, uint32_t src_slice, uint32_t width, uint32_t height)
{
   const bool src3d = src->dim == D3D12_DIM_3D;
   const bool depth = dxgi_format_is_depth(dst->format);
   dxgi_copy_constants k;
   struct copy_draw q;
   memset(&k, 0, sizeof(k));
   k.where[0] = src3d ? (int32_t)src_slice : 0;
   k.where[1] = src3d ? 1 : 0;
   memset(&q, 0, sizeof(q));
   q.ps = depth ? DXGI_COPY_TO_DEPTH : DXGI_COPY_TO_COLOUR;
   q.k = &k;
   q.src = src;
   q.src_mip = src_mip;
   q.src_slice = src_slice;
   q.srv = d3d12_texture_srv_as(c->d, src, src_mip, src3d ? 0 : src_slice, 1, DXGI_FORMAT_UNKNOWN);
   q.slot = src3d ? 4 : 2;
   q.dst = dst;
   q.dst_mip = dst_mip;
   q.dst_slice = dst_slice;
   q.target = depth ? d3d12_texture_dsv(c->d, dst, dst_mip, dst_slice, 1) : d3d12_texture_rtv(c->d, dst, dst_mip, dst_slice, 1);
   q.format = depth ? dxgi_format_depth_view(dst->format) : dst->format;
   q.w = width;
   q.h = height;
   return copy_draw(c, &q);
}

bool d3d12_copy_blit(d3d12_copy *c, d3d12_texture *dst, uint32_t dst_x, uint32_t dst_y, uint32_t dst_w, uint32_t dst_h,
      d3d12_texture *src, uint32_t src_w, uint32_t src_h, bool linear)
{
   dxgi_copy_constants k;
   struct copy_draw q;
   if (dxgi_format_is_depth(src->format) || dxgi_format_is_depth(dst->format) || !dst_w || !dst_h || !src_w || !src_h)
      return false;
   memset(&k, 0, sizeof(k));
   k.rect[0] = (int32_t)dst_x;
   k.rect[1] = (int32_t)dst_y;
   k.rect[2] = (int32_t)dst_w;
   k.rect[3] = (int32_t)dst_h;
   k.src[0] = src_w;
   k.src[1] = src_h;
   memset(&q, 0, sizeof(q));
   q.ps = DXGI_COPY_BLIT;
   q.k = &k;
   q.src = src;
   q.srv = d3d12_texture_srv_as(c->d, src, 0, 0, 1, DXGI_FORMAT_UNKNOWN);
   q.slot = 2;
   q.linear = linear;
   q.dst = dst;
   q.target = d3d12_texture_rtv(c->d, dst, 0, 0, 1);
   q.format = dst->format;
   q.x = dst_x;
   q.y = dst_y;
   q.w = dst_w;
   q.h = dst_h;
   return copy_draw(c, &q);
}
