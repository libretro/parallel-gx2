/* What the Direct3D 12 renderer binds for a draw (d3d12_bind.c):
 *  - thousands of random changes to everything a draw binds, real views,
 *    samplers, targets and buffers among them, with submits, copies'
 *    draws (the epoch moved) and forgets now and then: after each flush
 *    the list has what was wanted, a flush with nothing changed records
 *    nothing, one after the epoch moved records everything again, a table
 *    is copied only where one of its descriptors changed;
 *  - draws through it: a pixel stage sampling the texture and sampler of
 *    its tables at t1 and s1 into two targets, the texture changed between
 *    two draws and each drawn with its own, across a submit too.
 * C89. */

#define COBJMACROS
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <d3d12.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "Cafe/HW/Latte/Renderer/D3D12/d3d12_bind.h"
#include "Cafe/HW/Latte/Renderer/D3D12/d3d12_texture.h"
#include "Cafe/HW/Latte/Renderer/D3D12/d3d12_state.h"

static int s_fails;
#define BCHECK(x) do { if (!(x)) { printf("%s:%d: CHECK(%s)\n", __FILE__, __LINE__, #x); s_fails++; } } while (0)

static d3d12_device *s_d;

static uint32_t s_seed = 99;
static unsigned rnd(unsigned n)
{
   s_seed = s_seed * 1664525u + 1013904223u;
   return (s_seed >> 8) % n;
}

static const char s_vs[] =
   "#version 450\n"
   "void main()\n"
   "{\n"
   "   vec2 p = vec2(float((gl_VertexIndex << 1) & 2), float(gl_VertexIndex & 2));\n"
   "   gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);\n"
   "}\n";
static const char s_ps[] =
   "#version 450\n"
   "layout(binding = 1) uniform sampler2D tex;\n"
   "layout(location = 0) out vec4 o;\n"
   "layout(location = 1) out vec4 o1;\n"
   "void main()\n"
   "{\n"
   "   o = texture(tex, vec2(0.5, 0.5));\n"
   "   o1 = o.bgra;\n"
   "}\n";

#define VIEWS 6
#define SAMPLERS 3

static bool bound_is_wanted(const d3d12_binds *b)
{
   const d3d12_bind_side *w = &b->want, *o = &b->bound;
   return w->pso == o->pso && w->topology == o->topology && !memcmp(w->vb, o->vb, sizeof(w->vb))
         && !memcmp(&w->ib, &o->ib, sizeof(w->ib)) && !memcmp(w->srv, o->srv, sizeof(w->srv))
         && !memcmp(w->sampler, o->sampler, sizeof(w->sampler)) && !memcmp(w->uav, o->uav, sizeof(w->uav))
         && !memcmp(w->rtv, o->rtv, sizeof(w->rtv)) && w->dsv.ptr == o->dsv.ptr
         && !memcmp(&w->viewport, &o->viewport, sizeof(w->viewport))
         && !memcmp(&w->scissor, &o->scissor, sizeof(w->scissor))
         && !memcmp(w->blend_factor, o->blend_factor, sizeof(w->blend_factor)) && w->stencil_ref == o->stencil_ref
         && (!w->cbv[0] || w->cbv[0] == o->cbv[0]) && (!w->cbv[1] || w->cbv[1] == o->cbv[1])
         && (!w->cbv[2] || w->cbv[2] == o->cbv[2]);
}

