/* What the Direct3D 11 renderer binds (d3d11_bind.c), against the context's
 * own account of what it has: random changes to everything a draw binds -
 * shaders, input layout and topology, vertex and index buffers, constants
 * at offsets, textures, samplers, targets, viewport and scissor, states,
 * streamout - each flushed and the context read back (its Get calls). A
 * texture that is a target of the draw must be read as none, as the
 * runtime has it; now and then something else has the context in between
 * (junk bound, the epoch moved) and everything must be bound again; a
 * flush with nothing changed makes no call.
 * C89. */

#define COBJMACROS
#include <windows.h>
#include <d3d11.h>
#include <d3d11_1.h>
#include <stdio.h>
#include <string.h>

#include "Cafe/HW/Latte/Renderer/D3D11/d3d11_bind.h"

static int s_fails;
#define RELEASE(p) do { if (p) IUnknown_Release((IUnknown *)(p)); } while (0)
#define BCHECK(x) do { if (!(x)) { printf("%s:%d: CHECK(%s)\n", __FILE__, __LINE__, #x); s_fails++; } } while (0)

static uint32_t s_seed = 777;
static unsigned rnd(unsigned n)
{
   s_seed = s_seed * 1664525u + 1013904223u;
   return (s_seed >> 8) % n;
}

#define TEXTURES 6
#define DEPTHS 2
#define BUFFERS 4

static d3d11_device *s_d;
static ID3D11Device *s_dev;
static d3d11_shader s_vs[3], s_gs[2], s_ps[3];
static ID3D11InputLayout *s_layout[2];
static ID3D11Buffer *s_buf[BUFFERS], *s_cb[BUFFERS], *s_so[2], *s_sto[2];
static ID3D11UnorderedAccessView *s_uav[2];
static d3d11_texture s_tex[TEXTURES], s_depth[DEPTHS];
static ID3D11SamplerState *s_smp[3];
static ID3D11BlendState *s_blend[2];
static ID3D11DepthStencilState *s_ds[2];
static ID3D11RasterizerState *s_rs[2];

static const char s_vs_src[] =
   "#version 450\n"
   "layout(location = 0) in vec4 a;\n"
   "layout(location = 1) in vec4 b;\n"
   "void main() { gl_Position = a + b; }\n";
static const char s_vs_src2[] =
   "#version 450\n"
   "void main() { gl_Position = vec4(float(gl_VertexIndex)); }\n";
static const char s_gs_src[] =
   "#version 450\n"
   "layout(triangles) in;\n"
   "layout(triangle_strip, max_vertices = 3) out;\n"
   "void main() { for (int i = 0; i < 3; i++) { gl_Position = gl_in[i].gl_Position; EmitVertex(); } EndPrimitive(); }\n";
static const char s_ps_src[] =
   "#version 450\n"
   "layout(location = 0) out vec4 o;\n"
   "void main() { o = vec4(1.0); }\n";
static const char s_ps_src2[] =
   "#version 450\n"
   "layout(location = 0) out vec4 o;\n"
   "void main() { o = vec4(0.5); }\n";

