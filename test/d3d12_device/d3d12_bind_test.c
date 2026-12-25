/* What the Direct3D 12 renderer binds for a draw (d3d12_bind.c):
 *  - thousands of random changes to everything a draw binds, real views,
 *    samplers, targets and buffers among them, with submits, copies'
 *    draws (the epoch moved) and forgets now and then: after each flush
 *    the list has what was wanted, a flush with nothing changed records
 *    nothing, one after the epoch moved records everything again, a table
 *    is copied only where one of its descriptors changed;
 *  - draws through it: a pixel stage sampling the texture and sampler of
 *    its tables at t1 and s1 into two targets, the texture changed between
 *    two draws and each drawn with its own, across a submit too;
 *  - a compared lookup at a level made of fetches (_cmpL2, _cmpL2A) in
 *    DXIL as Direct3D 12 compares at the level: every comparison, filter,
 *    mip filter and wrap, and with texel offsets, of a 2D and of an array's
 *    layer.
 * C89. */

#define COBJMACROS
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <d3d12.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

#include "Cafe/HW/Latte/Renderer/D3D12/d3d12_bind.h"
#include "Cafe/HW/Latte/Renderer/D3D12/d3d12_texture.h"
#include "Cafe/HW/Latte/Renderer/D3D12/d3d12_state.h"
#include "Cafe/HW/Latte/Renderer/d3d_uniforms.h"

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

/* A compared lookup at a level made of fetches (_cmpL2 of
 * d3d_uniform_compare_level_source) in DXIL against Direct3D 12's own
 * comparison at level zero of a view of the level alone, as the Direct3D 11
 * test compares them: every comparison, filter, mip filter and wrap */
static const char s_ps_cmp[] =
   "#version 450\n"
   "layout(binding = 1) uniform sampler2D t_cmp;\n"
   "layout(binding = 0, std140) uniform V { vec4 p; uvec4 q; };\n"
   "layout(location = 0) out vec4 o;\n";
static const char s_ps_cmp_main[] =
   "void main()\n"
   "{\n"
   "   o = vec4(_cmpL2(t_cmp, p.xyz, p.w, ivec2(q.yz), q.x));\n"
   "}\n";
static const char s_ps_cmp_ref[] =
   "#version 450\n"
   "layout(binding = 1) uniform sampler2DShadow t;\n"
   "layout(binding = 0, std140) uniform V { vec4 p; uvec4 q; };\n"
   "layout(location = 0) out vec4 o;\n"
   "void main()\n"
   "{\n"
   "   o = vec4(textureLod(t, p.xyz, 0.0));\n"
   "}\n";

#define CMP_SIZE 8
#define CMP_LEVELS 4

/* One draw of @pso into @rt (1 x 1, float), @srv and @smp at t1 and s1,
 * the constants @p and @w: the value drawn, -1 on failure */