static void test_random(ID3D12PipelineState *psos[2], d3d12_texture *rts, d3d12_texture *ds,
      D3D12_CPU_DESCRIPTOR_HANDLE *views, D3D12_CPU_DESCRIPTOR_HANDLE *samplers, D3D12_GPU_VIRTUAL_ADDRESS buffer)
{
   d3d12_binds b;
   D3D12_CPU_DESCRIPTOR_HANDLE none;
   unsigned round, wrong = 0, idle_calls = 0, refreshed = 0, table_misses = 0;
   none.ptr = 0;
   d3d12_bind_init(&b, s_d);
   for (round = 0; round < 3000; round++)
   {
      const unsigned changes = 1 + rnd(6);
      uint32_t calls, tables, epoch;
      unsigned c;
      bool table_changed = false;
      for (c = 0; c < changes; c++)
      {
         const unsigned stage = rnd(3);
         switch (rnd(12))
         {
            case 0: d3d12_bind_pipeline(&b, psos[rnd(2)], (D3D_PRIMITIVE_TOPOLOGY)(1 + rnd(5))); break;
            case 1: d3d12_bind_vertex_buffer(&b, rnd(D3D12_BIND_VBS), rnd(3) ? buffer + 256 * rnd(16) : 0, 256, 4 * (1 + rnd(8))); break;
            case 2: d3d12_bind_index_buffer(&b, rnd(3) ? buffer + 256 * rnd(16) : 0, 512, rnd(2) ? DXGI_FORMAT_R16_UINT : DXGI_FORMAT_R32_UINT); break;
            case 3: d3d12_bind_constants(&b, (enum d3d12_stage)stage, buffer + 256 * rnd(16)); break;
            case 4:
            case 5:
            {
               const unsigned slot = rnd(4) ? rnd(4) : rnd(D3D12_BIND_SRVS);
               const D3D12_CPU_DESCRIPTOR_HANDLE v = rnd(4) ? views[rnd(VIEWS)] : none;
               table_changed |= b.want.srv[stage][slot].ptr != v.ptr;
               d3d12_bind_texture(&b, (enum d3d12_stage)stage, slot, v);
               break;
            }
            case 6:
            {
               const unsigned slot = rnd(D3D12_BIND_SAMPLERS);
               const D3D12_CPU_DESCRIPTOR_HANDLE v = rnd(4) ? samplers[rnd(SAMPLERS)] : none;
               table_changed |= b.want.sampler[stage][slot].ptr != v.ptr;
               d3d12_bind_sampler(&b, (enum d3d12_stage)stage, slot, v);
               break;
            }
            case 7:
            {
               const unsigned slot = rnd(D3D12_BIND_UAVS);
               const D3D12_CPU_DESCRIPTOR_HANDLE v = rnd(2) ? d3d12_null_uav(s_d) : none;
               table_changed |= b.want.uav[slot].ptr != v.ptr;
               d3d12_bind_storage(&b, slot, v);
               break;
            }
            case 8:
            {
               const unsigned slot = rnd(4);
               d3d12_bind_target(&b, slot, rnd(3) ? d3d12_texture_rtv(s_d, &rts[rnd(4)], 0, 0, 1) : none);
               break;
            }
            case 9: d3d12_bind_depth_target(&b, rnd(2) ? d3d12_texture_dsv(s_d, ds, 0, 0, 1) : none); break;
            case 10:
            {
               D3D12_VIEWPORT vp;
               D3D12_RECT sc;
               vp.TopLeftX = (float)rnd(4);
               vp.TopLeftY = (float)rnd(4);
               vp.Width = (float)(1 + rnd(8));
               vp.Height = (float)(1 + rnd(8));
               vp.MinDepth = 0.0f;
               vp.MaxDepth = 1.0f;
               sc.left = (LONG)rnd(4);
               sc.top = (LONG)rnd(4);
               sc.right = sc.left + 1 + (LONG)rnd(8);
               sc.bottom = sc.top + 1 + (LONG)rnd(8);
               d3d12_bind_viewport(&b, &vp, &sc);
               break;
            }
            default:
            {
               float f[4];
               f[0] = (float)rnd(3);
               f[1] = f[2] = f[3] = 0.5f;
               d3d12_bind_states(&b, f, rnd(4));
               break;
            }
         }
      }
      /* now and then something else had the list */
      switch (rnd(20))
      {
         case 0: d3d12_device_submit(s_d); refreshed++; break;
         case 1: d3d12_device_forget_bindings(s_d); refreshed++; break;
         case 2: d3d12_bind_forget(&b); refreshed++; break;
         default: break;
      }
      tables = b.tables;
      epoch = d3d12_device_epoch(s_d);
      BCHECK(d3d12_bind_flush(&b));
      if (!bound_is_wanted(&b))
         wrong++;
      /* (a table changed and not all none: copied; none changed and the
       * list known: not) */
      if (!table_changed && b.tables != tables && epoch == d3d12_device_epoch(s_d) && refreshed == 0)
         table_misses++;
      refreshed = 0;
      calls = b.calls;
      BCHECK(d3d12_bind_flush(&b));
      idle_calls += b.calls - calls;
   }
   /* after the epoch moved: all of it again, every table wanted included */
   {
      uint32_t calls, tables;
      unsigned s, wanted_tables = 0;
      /* (the rings emptied first: a flush that ran out of them would copy
       * its tables twice) */
      d3d12_device_wait(s_d, d3d12_device_submit(s_d));
      calls = b.calls;
      tables = b.tables;
      BCHECK(d3d12_bind_flush(&b));
      for (s = 0; s < 3; s++)
      {
         unsigned i, any = 0, anys = 0;
         for (i = 0; i < D3D12_BIND_SRVS; i++)
            any |= b.want.srv[s][i].ptr != 0;
         for (i = 0; i < D3D12_BIND_SAMPLERS; i++)
            anys |= b.want.sampler[s][i].ptr != 0;
         wanted_tables += any + anys;
      }
      {
         unsigned i, anyu = 0;
         for (i = 0; i < D3D12_BIND_UAVS; i++)
            anyu |= b.want.uav[i].ptr != 0;
         wanted_tables += anyu;
      }
      BCHECK(b.tables - tables == wanted_tables);
      BCHECK(b.calls - calls > wanted_tables);
   }
   printf("d3d12: 3000 rounds of random binds: %u wrong after a flush, %u calls where nothing changed, %u tables copied unchanged\n",
         wrong, idle_calls, table_misses);
   BCHECK(wrong == 0 && idle_calls == 0 && table_misses == 0);
   d3d12_device_wait(s_d, d3d12_device_submit(s_d));
}