static bool make_objects(void)
{
   char err[256];
   D3D11_INPUT_ELEMENT_DESC el[2];
   D3D11_BUFFER_DESC bd;
   D3D11_SAMPLER_DESC sd;
   D3D11_BLEND_DESC bl;
   D3D11_DEPTH_STENCIL_DESC dd;
   D3D11_RASTERIZER_DESC rd;
   unsigned i;
   if (!d3d11_shader_make(s_d, &s_vs[0], D3D11_STAGE_VERTEX, false, s_vs_src, sizeof(s_vs_src) - 1, err, sizeof(err))
         || !d3d11_shader_make(s_d, &s_vs[1], D3D11_STAGE_VERTEX, false, s_vs_src2, sizeof(s_vs_src2) - 1, err, sizeof(err))
         || !d3d11_shader_make(s_d, &s_vs[2], D3D11_STAGE_VERTEX, true, s_vs_src, sizeof(s_vs_src) - 1, err, sizeof(err))
         || !d3d11_shader_make(s_d, &s_gs[0], D3D11_STAGE_GEOMETRY, false, s_gs_src, sizeof(s_gs_src) - 1, err, sizeof(err))
         || !d3d11_shader_make(s_d, &s_gs[1], D3D11_STAGE_GEOMETRY, true, s_gs_src, sizeof(s_gs_src) - 1, err, sizeof(err))
         || !d3d11_shader_make(s_d, &s_ps[0], D3D11_STAGE_PIXEL, false, s_ps_src, sizeof(s_ps_src) - 1, err, sizeof(err))
         || !d3d11_shader_make(s_d, &s_ps[1], D3D11_STAGE_PIXEL, false, s_ps_src2, sizeof(s_ps_src2) - 1, err, sizeof(err))
         || !d3d11_shader_make(s_d, &s_ps[2], D3D11_STAGE_PIXEL, true, s_ps_src, sizeof(s_ps_src) - 1, err, sizeof(err)))
   {
      printf("FAIL: rslc: %s\n", err);
      return false;
   }
   memset(el, 0, sizeof(el));
   el[0].SemanticName = el[1].SemanticName = "TEXCOORD";
   el[1].SemanticIndex = 1;
   el[0].Format = DXGI_FORMAT_R32G32B32A32_FLOAT;
   el[1].Format = DXGI_FORMAT_R8G8B8A8_UNORM;
   el[1].AlignedByteOffset = 16;
   s_layout[0] = d3d11_input_layout(s_d, &s_vs[0], el, 2);
   el[1].InputSlot = 1;
   el[1].AlignedByteOffset = 0;
   s_layout[1] = d3d11_input_layout(s_d, &s_vs[0], el, 2);
   memset(&bd, 0, sizeof(bd));
   bd.ByteWidth = 4096;
   bd.Usage = D3D11_USAGE_DEFAULT;
   for (i = 0; i < BUFFERS; i++)
   {
      bd.BindFlags = D3D11_BIND_VERTEX_BUFFER | D3D11_BIND_INDEX_BUFFER;
      ID3D11Device_CreateBuffer(s_dev, &bd, NULL, &s_buf[i]);
      bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
      ID3D11Device_CreateBuffer(s_dev, &bd, NULL, &s_cb[i]);
   }
   bd.BindFlags = D3D11_BIND_STREAM_OUTPUT;
   ID3D11Device_CreateBuffer(s_dev, &bd, NULL, &s_so[0]);
   ID3D11Device_CreateBuffer(s_dev, &bd, NULL, &s_so[1]);
   /* storage buffers a vertex stage writes (streamout as the renderer does it) */
   {
      D3D11_BUFFER_DESC sb;
      D3D11_UNORDERED_ACCESS_VIEW_DESC ud;
      memset(&sb, 0, sizeof(sb));
      sb.ByteWidth = 1024;
      sb.Usage = D3D11_USAGE_DEFAULT;
      sb.BindFlags = D3D11_BIND_UNORDERED_ACCESS;
      sb.MiscFlags = D3D11_RESOURCE_MISC_BUFFER_ALLOW_RAW_VIEWS;
      memset(&ud, 0, sizeof(ud));
      ud.Format = DXGI_FORMAT_R32_TYPELESS;
      ud.ViewDimension = D3D11_UAV_DIMENSION_BUFFER;
      ud.Buffer.NumElements = 256;
      ud.Buffer.Flags = D3D11_BUFFER_UAV_FLAG_RAW;
      for (i = 0; i < 2; i++)
      {
         s_sto[i] = NULL;
         s_uav[i] = NULL;
         if (FAILED(ID3D11Device_CreateBuffer(s_dev, &sb, NULL, &s_sto[i]))
               || FAILED(ID3D11Device_CreateUnorderedAccessView(s_dev, (ID3D11Resource *)s_sto[i], &ud, &s_uav[i])))
            return false;
      }
   }
   for (i = 0; i < TEXTURES; i++)
      d3d11_texture_make(s_d, &s_tex[i], D3D11_DIM_2D, DXGI_FORMAT_R8G8B8A8_UNORM, 4, 4, 1, 1, 1);
   for (i = 0; i < DEPTHS; i++)
      d3d11_texture_make(s_d, &s_depth[i], D3D11_DIM_2D, DXGI_FORMAT_R32_TYPELESS, 4, 4, 1, 1, 1);
   memset(&sd, 0, sizeof(sd));
   sd.AddressU = sd.AddressV = sd.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
   sd.ComparisonFunc = D3D11_COMPARISON_NEVER;
   sd.MaxLOD = 8.0f;
   for (i = 0; i < 3; i++)
   {
      sd.Filter = i == 0 ? D3D11_FILTER_MIN_MAG_MIP_POINT : i == 1 ? D3D11_FILTER_MIN_MAG_MIP_LINEAR : D3D11_FILTER_ANISOTROPIC;
      sd.MaxAnisotropy = 4;
      s_smp[i] = d3d11_sampler(s_d, &sd);
   }
   memset(&bl, 0, sizeof(bl));
   for (i = 0; i < 8; i++)
   {
      bl.RenderTarget[i].SrcBlend = bl.RenderTarget[i].SrcBlendAlpha = D3D11_BLEND_ONE;
      bl.RenderTarget[i].DestBlend = bl.RenderTarget[i].DestBlendAlpha = D3D11_BLEND_ZERO;
      bl.RenderTarget[i].BlendOp = bl.RenderTarget[i].BlendOpAlpha = D3D11_BLEND_OP_ADD;
      bl.RenderTarget[i].RenderTargetWriteMask = 0xF;
   }
   s_blend[0] = d3d11_blend(s_d, &bl);
   bl.RenderTarget[0].RenderTargetWriteMask = 0x3;
   s_blend[1] = d3d11_blend(s_d, &bl);
   memset(&dd, 0, sizeof(dd));
   dd.DepthFunc = D3D11_COMPARISON_LESS;
   dd.FrontFace.StencilFailOp = dd.FrontFace.StencilDepthFailOp = dd.FrontFace.StencilPassOp = D3D11_STENCIL_OP_KEEP;
   dd.FrontFace.StencilFunc = D3D11_COMPARISON_ALWAYS;
   dd.BackFace = dd.FrontFace;
   s_ds[0] = d3d11_depth(s_d, &dd);
   dd.DepthEnable = TRUE;
   dd.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ALL;
   s_ds[1] = d3d11_depth(s_d, &dd);
   memset(&rd, 0, sizeof(rd));
   rd.FillMode = D3D11_FILL_SOLID;
   rd.CullMode = D3D11_CULL_NONE;
   s_rs[0] = d3d11_raster(s_d, &rd);
   rd.CullMode = D3D11_CULL_BACK;
   rd.ScissorEnable = TRUE;
   s_rs[1] = d3d11_raster(s_d, &rd);
   return s_layout[0] && s_layout[1] && s_smp[2] && s_blend[1] && s_ds[1] && s_rs[1];
}