static float cmp_draw(d3d12_binds *b, ID3D12PipelineState *pso, d3d12_texture *rt, d3d12_texture *tex,
      D3D12_CPU_DESCRIPTOR_HANDLE srv, D3D12_CPU_DESCRIPTOR_HANDLE smp, d3d12_readback_pool *pool,
      const float p[4], uint32_t w, int ox, int oy)
{
   D3D12_VIEWPORT vp;
   D3D12_RECT sc;
   d3d12_readback r;
   d3d12_upload cb;
   uint32_t pitch, words[8];
   const void *m;
   float out = -1.f;
   memcpy(words, p, 16);
   words[4] = w;
   words[5] = (uint32_t)ox;
   words[6] = (uint32_t)oy;
   words[7] = 0;
   if (!d3d12_upload_alloc(s_d, 256, 256, &cb))
      return -1.f;
   memcpy(cb.cpu, words, sizeof(words));
   vp.TopLeftX = vp.TopLeftY = 0.0f;
   vp.Width = vp.Height = 1.0f;
   vp.MinDepth = 0.0f;
   vp.MaxDepth = 1.0f;
   sc.left = sc.top = 0;
   sc.right = sc.bottom = 1;
   d3d12_texture_transition(s_d, tex, 0, 0, 0, 0, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
   d3d12_texture_transition(s_d, rt, 0, 0, 0, 0, D3D12_RESOURCE_STATE_RENDER_TARGET);
   d3d12_bind_pipeline(b, pso, D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
   d3d12_bind_constants(b, D3D12_STAGE_PIXEL, cb.gpu);
   d3d12_bind_texture(b, D3D12_STAGE_PIXEL, 1, srv);
   d3d12_bind_sampler(b, D3D12_STAGE_PIXEL, 1, smp);
   d3d12_bind_target(b, 0, d3d12_texture_rtv(s_d, rt, 0, 0, 1));
   d3d12_bind_viewport(b, &vp, &sc);
   if (!d3d12_bind_flush(b))
      return -1.f;
   ID3D12GraphicsCommandList_DrawInstanced(d3d12_device_list(s_d), 3, 1, 0, 0);
   if (!d3d12_readback_start(s_d, pool, &r, rt, 0, 0))
      return -1.f;
   m = d3d12_readback_data(s_d, pool, &r, &pitch, true);
   if (m)
      memcpy(&out, m, 4);
   d3d12_readback_release(pool, &r);
   return out;
}

static void cmp_sampler(d3d12_device *d, D3D12_CPU_DESCRIPTOR_HANDLE at, unsigned func, int linear, unsigned clamp,
      int white)
{
   static const D3D12_TEXTURE_ADDRESS_MODE modes[8] = {
      D3D12_TEXTURE_ADDRESS_MODE_WRAP, D3D12_TEXTURE_ADDRESS_MODE_MIRROR, D3D12_TEXTURE_ADDRESS_MODE_CLAMP,
      D3D12_TEXTURE_ADDRESS_MODE_MIRROR_ONCE, D3D12_TEXTURE_ADDRESS_MODE_CLAMP, D3D12_TEXTURE_ADDRESS_MODE_BORDER,
      D3D12_TEXTURE_ADDRESS_MODE_BORDER, D3D12_TEXTURE_ADDRESS_MODE_BORDER };
   D3D12_SAMPLER_DESC sd;
   memset(&sd, 0, sizeof(sd));
   sd.Filter = linear ? D3D12_FILTER_COMPARISON_MIN_MAG_LINEAR_MIP_POINT : D3D12_FILTER_COMPARISON_MIN_MAG_MIP_POINT;
   sd.AddressU = sd.AddressV = sd.AddressW = modes[clamp & 7u];
   sd.ComparisonFunc = (D3D12_COMPARISON_FUNC)(func + 1);
   sd.BorderColor[0] = sd.BorderColor[1] = sd.BorderColor[2] = sd.BorderColor[3] = white ? 1.f : 0.f;
   sd.MaxLOD = D3D12_FLOAT32_MAX;
   ID3D12Device_CreateSampler(d3d12_device_get(d), &sd, at);
}

/* The level or two a compared lookup at @lod reads as Vulkan picks them
 * (mip filter @mf; NONE as Cemu makes it, its range 0 to 0.25), the
 * second's weight, and whether it minifies */
static void cmp_levels(unsigned mf, float lod, unsigned *d0, unsigned *d1, float *frac, int *minifies)
{
   const float lv = mf == 0 ? (lod < 0.f ? 0.f : lod > 0.25f ? 0.25f : lod) : (lod < 0.f ? 0.f : lod);
   *minifies = lv > 0.f;
   *frac = 0.f;
   if (mf == 0)
      *d0 = *d1 = 0;
   else if (mf == 1)
   {
      *d0 = lv <= 0.5f ? 0u : (unsigned)ceil(lv + 0.5f) - 1u;
      if (*d0 > CMP_LEVELS - 1)
         *d0 = CMP_LEVELS - 1;
      *d1 = *d0;
   }
   else
   {
      *d0 = (unsigned)floor(lv);
      if (*d0 >= CMP_LEVELS - 1)
         *d0 = *d1 = CMP_LEVELS - 1;
      else
      {
         *d1 = *d0 + 1;
         *frac = lv - (float)*d0;
      }
   }
}

/* The same with texel offsets, of a 2D and of a 2D array's second layer
 * (_cmpL2A): Direct3D 12's own comparison with the offset at the level */
static void test_compare_offsets(d3d12_device *d, const d3d12_shader *vs, d3d12_binds *b, d3d12_texture *rt,
      d3d12_texture *tex2d, D3D12_CPU_DESCRIPTOR_HANDLE plain, D3D12_CPU_DESCRIPTOR_HANDLE smp, d3d12_readback_pool *pool)
{
   static const int offs[3][2] = { { 0, 0 }, { 1, -2 }, { -3, 2 } };
   static const float uvs[2][2] = { { 5.f / 32.f, 9.f / 32.f }, { -3.f / 32.f, 30.f / 32.f } };
   static const float lods[4] = { 0.f, 0.6f, 1.5f, 2.25f };
   static const unsigned funcs[2] = { 1, 6 };
   static const unsigned clamps[3] = { 0, 2, 6 };
   char src[8192];
   size_t n;
   d3d12_shader_scratch sc;
   d3d12_shader ps[2], ref[2][3];
   ID3D12PipelineState *pso[2] = { NULL, NULL }, *pso_ref[2][3];
   d3d12_pipeline_state st;
   d3d12_texture arr;
   d3d12_texture *texs[2];
   D3D12_CPU_DESCRIPTOR_HANDLE all[2], level[2][CMP_LEVELS];
   char err[512];
   float texels[CMP_SIZE * CMP_SIZE];
   unsigned kind, oi, l, x, y, z, fi, mf, ci, ui, li, checked = 0, off = 0;
   int made = 1;
   memset(ps, 0, sizeof(ps));
   memset(ref, 0, sizeof(ref));
   memset(pso_ref, 0, sizeof(pso_ref));
   memset(&sc, 0, sizeof(sc));
   d3d12_pipeline_state_init(&st);
   st.targets[0] = DXGI_FORMAT_R32_FLOAT;
   err[0] = '\0';
   for (kind = 0; kind < 2 && made; kind++)
   {
      n = (size_t)sprintf(src, "#version 450\nlayout(binding = 1) uniform %s t_cmp;\n"
            "layout(binding = 0, std140) uniform V { vec4 p; uvec4 q; };\nlayout(location = 0) out vec4 o;\n",
            kind ? "sampler2DArray" : "sampler2D");
      n += d3d_uniform_compare_level_source(src + n, sizeof(src) - n - 160, kind ? D3D_COMPARE_LEVEL_2D_ARRAY : D3D_COMPARE_LEVEL_2D);
      n += (size_t)sprintf(src + n, kind
            ? "void main()\n{\n   o = vec4(_cmpL2A(t_cmp, vec4(p.xy, 1.0, p.z), p.w, ivec2(q.yz), q.x));\n}\n"
            : "void main()\n{\n   o = vec4(_cmpL2(t_cmp, p.xyz, p.w, ivec2(q.yz), q.x));\n}\n");
      made = d3d12_shader_make(&ps[kind], D3D12_STAGE_PIXEL, src, n, &sc, err, sizeof(err));
      if (made)
         pso[kind] = d3d12_pipeline_make(d, &st, vs, NULL, &ps[kind], NULL);
      for (oi = 0; oi < 3 && made; oi++)
      {
         n = (size_t)sprintf(src, "#version 450\nlayout(binding = 1) uniform %s t;\n"
               "layout(binding = 0, std140) uniform V { vec4 p; uvec4 q; };\nlayout(location = 0) out vec4 o;\n"
               "void main()\n{\n   o = vec4(%s, ivec2(%d, %d)));\n}\n",
               kind ? "sampler2DArrayShadow" : "sampler2DShadow",
               kind ? "textureOffset(t, vec4(p.xy, 1.0, p.z)" : "textureLodOffset(t, p.xyz, 0.0", offs[oi][0], offs[oi][1]);
         made = d3d12_shader_make(&ref[kind][oi], D3D12_STAGE_PIXEL, src, n, &sc, err, sizeof(err));
         if (made)
            pso_ref[kind][oi] = d3d12_pipeline_make(d, &st, vs, NULL, &ref[kind][oi], NULL);
      }
   }
   d3d12_shader_scratch_free(&sc);
   if (!made)
   {
      printf("FAIL: compared offsets: rslc: %s\n", err);
      s_fails++;
      return;
   }
   BCHECK(d3d12_texture_make(d, &arr, D3D12_DIM_2D_ARRAY, DXGI_FORMAT_R32_FLOAT, CMP_SIZE, CMP_SIZE, 2, CMP_LEVELS, 0));
   for (l = 0; l < CMP_LEVELS; l++)
   {
      const unsigned size = CMP_SIZE >> l;
      for (z = 0; z < 2; z++)
      {
         for (y = 0; y < size; y++)
            for (x = 0; x < size; x++)
               texels[y * size + x] = (float)((x * 3 + y * 7 + l * 5 + z * 11) % 16) / 16.f + 1.f / 32.f;
         BCHECK(d3d12_texture_upload(d, &arr, l, z, texels, size * 4, size * size * 4));
      }
   }
   texs[0] = tex2d;
   texs[1] = &arr;
   all[0] = d3d12_texture_srv(d, tex2d, 0, 0, 0, 1, false);
   all[1] = d3d12_texture_srv(d, &arr, 0, 0, 0, 2, false);
   for (l = 0; l < CMP_LEVELS; l++)
   {
      level[0][l] = d3d12_texture_srv(d, tex2d, l, 1, 0, 1, false);
      level[1][l] = d3d12_texture_srv(d, &arr, l, 1, 0, 2, false);
   }
   for (kind = 0; kind < 2; kind++)
      for (oi = 0; oi < 3; oi++)
         for (fi = 0; fi < 2; fi++)
            for (mf = 0; mf < 3; mf++)
               for (ci = 0; ci < 3; ci++)
                  for (ui = 0; ui < 2; ui++)
                     for (li = 0; li < 4; li++)
                     {
                        const unsigned mag_lin = (fi + ui + oi) & 1u, min_lin = mag_lin ^ 1u, white = ci == 2;
                        const uint32_t word0 = clamps[ci] | (clamps[ci] << 3) | (mag_lin << 9) | (min_lin << 12) | (mf << 17)
                              | ((white ? 2u : 0u) << 22) | (funcs[fi] << 26);
                        const uint32_t w = d3d_uniform_swizzle(0, 0, 0, 1, word0);
                        unsigned d0, d1;
                        float frac, want, got, p[4];
                        int minifies;
                        if (!pso[kind] || !pso_ref[kind][oi])
                        {
                           BCHECK(0);
                           continue;
                        }
                        cmp_levels(mf, lods[li], &d0, &d1, &frac, &minifies);
                        cmp_sampler(d, smp, funcs[fi], (int)(minifies ? min_lin : mag_lin), clamps[ci], (int)white);
                        p[0] = uvs[ui][0];
                        p[1] = uvs[ui][1];
                        p[2] = 0.5f;
                        p[3] = lods[li];
                        want = cmp_draw(b, pso_ref[kind][oi], rt, texs[kind], level[kind][d0], smp, pool, p, 0, 0, 0);
                        if (d1 != d0)
                           want = want * (1.f - frac) + cmp_draw(b, pso_ref[kind][oi], rt, texs[kind], level[kind][d1], smp, pool, p, 0, 0, 0) * frac;
                        got = cmp_draw(b, pso[kind], rt, texs[kind], all[kind], plain, pool, p, w, offs[oi][0], offs[oi][1]);
                        checked++;
                        if (fabs(got - want) > 1.f / 128.f && off++ < 8)
                           printf("d3d12: compared offset: %s offset %u func %u mip %u clamp %u uv %u lod %g: %g, not %g\n",
                                 kind ? "array" : "2D", oi, funcs[fi], mf, clamps[ci], ui, lods[li], got, want);
                     }
   BCHECK(off == 0);
   printf("d3d12: %u compared lookups with offsets made of fetches, of a 2D and an array, %u differing\n", checked, off);
   d3d12_device_wait(s_d, d3d12_device_submit(s_d));
   d3d12_texture_free(d, &arr);
   for (kind = 0; kind < 2; kind++)
   {
      if (pso[kind])
         ID3D12PipelineState_Release(pso[kind]);
      d3d12_shader_free(&ps[kind]);
      for (oi = 0; oi < 3; oi++)
      {
         if (pso_ref[kind][oi])
            ID3D12PipelineState_Release(pso_ref[kind][oi]);
         d3d12_shader_free(&ref[kind][oi]);
      }
   }
}

static void test_compare_levels(d3d12_device *d, const d3d12_shader *vs)
{
   static const float uvs[3][2] = { { 5.f / 32.f, 9.f / 32.f }, { -3.f / 32.f, 30.f / 32.f }, { 35.f / 32.f, 13.f / 32.f } };
   static const float lods[8] = { -1.f, 0.f, 0.4f, 0.6f, 1.f, 1.5f, 2.25f, 9.f };
   static const unsigned funcs[4] = { 1, 3, 6, 5 }; /* LESS, LEQUAL, GEQUAL, NOTEQUAL */
   static const unsigned clamps[5] = { 0, 1, 2, 3, 6 };
   char src[8192];
   size_t n;
   d3d12_shader_scratch sc;
   d3d12_shader ps, ref;
   d3d12_pipeline_state st;
   ID3D12PipelineState *pso = NULL, *pso_ref = NULL;
   d3d12_texture tex, rt;
   d3d12_readback_pool pool;
   d3d12_binds b;
   D3D12_CPU_DESCRIPTOR_HANDLE all, level[CMP_LEVELS], plain, smp;
   uint32_t plain_slot, smp_slot;
   D3D12_SAMPLER_DESC pd;
   char err[512];
   float texels[CMP_SIZE * CMP_SIZE];
   unsigned l, x, y, fi, mf, ci, ui, li, checked = 0, off = 0;
   memcpy(src, s_ps_cmp, sizeof(s_ps_cmp) - 1);
   n = sizeof(s_ps_cmp) - 1;
   n += d3d_uniform_compare_level_source(src + n, sizeof(src) - n - sizeof(s_ps_cmp_main), D3D_COMPARE_LEVEL_2D);
   memcpy(src + n, s_ps_cmp_main, sizeof(s_ps_cmp_main) - 1);
   n += sizeof(s_ps_cmp_main) - 1;
   memset(&sc, 0, sizeof(sc));
   err[0] = '\0';
   if (!d3d12_shader_make(&ps, D3D12_STAGE_PIXEL, src, n, &sc, err, sizeof(err))
         || !d3d12_shader_make(&ref, D3D12_STAGE_PIXEL, s_ps_cmp_ref, sizeof(s_ps_cmp_ref) - 1, &sc, err, sizeof(err)))
   {
      printf("FAIL: compared levels: rslc: %s\n", err);
      d3d12_shader_scratch_free(&sc);
      s_fails++;
      return;
   }
   d3d12_shader_scratch_free(&sc);
   d3d12_pipeline_state_init(&st);
   st.targets[0] = DXGI_FORMAT_R32_FLOAT;
   pso = d3d12_pipeline_make(d, &st, vs, NULL, &ps, NULL);
   pso_ref = d3d12_pipeline_make(d, &st, vs, NULL, &ref, NULL);
   BCHECK(pso && pso_ref);
   d3d12_readback_pool_init(&pool);
   d3d12_bind_init(&b, d);
   BCHECK(d3d12_texture_make(d, &tex, D3D12_DIM_2D, DXGI_FORMAT_R32_FLOAT, CMP_SIZE, CMP_SIZE, 1, CMP_LEVELS, 0));
   BCHECK(d3d12_texture_make(d, &rt, D3D12_DIM_2D, DXGI_FORMAT_R32_FLOAT, 1, 1, 1, 1, D3D12_TEXTURE_TARGET));
   for (l = 0; l < CMP_LEVELS; l++)
   {
      const unsigned size = CMP_SIZE >> l;
      for (y = 0; y < size; y++)
         for (x = 0; x < size; x++)
            texels[y * size + x] = (float)((x * 5 + y * 3 + l * 7) % 16) / 16.f + 1.f / 32.f;
      BCHECK(d3d12_texture_upload(d, &tex, l, 0, texels, size * 4, size * size * 4));
   }
   all = d3d12_texture_srv(d, &tex, 0, 0, 0, 1, false);
   for (l = 0; l < CMP_LEVELS; l++)
      level[l] = d3d12_texture_srv(d, &tex, l, 1, 0, 1, false);
   memset(&pd, 0, sizeof(pd));
   pd.Filter = D3D12_FILTER_MIN_MAG_MIP_POINT;
   pd.AddressU = pd.AddressV = pd.AddressW = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
   pd.MaxLOD = D3D12_FLOAT32_MAX;
   plain_slot = d3d12_slot_alloc(d, D3D12_HEAP_SAMPLERS);
   smp_slot = d3d12_slot_alloc(d, D3D12_HEAP_SAMPLERS);
   plain = d3d12_slot_cpu(d, D3D12_HEAP_SAMPLERS, plain_slot);
   smp = d3d12_slot_cpu(d, D3D12_HEAP_SAMPLERS, smp_slot);
   ID3D12Device_CreateSampler(d3d12_device_get(d), &pd, plain);
   for (fi = 0; fi < 4 && pso && pso_ref; fi++)
      for (mf = 0; mf < 3; mf++)
         for (ci = 0; ci < 5; ci++)
            for (ui = 0; ui < 3; ui++)
               for (li = 0; li < 8; li++)
               {
                  /* magnifying point sampled and minifying linear, or the other way */
                  const unsigned mag_lin = (fi + ui) & 1u, min_lin = mag_lin ^ 1u, white = (fi & 1u);
                  const uint32_t word0 = clamps[ci] | (clamps[ci] << 3) | (mag_lin << 9) | (min_lin << 12) | (mf << 17)
                        | ((white ? 2u : 0u) << 22) | (funcs[fi] << 26);
                  const uint32_t w = d3d_uniform_swizzle(0, 0, 0, 1, word0);
                  const float lod = lods[li];
                  float lv, frac = 0.f, want, got, p[4];
                  unsigned d0, d1;
                  /* the level as Vulkan picks it: mip filter NONE as Cemu
                   * makes it (its range 0 to 0.25) */
                  lv = mf == 0 ? (lod < 0.f ? 0.f : lod > 0.25f ? 0.25f : lod) : (lod < 0.f ? 0.f : lod);
                  if (mf == 0)
                     d0 = d1 = 0;
                  else if (mf == 1)
                  {
                     d0 = lv <= 0.5f ? 0u : (unsigned)ceil(lv + 0.5f) - 1u;
                     if (d0 > CMP_LEVELS - 1)
                        d0 = CMP_LEVELS - 1;
                     d1 = d0;
                  }
                  else
                  {
                     d0 = (unsigned)floor(lv);
                     if (d0 >= CMP_LEVELS - 1)
                        d0 = d1 = CMP_LEVELS - 1;
                     else
                     {
                        d1 = d0 + 1;
                        frac = lv - (float)d0;
                     }
                  }
                  cmp_sampler(d, smp, funcs[fi], (int)(lv > 0.f ? min_lin : mag_lin), clamps[ci], (int)white);
                  p[0] = uvs[ui][0];
                  p[1] = uvs[ui][1];
                  p[2] = 0.5f;
                  p[3] = lod;
                  want = cmp_draw(&b, pso_ref, &rt, &tex, level[d0], smp, &pool, p, 0, 0, 0);
                  if (d1 != d0)
                     want = want * (1.f - frac) + cmp_draw(&b, pso_ref, &rt, &tex, level[d1], smp, &pool, p, 0, 0, 0) * frac;
                  got = cmp_draw(&b, pso, &rt, &tex, all, plain, &pool, p, w, 0, 0);
                  checked++;
                  if (fabs(got - want) > 1.f / 128.f && off++ < 8)
                     printf("d3d12: compared level: func %u mip %u clamp %u uv %u lod %g: %g, not %g\n",
                           funcs[fi], mf, clamps[ci], ui, lod, got, want);
               }
   BCHECK(off == 0);
   printf("d3d12: %u compared lookups at a level made of fetches, %u differing from Direct3D 12's at the level\n", checked, off);
   if (pso && pso_ref)
      test_compare_offsets(d, vs, &b, &rt, &tex, plain, smp, &pool);
   d3d12_device_wait(s_d, d3d12_device_submit(s_d));
   d3d12_slot_free(d, D3D12_HEAP_SAMPLERS, plain_slot);
   d3d12_slot_free(d, D3D12_HEAP_SAMPLERS, smp_slot);
   d3d12_texture_free(d, &tex);
   d3d12_texture_free(d, &rt);
   d3d12_readback_pool_free(d, &pool);
   if (pso)
      ID3D12PipelineState_Release(pso);
   if (pso_ref)
      ID3D12PipelineState_Release(pso_ref);
   d3d12_shader_free(&ps);
   d3d12_shader_free(&ref);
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
      test_compare_levels(d, &vs);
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