/* A draw of the sampling pipeline into @rt with @view at t1: the colour
 * read back */
static uint32_t draw_sampled(d3d12_binds *b, ID3D12PipelineState *pso, d3d12_texture *rt, d3d12_texture *rt1,
      d3d12_texture *tex, D3D12_CPU_DESCRIPTOR_HANDLE sampler, d3d12_readback_pool *pool, uint32_t *second)
{
   D3D12_VIEWPORT vp;
   D3D12_RECT sc;
   d3d12_readback r;
   uint32_t pitch, px = 0;
   const void *m;
   vp.TopLeftX = vp.TopLeftY = 0.0f;
   vp.Width = vp.Height = 4.0f;
   vp.MinDepth = 0.0f;
   vp.MaxDepth = 1.0f;
   sc.left = sc.top = 0;
   sc.right = sc.bottom = 4;
   d3d12_texture_transition(s_d, tex, 0, 0, 0, 0, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
   d3d12_texture_transition(s_d, rt, 0, 0, 0, 0, D3D12_RESOURCE_STATE_RENDER_TARGET);
   d3d12_texture_transition(s_d, rt1, 0, 0, 0, 0, D3D12_RESOURCE_STATE_RENDER_TARGET);
   d3d12_bind_pipeline(b, pso, D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
   d3d12_bind_texture(b, D3D12_STAGE_PIXEL, 1, d3d12_texture_srv(s_d, tex, 0, 0, 0, 1, false));
   d3d12_bind_sampler(b, D3D12_STAGE_PIXEL, 1, sampler);
   d3d12_bind_target(b, 0, d3d12_texture_rtv(s_d, rt, 0, 0, 1));
   d3d12_bind_target(b, 1, d3d12_texture_rtv(s_d, rt1, 0, 0, 1));
   d3d12_bind_viewport(b, &vp, &sc);
   BCHECK(d3d12_bind_flush(b));
   ID3D12GraphicsCommandList_DrawInstanced(d3d12_device_list(s_d), 3, 1, 0, 0);
   if (!d3d12_readback_start(s_d, pool, &r, rt, 0, 0))
      return 0;
   m = d3d12_readback_data(s_d, pool, &r, &pitch, true);
   if (m)
      memcpy(&px, m, 4);
   d3d12_readback_release(pool, &r);
   *second = 0;
   if (d3d12_readback_start(s_d, pool, &r, rt1, 0, 0))
   {
      m = d3d12_readback_data(s_d, pool, &r, &pitch, true);
      if (m)
         memcpy(second, m, 4);
      d3d12_readback_release(pool, &r);
   }
   return px;
}

static void test_draws(ID3D12PipelineState *pso, D3D12_CPU_DESCRIPTOR_HANDLE sampler)
{
   static const uint32_t red[16] = { 0xFF0000FFu, 0xFF0000FFu, 0xFF0000FFu, 0xFF0000FFu, 0xFF0000FFu, 0xFF0000FFu,
      0xFF0000FFu, 0xFF0000FFu, 0xFF0000FFu, 0xFF0000FFu, 0xFF0000FFu, 0xFF0000FFu, 0xFF0000FFu, 0xFF0000FFu,
      0xFF0000FFu, 0xFF0000FFu };
   uint32_t blue[16];
   d3d12_readback_pool pool;
   d3d12_texture ta, tb, rt, rt1;
   d3d12_binds b;
   uint32_t got, tables, second;
   unsigned i;
   for (i = 0; i < 16; i++)
      blue[i] = 0xFFFF0000u;
   d3d12_readback_pool_init(&pool);
   d3d12_bind_init(&b, s_d);
   BCHECK(d3d12_texture_make(s_d, &ta, D3D12_DIM_2D, DXGI_FORMAT_R8G8B8A8_UNORM, 4, 4, 1, 1, 0));
   BCHECK(d3d12_texture_make(s_d, &tb, D3D12_DIM_2D, DXGI_FORMAT_R8G8B8A8_UNORM, 4, 4, 1, 1, 0));
   BCHECK(d3d12_texture_make(s_d, &rt, D3D12_DIM_2D, DXGI_FORMAT_R8G8B8A8_UNORM, 4, 4, 1, 1, D3D12_TEXTURE_TARGET));
   BCHECK(d3d12_texture_make(s_d, &rt1, D3D12_DIM_2D, DXGI_FORMAT_R8G8B8A8_UNORM, 4, 4, 1, 1, D3D12_TEXTURE_TARGET));
   BCHECK(d3d12_texture_upload(s_d, &ta, 0, 0, red, 16, 64));
   BCHECK(d3d12_texture_upload(s_d, &tb, 0, 0, blue, 16, 64));
   got = draw_sampled(&b, pso, &rt, &rt1, &ta, sampler, &pool, &second);
   BCHECK(got == 0xFF0000FFu);
   /* the second target written too (red as blue) */
   BCHECK(second == 0xFFFF0000u);
   /* the other texture, the list submitted by the read in between */
   got = draw_sampled(&b, pso, &rt, &rt1, &tb, sampler, &pool, &second);
   BCHECK(got == 0xFFFF0000u);
   /* the first again, nothing submitted between the two flushes: one table */
   BCHECK(d3d12_bind_flush(&b));
   tables = b.tables;
   d3d12_bind_texture(&b, D3D12_STAGE_PIXEL, 1, d3d12_texture_srv(s_d, &ta, 0, 0, 0, 1, false));
   BCHECK(d3d12_bind_flush(&b) && b.tables == tables + 1);
   BCHECK(d3d12_bind_flush(&b) && b.tables == tables + 1);
   got = draw_sampled(&b, pso, &rt, &rt1, &ta, sampler, &pool, &second);
   BCHECK(got == 0xFF0000FFu);
   printf("d3d12: draws through the binds, each with the texture its table had\n");
   d3d12_texture_free(s_d, &ta);
   d3d12_texture_free(s_d, &tb);
   d3d12_texture_free(s_d, &rt);
   d3d12_texture_free(s_d, &rt1);
   d3d12_readback_pool_free(s_d, &pool);
   d3d12_device_wait(s_d, d3d12_device_submit(s_d));
}

int d3d12_bind_tests(d3d12_device *d, ID3D12Resource *buffer)
{
   d3d12_shader_scratch sc;
   d3d12_shader vs, ps;
   d3d12_pipeline_state st;
   ID3D12PipelineState *psos[2];
   D3D12_CPU_DESCRIPTOR_HANDLE views[VIEWS], samplers[SAMPLERS];
   uint32_t view_slots[VIEWS], sampler_slots[SAMPLERS];
   d3d12_texture rts[4], ds;
   D3D12_SAMPLER_DESC sd;
   char err[256];
   unsigned i;
   s_d = d;
   memset(&sc, 0, sizeof(sc));
   if (!d3d12_shader_make(&vs, D3D12_STAGE_VERTEX, s_vs, sizeof(s_vs) - 1, &sc, err, sizeof(err))
         || !d3d12_shader_make(&ps, D3D12_STAGE_PIXEL, s_ps, sizeof(s_ps) - 1, &sc, err, sizeof(err)))
   {
      printf("FAIL: rslc: %s\n", err);
      d3d12_shader_scratch_free(&sc);
      return 1;
   }
   d3d12_shader_scratch_free(&sc);
   d3d12_pipeline_state_init(&st);
   st.targets[0] = st.targets[1] = DXGI_FORMAT_R8G8B8A8_UNORM;
   psos[0] = d3d12_pipeline_make(d, &st, &vs, NULL, &ps, NULL);
   st.raster.CullMode = D3D12_CULL_MODE_BACK;
   psos[1] = d3d12_pipeline_make(d, &st, &vs, NULL, &ps, NULL);
   BCHECK(psos[0] && psos[1]);
   memset(&sd, 0, sizeof(sd));
   sd.Filter = D3D12_FILTER_MIN_MAG_MIP_POINT;
   sd.AddressU = sd.AddressV = sd.AddressW = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
   sd.MaxLOD = D3D12_FLOAT32_MAX;
   for (i = 0; i < SAMPLERS; i++)
   {
      sampler_slots[i] = d3d12_slot_alloc(d, D3D12_HEAP_SAMPLERS);
      samplers[i] = d3d12_slot_cpu(d, D3D12_HEAP_SAMPLERS, sampler_slots[i]);
      sd.MipLODBias = (float)i;
      ID3D12Device_CreateSampler(d3d12_device_get(d), &sd, samplers[i]);
   }
   for (i = 0; i < VIEWS; i++)
   {
      D3D12_SHADER_RESOURCE_VIEW_DESC v;
      memset(&v, 0, sizeof(v));
      v.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
      v.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
      v.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
      v.Texture2D.MipLevels = 1;
      view_slots[i] = d3d12_slot_alloc(d, D3D12_HEAP_VIEWS);
      views[i] = d3d12_slot_cpu(d, D3D12_HEAP_VIEWS, view_slots[i]);
      ID3D12Device_CreateShaderResourceView(d3d12_device_get(d), NULL, &v, views[i]);
   }
   for (i = 0; i < 4; i++)
      BCHECK(d3d12_texture_make(d, &rts[i], D3D12_DIM_2D, DXGI_FORMAT_R8G8B8A8_UNORM, 8, 8, 1, 1, D3D12_TEXTURE_TARGET));
   BCHECK(d3d12_texture_make(d, &ds, D3D12_DIM_2D, DXGI_FORMAT_R32_TYPELESS, 8, 8, 1, 1, D3D12_TEXTURE_TARGET));
   if (psos[0] && psos[1])
   {
      test_random(psos, rts, &ds, views, samplers, ID3D12Resource_GetGPUVirtualAddress(buffer));
      test_draws(psos[0], samplers[0]);
   }
   for (i = 0; i < 4; i++)
      d3d12_texture_free(d, &rts[i]);
   d3d12_texture_free(d, &ds);
   for (i = 0; i < VIEWS; i++)
      d3d12_slot_free(d, D3D12_HEAP_VIEWS, view_slots[i]);
   for (i = 0; i < SAMPLERS; i++)
      d3d12_slot_free(d, D3D12_HEAP_SAMPLERS, sampler_slots[i]);
   for (i = 0; i < 2; i++)
      if (psos[i])
         ID3D12PipelineState_Release(psos[i]);
   d3d12_shader_free(&vs);
   d3d12_shader_free(&ps);
   return s_fails;
}