static void free_objects(void)
{
   unsigned i;
   for (i = 0; i < 3; i++)
   {
      d3d11_shader_free(&s_vs[i]);
      d3d11_shader_free(&s_ps[i]);
   }
   d3d11_shader_free(&s_gs[0]);
   d3d11_shader_free(&s_gs[1]);
   for (i = 0; i < BUFFERS; i++)
   {
      ID3D11Buffer_Release(s_buf[i]);
      ID3D11Buffer_Release(s_cb[i]);
   }
   ID3D11Buffer_Release(s_so[0]);
   ID3D11Buffer_Release(s_so[1]);
   for (i = 0; i < 2; i++)
   {
      RELEASE(s_uav[i]);
      RELEASE(s_sto[i]);
   }
   for (i = 0; i < TEXTURES; i++)
      d3d11_texture_free(&s_tex[i]);
   for (i = 0; i < DEPTHS; i++)
      d3d11_texture_free(&s_depth[i]);
}

/* ---- random changes ---- */

static enum d3d11_stage rnd_stage(void) { return (enum d3d11_stage)rnd(3); }

static void change(d3d11_binds *b)
{
   const unsigned what = rnd(14);
   const enum d3d11_stage st = rnd_stage();
   switch (what)
   {
      case 0:
      {
         const d3d11_shader *pick = st == D3D11_STAGE_VERTEX ? &s_vs[rnd(3)] : st == D3D11_STAGE_GEOMETRY ? &s_gs[rnd(2)] : &s_ps[rnd(3)];
         d3d11_bind_shader(b, st, rnd(5) ? pick->shader : NULL);
         break;
      }
      case 1:
         d3d11_bind_input(b, rnd(4) ? s_layout[rnd(2)] : NULL,
               rnd(2) ? D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST : D3D11_PRIMITIVE_TOPOLOGY_LINESTRIP);
         break;
      case 2:
         d3d11_bind_vertex_buffer(b, rnd(D3D11_BIND_VBS), rnd(4) ? s_buf[rnd(BUFFERS)] : NULL, 4 * (1 + rnd(8)), 16 * rnd(8));
         break;
      case 3:
         d3d11_bind_index_buffer(b, rnd(4) ? s_buf[rnd(BUFFERS)] : NULL,
               rnd(2) ? DXGI_FORMAT_R16_UINT : DXGI_FORMAT_R32_UINT, 4 * rnd(64));
         break;
      case 4:
         d3d11_bind_constants(b, st, rnd(D3D11_BIND_CBS), rnd(4) ? s_cb[rnd(BUFFERS)] : NULL, 16 * rnd(8), 16 * (1 + rnd(8)));
         break;
      case 5:
      {
         const unsigned t = rnd(TEXTURES + DEPTHS);
         d3d11_texture *tex = t < TEXTURES ? &s_tex[t] : &s_depth[t - TEXTURES];
         const unsigned slot = rnd(D3D11_BIND_SRVS);
         if (rnd(5))
            d3d11_bind_texture(b, st, slot, d3d11_texture_srv(s_d, tex, 0, 0, 0, 1, false), tex->resource);
         else
            d3d11_bind_texture(b, st, slot, NULL, NULL);
         break;
      }
      case 6:
         d3d11_bind_sampler(b, st, rnd(D3D11_BIND_SAMPLERS), rnd(4) ? s_smp[rnd(3)] : NULL);
         break;
      case 7:
      {
         /* a target: one of the textures, maybe one being read */
         /* (never one bound at another slot: Direct3D refuses that, and
          * the renderer does not ask for it) */
         const unsigned slot = rnd(3);
         d3d11_texture *tex = &s_tex[rnd(TEXTURES)];
         unsigned other;
         bool taken = false;
         for (other = 0; other < D3D11_BIND_RTVS; other++)
            taken |= other != slot && b->want.rt_resource[other] == tex->resource;
         if (rnd(3) && !taken)
            d3d11_bind_target(b, slot, d3d11_texture_rtv(s_d, tex, 0, 0, 1), tex->resource);
         else
            d3d11_bind_target(b, slot, NULL, NULL);
         break;
      }
      case 8:
         if (rnd(2))
         {
            d3d11_texture *tex = &s_depth[rnd(DEPTHS)];
            d3d11_bind_depth_target(b, d3d11_texture_dsv(s_d, tex, 0, 0, 1), tex->resource);
         }
         else
            d3d11_bind_depth_target(b, NULL, NULL);
         break;
      case 9:
      {
         D3D11_VIEWPORT vp;
         D3D11_RECT sc;
         vp.TopLeftX = (float)rnd(4);
         vp.TopLeftY = (float)rnd(4);
         vp.Width = (float)(1 + rnd(4));
         vp.Height = (float)(1 + rnd(4));
         vp.MinDepth = 0.0f;
         vp.MaxDepth = rnd(2) ? 1.0f : 0.5f;
         sc.left = (LONG)rnd(4);
         sc.top = (LONG)rnd(4);
         sc.right = sc.left + 1 + (LONG)rnd(4);
         sc.bottom = sc.top + 1 + (LONG)rnd(4);
         d3d11_bind_viewport(b, &vp, &sc);
         break;
      }
      case 10:
      {
         float f[4];
         f[0] = (float)rnd(3);
         f[1] = f[2] = f[3] = 0.25f;
         d3d11_bind_states(b, s_blend[rnd(2)], f, s_ds[rnd(2)], rnd(3), s_rs[rnd(2)]);
         break;
      }
      case 11:
      {
         UINT offsets[2];
         offsets[0] = 0;
         offsets[1] = 64;
         d3d11_bind_streamout(b, rnd(3), s_so, offsets);
         break;
      }
      case 12:
         /* past the targets mostly; now and then among them, which drops
          * those from its slot on */
         d3d11_bind_storage(b, rnd(4) ? 8 + rnd(16) : rnd(8), rnd(3) ? s_uav[rnd(2)] : NULL);
         break;
      default:
         if (!rnd(40))
            d3d11_bind_reset(b);
         break;
   }
}

/* Something else had the context: junk bound everywhere */
static void scribble(d3d11_binds *b)
{
   ID3D11DeviceContext1 *c = d3d11_device_context(s_d);
   ID3D11ShaderResourceView *v = d3d11_texture_srv(s_d, &s_tex[0], 0, 0, 0, 1, false);
   ID3D11RenderTargetView *r = d3d11_texture_rtv(s_d, &s_tex[1], 0, 0, 1);
   D3D11_VIEWPORT vp;
   UINT stride = 8, offset = 4;
   memset(&vp, 0, sizeof(vp));
   vp.Width = vp.Height = 3.0f;
   vp.MaxDepth = 1.0f;
   ID3D11DeviceContext1_VSSetShader(c, (ID3D11VertexShader *)s_vs[1].shader, NULL, 0);
   ID3D11DeviceContext1_PSSetShader(c, (ID3D11PixelShader *)s_ps[1].shader, NULL, 0);
   ID3D11DeviceContext1_GSSetShader(c, NULL, NULL, 0);
   ID3D11DeviceContext1_IASetInputLayout(c, s_layout[1]);
   ID3D11DeviceContext1_IASetPrimitiveTopology(c, D3D11_PRIMITIVE_TOPOLOGY_POINTLIST);
   ID3D11DeviceContext1_IASetVertexBuffers(c, 3, 1, &s_buf[3], &stride, &offset);
   ID3D11DeviceContext1_PSSetShaderResources(c, 5, 1, &v);
   ID3D11DeviceContext1_VSSetSamplers(c, 2, 1, &s_smp[1]);
   ID3D11DeviceContext1_OMSetRenderTargets(c, 1, &r, NULL);
   ID3D11DeviceContext1_RSSetViewports(c, 1, &vp);
   ID3D11DeviceContext1_RSSetState(c, s_rs[1]);
   ID3D11DeviceContext1_OMSetDepthStencilState(c, s_ds[1], 7);
   d3d11_device_forget_bindings(s_d);
   (void)b;
}

/* ---- the context read back ---- */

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


static unsigned verify(const d3d11_binds *b)
{
   ID3D11DeviceContext1 *c = d3d11_device_context(s_d);
   const d3d11_bind_side *w = &b->want;
   unsigned bad = 0, st, i;
   {
      ID3D11VertexShader *vs = NULL;
      ID3D11GeometryShader *gs = NULL;
      ID3D11PixelShader *ps = NULL;
      ID3D11DeviceContext1_VSGetShader(c, &vs, NULL, NULL);
      ID3D11DeviceContext1_GSGetShader(c, &gs, NULL, NULL);
      ID3D11DeviceContext1_PSGetShader(c, &ps, NULL, NULL);
      bad += (ID3D11DeviceChild *)vs != w->shader[D3D11_STAGE_VERTEX];
      bad += (ID3D11DeviceChild *)gs != w->shader[D3D11_STAGE_GEOMETRY];
      bad += (ID3D11DeviceChild *)ps != w->shader[D3D11_STAGE_PIXEL];
      RELEASE(vs);
      RELEASE(gs);
      RELEASE(ps);
   }
   {
      ID3D11InputLayout *l = NULL;
      D3D11_PRIMITIVE_TOPOLOGY t;
      ID3D11Buffer *vb[D3D11_BIND_VBS], *ib = NULL;
      UINT strides[D3D11_BIND_VBS], offsets[D3D11_BIND_VBS], iboff = 0;
      DXGI_FORMAT ibf;
      ID3D11DeviceContext1_IAGetInputLayout(c, &l);
      ID3D11DeviceContext1_IAGetPrimitiveTopology(c, &t);
      bad += l != w->layout;
      bad += t != w->topology;
      RELEASE(l);
      ID3D11DeviceContext1_IAGetVertexBuffers(c, 0, D3D11_BIND_VBS, vb, strides, offsets);
      for (i = 0; i < D3D11_BIND_VBS; i++)
      {
         bad += vb[i] != w->vb[i] || (vb[i] && (strides[i] != w->vb_stride[i] || offsets[i] != w->vb_offset[i]));
         RELEASE(vb[i]);
      }
      ID3D11DeviceContext1_IAGetIndexBuffer(c, &ib, &ibf, &iboff);
      bad += ib != w->ib || (ib && (ibf != w->ib_format || iboff != w->ib_offset));
      RELEASE(ib);
   }
   {
      ID3D11RenderTargetView *rtv[D3D11_BIND_RTVS];
      ID3D11DepthStencilView *dsv = NULL;
      ID3D11UnorderedAccessView *uav = NULL;
      ID3D11DeviceContext1_OMGetRenderTargets(c, D3D11_BIND_RTVS, rtv, &dsv);
      for (i = 0; i < D3D11_BIND_RTVS; i++)
      {
         bad += rtv[i] != (w->uav && i >= w->uav_slot ? NULL : w->rtv[i]);
         RELEASE(rtv[i]);
      }
      bad += dsv != w->dsv;
      RELEASE(dsv);
      if (w->uav)
      {
         ID3D11DeviceContext1_OMGetRenderTargetsAndUnorderedAccessViews(c, 0, NULL, NULL, w->uav_slot, 1, &uav);
         bad += uav != w->uav;
         RELEASE(uav);
      }
      else
      {
         /* none anywhere past the targets */
         ID3D11UnorderedAccessView *all[D3D11_1_UAV_SLOT_COUNT];
         ID3D11DeviceContext1_OMGetRenderTargetsAndUnorderedAccessViews(c, 0, NULL, NULL, 0, D3D11_1_UAV_SLOT_COUNT, all);
         for (i = 0; i < D3D11_1_UAV_SLOT_COUNT; i++)
         {
            bad += all[i] != NULL;
            RELEASE(all[i]);
         }
      }
   }
   for (st = 0; st < 3; st++)
   {
      ID3D11Buffer *cb[D3D11_BIND_CBS];
      UINT first[D3D11_BIND_CBS], num[D3D11_BIND_CBS];
      ID3D11ShaderResourceView *v[D3D11_BIND_SRVS];
      ID3D11SamplerState *s[D3D11_BIND_SAMPLERS];
      if (st == D3D11_STAGE_VERTEX)
      {
         ID3D11DeviceContext1_VSGetConstantBuffers1(c, 0, D3D11_BIND_CBS, cb, first, num);
         ID3D11DeviceContext1_VSGetShaderResources(c, 0, D3D11_BIND_SRVS, v);
         ID3D11DeviceContext1_VSGetSamplers(c, 0, D3D11_BIND_SAMPLERS, s);
      }
      else if (st == D3D11_STAGE_GEOMETRY)
      {
         ID3D11DeviceContext1_GSGetConstantBuffers1(c, 0, D3D11_BIND_CBS, cb, first, num);
         ID3D11DeviceContext1_GSGetShaderResources(c, 0, D3D11_BIND_SRVS, v);
         ID3D11DeviceContext1_GSGetSamplers(c, 0, D3D11_BIND_SAMPLERS, s);
      }
      else
      {
         ID3D11DeviceContext1_PSGetConstantBuffers1(c, 0, D3D11_BIND_CBS, cb, first, num);
         ID3D11DeviceContext1_PSGetShaderResources(c, 0, D3D11_BIND_SRVS, v);
         ID3D11DeviceContext1_PSGetSamplers(c, 0, D3D11_BIND_SAMPLERS, s);
      }
      for (i = 0; i < D3D11_BIND_CBS; i++)
      {
         bad += cb[i] != w->cb[st][i] || (cb[i] && (first[i] != w->cb_first[st][i] || num[i] != w->cb_num[st][i]));
         RELEASE(cb[i]);
      }
      for (i = 0; i < D3D11_BIND_SRVS; i++)
      {
         /* a target of the draw reads as none */
         ID3D11ShaderResourceView *want = is_target(w, w->srv[st][i].resource) ? NULL : w->srv[st][i].view;
         bad += v[i] != want;
         RELEASE(v[i]);
      }
      for (i = 0; i < D3D11_BIND_SAMPLERS; i++)
      {
         bad += s[i] != w->sampler[st][i];
         RELEASE(s[i]);
      }
   }
   {
      D3D11_VIEWPORT vp;
      D3D11_RECT sc;
      UINT n = 1, mask, ref;
      ID3D11RasterizerState *rs = NULL;
      ID3D11BlendState *bs = NULL;
      ID3D11DepthStencilState *ds = NULL;
      float f[4];
      ID3D11Buffer *so[D3D11_BIND_SO];
      memset(&vp, 0, sizeof(vp));
      memset(&sc, 0, sizeof(sc));
      ID3D11DeviceContext1_RSGetViewports(c, &n, &vp);
      bad += memcmp(&vp, &w->viewport, sizeof(vp)) != 0;
      n = 1;
      ID3D11DeviceContext1_RSGetScissorRects(c, &n, &sc);
      bad += memcmp(&sc, &w->scissor, sizeof(sc)) != 0;
      ID3D11DeviceContext1_RSGetState(c, &rs);
      bad += rs != w->raster;
      RELEASE(rs);
      ID3D11DeviceContext1_OMGetBlendState(c, &bs, f, &mask);
      bad += bs != w->blend || (bs && memcmp(f, w->blend_factor, sizeof(f)));
      RELEASE(bs);
      ID3D11DeviceContext1_OMGetDepthStencilState(c, &ds, &ref);
      bad += ds != w->depth || (ds && ref != w->stencil_ref);
      RELEASE(ds);
      ID3D11DeviceContext1_SOGetTargets(c, D3D11_BIND_SO, so);
      for (i = 0; i < D3D11_BIND_SO; i++)
      {
         bad += so[i] != b->so[i];
         RELEASE(so[i]);
      }
   }
   return bad;
}

int d3d11_bind_tests(ID3D11Device *dev, d3d11_device *d);
int d3d11_bind_tests(ID3D11Device *dev, d3d11_device *d)
{
   d3d11_binds b;
   unsigned i, bad = 0, scribbled = 0, rounds = 3000, idle_calls = 0;
   uint32_t calls_full;
   s_dev = dev;
   s_d = d;
   if (!make_objects())
   {
      s_fails++;
      return s_fails;
   }
   d3d11_bind_init(&b, d);
   /* the first flush binds everything, whatever was there */
   scribble(&b);
   d3d11_bind_flush(&b);
   calls_full = b.calls;
   bad += verify(&b);
   for (i = 0; i < rounds; i++)
   {
      unsigned k, n = 1 + rnd(6);
      uint32_t before;
      for (k = 0; k < n; k++)
         change(&b);
      if (!rnd(50))
      {
         scribble(&b);
         scribbled++;
      }
      d3d11_bind_flush(&b);
      bad += verify(&b);
      /* nothing changed: nothing to do */
      before = b.calls;
      d3d11_bind_flush(&b);
      idle_calls += b.calls - before;
   }
   printf("d3d11: %u rounds of binds, %u after something else had the context, %u calls a full bind, %u calls "
         "flushing nothing, %u bindings not as wanted\n", rounds, scribbled, (unsigned)calls_full, idle_calls, bad);
   BCHECK(bad == 0 && idle_calls == 0 && scribbled > 20);
   /* fewer calls than binding everything for every draw */
   BCHECK(b.calls < rounds * calls_full / 4);
   /* a texture read, then rendered to: the target bound, and the runtime's
    * unbinding of it where it was read followed rather than repeated */
   {
      uint32_t before;
      d3d11_bind_reset(&b);
      d3d11_bind_texture(&b, D3D11_STAGE_PIXEL, 3, d3d11_texture_srv(d, &s_tex[2], 0, 0, 0, 1, false), s_tex[2].resource);
      d3d11_bind_flush(&b);
      before = b.calls;
      d3d11_bind_target(&b, 0, d3d11_texture_rtv(d, &s_tex[2], 0, 0, 1), s_tex[2].resource);
      d3d11_bind_flush(&b);
      BCHECK(b.calls - before == 1 && verify(&b) == 0);
      /* no longer a target: read again */
      before = b.calls;
      d3d11_bind_target(&b, 0, NULL, NULL);
      d3d11_bind_flush(&b);
      BCHECK(b.calls - before == 2 && verify(&b) == 0);
   }
   d3d11_bind_reset(&b);
   d3d11_bind_flush(&b);
   free_objects();
   return s_fails;
}
