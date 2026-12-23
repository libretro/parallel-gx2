/* The Direct3D 11 renderer's copies between textures and reads of them
 * (d3d11_copy.h). C89. */

#include <stdlib.h>
#include <string.h>

#include "d3d11_copy.h"

#define D3D11_READBACK_SLOTS 8
/* D3D11CalcSubresource, which is C++ */
#define D3D11_SUBRESOURCE(mip, slice, mips) ((UINT)(mip) + (UINT)(slice) * (UINT)(mips))

/* What a raw copy reads and writes a format's texels through: a view of the
 * family's integer format, or (no integer format in it) the format itself,
 * unorm or 11- and 10-bit float, whose values convert to their bits and
 * back exactly. @order lists the shader's channels from the texel's lowest
 * bits up, @bits their widths. */
enum raw_kind
{
   RAW_UINT = 0,
   RAW_UNORM,
   RAW_F11
};

struct raw_layout
{
   DXGI_FORMAT view;
   unsigned kind, count;
   unsigned order[4], bits[4];
};

static bool raw_layout_of(DXGI_FORMAT f, struct raw_layout *r)
{
   static const unsigned rgba[4] = { 0, 1, 2, 3 }, bgra[4] = { 2, 1, 0, 3 };
   const unsigned *order = rgba;
   unsigned i;
   memset(r, 0, sizeof(*r));
   r->kind = RAW_UINT;
   switch (d3d11_format_typeless(f))
   {
      case DXGI_FORMAT_R8_TYPELESS:            r->view = DXGI_FORMAT_R8_UINT; r->count = 1; r->bits[0] = 8; break;
      case DXGI_FORMAT_R8G8_TYPELESS:          r->view = DXGI_FORMAT_R8G8_UINT; r->count = 2; r->bits[0] = r->bits[1] = 8; break;
      case DXGI_FORMAT_R8G8B8A8_TYPELESS:
         r->view = DXGI_FORMAT_R8G8B8A8_UINT;
         r->count = 4;
         r->bits[0] = r->bits[1] = r->bits[2] = r->bits[3] = 8;
         break;
      case DXGI_FORMAT_R10G10B10A2_TYPELESS:
         r->view = DXGI_FORMAT_R10G10B10A2_UINT;
         r->count = 4;
         r->bits[0] = r->bits[1] = r->bits[2] = 10;
         r->bits[3] = 2;
         break;
      case DXGI_FORMAT_R16_TYPELESS:           r->view = DXGI_FORMAT_R16_UINT; r->count = 1; r->bits[0] = 16; break;
      case DXGI_FORMAT_R16G16_TYPELESS:        r->view = DXGI_FORMAT_R16G16_UINT; r->count = 2; r->bits[0] = r->bits[1] = 16; break;
      case DXGI_FORMAT_R16G16B16A16_TYPELESS:
         r->view = DXGI_FORMAT_R16G16B16A16_UINT;
         r->count = 4;
         r->bits[0] = r->bits[1] = r->bits[2] = r->bits[3] = 16;
         break;
      case DXGI_FORMAT_R32_TYPELESS:           r->view = DXGI_FORMAT_R32_UINT; r->count = 1; r->bits[0] = 32; break;
      case DXGI_FORMAT_R32G32_TYPELESS:        r->view = DXGI_FORMAT_R32G32_UINT; r->count = 2; r->bits[0] = r->bits[1] = 32; break;
      case DXGI_FORMAT_R32G32B32A32_TYPELESS:
         r->view = DXGI_FORMAT_R32G32B32A32_UINT;
         r->count = 4;
         r->bits[0] = r->bits[1] = r->bits[2] = r->bits[3] = 32;
         break;
      default:
         switch (f)
         {
            case DXGI_FORMAT_B5G6R5_UNORM:
               r->view = f;
               r->kind = RAW_UNORM;
               r->count = 3;
               r->bits[0] = 5;
               r->bits[1] = 6;
               r->bits[2] = 5;
               order = bgra;
               break;
            case DXGI_FORMAT_B5G5R5A1_UNORM:
               r->view = f;
               r->kind = RAW_UNORM;
               r->count = 4;
               r->bits[0] = r->bits[1] = r->bits[2] = 5;
               r->bits[3] = 1;
               order = bgra;
               break;
            case DXGI_FORMAT_R11G11B10_FLOAT:
               r->view = f;
               r->kind = RAW_F11;
               r->count = 3;
               r->bits[0] = r->bits[1] = 11;
               r->bits[2] = 10;
               break;
            default:
               return false;
         }
         break;
   }
   for (i = 0; i < 4; i++)
      r->order[i] = order[i];
   return true;
}

static unsigned raw_total_bits(const struct raw_layout *r)
{
   unsigned i, n = 0;
   for (i = 0; i < r->count; i++)
      n += r->bits[i];
   return n;
}

/* A block-compressed format and an integer one of its block's size, which
 * Direct3D copies between */
static bool block_pair(DXGI_FORMAT a, DXGI_FORMAT b)
{
   const unsigned sa = d3d11_format_block_side(a), sb = d3d11_format_block_side(b);
   DXGI_FORMAT plain;
   if ((sa > 1) == (sb > 1))
      return false;
   plain = sa > 1 ? b : a;
   if (d3d11_format_block_bytes(a) != d3d11_format_block_bytes(b))
      return false;
   plain = d3d11_format_typeless(plain);
   return plain == DXGI_FORMAT_R32G32_TYPELESS || plain == DXGI_FORMAT_R16G16B16A16_TYPELESS
         || plain == DXGI_FORMAT_R32G32B32A32_TYPELESS;
}

static bool same_family(DXGI_FORMAT a, DXGI_FORMAT b)
{
   const DXGI_FORMAT ta = d3d11_format_typeless(a);
   return a == b || (ta != DXGI_FORMAT_UNKNOWN && ta == d3d11_format_typeless(b));
}

bool d3d11_copy_can(DXGI_FORMAT a, DXGI_FORMAT b)
{
   struct raw_layout ra, rb;
   if (same_family(a, b) || block_pair(a, b))
      return true;
   return raw_layout_of(a, &ra) && raw_layout_of(b, &rb) && raw_total_bits(&ra) == raw_total_bits(&rb);
}

/* ------------------------------------------------------------------ */
/* Shaders                                                             */
/* ------------------------------------------------------------------ */

static const char *const s_vs[] = {
   "#version 450\n",
   "void main()\n",
   "{\n",
   "   vec2 p = vec2(float((gl_VertexIndex << 1) & 2), float(gl_VertexIndex & 2));\n",
   "   gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);\n",
   "}\n",
   NULL
};

/* The constants: rect the destination's origin (xy) and the source's (zw);
 * where the source's slice (x) and whether it is 3D (y); src and dst each
 * layout's kind, channel count, order (two bits each) and widths (eight
 * bits each); widths each layout's width of every shader channel */
static const char *const s_common[] = {
   "#version 450\n",
   "layout(std140, binding = 0) uniform Copy { ivec4 rect; ivec4 where; uvec4 src; uvec4 dst; uvec4 widths; } u;\n",
   "layout(binding = 1) uniform usampler2DArray srcU;\n",
   "layout(binding = 2) uniform sampler2DArray srcF;\n",
   "layout(binding = 3) uniform usampler3D srcU3;\n",
   "layout(binding = 4) uniform sampler3D srcF3;\n",
   "uint maskOf(uint w) { return w >= 32u ? 0xFFFFFFFFu : (1u << w) - 1u; }\n",
   "ivec3 at() { return ivec3(ivec2(gl_FragCoord.xy) - u.rect.xy + u.rect.zw, u.where.x); }\n",
   "vec4 readF() { return u.where.y != 0 ? texelFetch(srcF3, at(), 0) : texelFetch(srcF, at(), 0); }\n",
   NULL
};

static const char *const s_bits_main[] = {
   "uvec4 bits()\n",
   "{\n",
   "   uvec4 c;\n",
   "   if (u.src.x == 0u)\n",
   "      c = u.where.y != 0 ? texelFetch(srcU3, at(), 0) : texelFetch(srcU, at(), 0);\n",
   "   else\n",
   "   {\n",
   "      vec4 f = readF();\n",
   "      for (uint i = 0u; i < 4u; i++)\n",
   "      {\n",
   "         uint w = (u.widths.x >> (8u * i)) & 0xFFu;\n",
   "         if (u.src.x == 1u)\n",
   "            c[i] = uint(round(f[i] * float(maskOf(w))));\n",
   "         else\n",
   "            c[i] = (packHalf2x16(vec2(f[i], 0.0)) >> (15u - w)) & maskOf(w);\n",
   "      }\n",
   "   }\n",
   "   uint words[4] = uint[4](0u, 0u, 0u, 0u);\n",
   "   uint pos = 0u;\n",
   "   for (uint i = 0u; i < u.src.y; i++)\n",
   "   {\n",
   "      uint ch = (u.src.z >> (2u * i)) & 3u;\n",
   "      uint w = (u.src.w >> (8u * i)) & 0xFFu;\n",
   "      words[pos >> 5u] |= (c[ch] & maskOf(w)) << (pos & 31u);\n",
   "      pos += w;\n",
   "   }\n",
   "   uvec4 o = uvec4(0u);\n",
   "   pos = 0u;\n",
   "   for (uint i = 0u; i < u.dst.y; i++)\n",
   "   {\n",
   "      uint ch = (u.dst.z >> (2u * i)) & 3u;\n",
   "      uint w = (u.dst.w >> (8u * i)) & 0xFFu;\n",
   "      o[ch] = (words[pos >> 5u] >> (pos & 31u)) & maskOf(w);\n",
   "      pos += w;\n",
   "   }\n",
   "   return o;\n",
   "}\n",
   NULL
};

static const char *const s_bits_uint[] = {
   "layout(location = 0) out uvec4 colour;\n",
   "void main() { colour = bits(); }\n",
   NULL
};

static const char *const s_bits_float[] = {
   "layout(location = 0) out vec4 colour;\n",
   "void main()\n",
   "{\n",
   "   uvec4 b = bits();\n",
   "   for (uint i = 0u; i < 4u; i++)\n",
   "   {\n",
   "      uint w = (u.widths.y >> (8u * i)) & 0xFFu;\n",
   "      if (u.dst.x == 1u)\n",
   "         colour[i] = w != 0u ? float(b[i]) / float(maskOf(w)) : 0.0;\n",
   "      else\n",
   "         colour[i] = unpackHalf2x16(b[i] << (15u - w)).x;\n",
   "   }\n",
   "}\n",
   NULL
};

static const char *const s_to_colour[] = {
   "layout(location = 0) out vec4 colour;\n",
   "void main() { colour = vec4(readF().r, 0.0, 0.0, 0.0); }\n",
   NULL
};

/* A region scaled into another, through the sampler at slot 2: rect the
 * destination's origin (xy) and size (zw), src the source region's size */
static const char *const s_blit[] = {
   "layout(location = 0) out vec4 colour;\n",
   "void main()\n",
   "{\n",
   "   vec2 t = (gl_FragCoord.xy - vec2(u.rect.xy)) / vec2(u.rect.zw);\n",
   "   vec2 uv = t * vec2(u.src.xy) / vec2(textureSize(srcF, 0).xy);\n",
   "   colour = texture(srcF, vec3(uv, 0.0));\n",
   "}\n",
   NULL
};

static const char *const s_to_depth[] = {
   "void main() { gl_FragDepth = readF().r; }\n",
   NULL
};

enum copy_ps
{
   PS_BITS_UINT = 0,
   PS_BITS_FLOAT,
   PS_TO_COLOUR,
   PS_TO_DEPTH,
   PS_BLIT,
   PS_COUNT
};

struct readback_slot
{
   ID3D11Texture2D *staging;
   ID3D11Query *done;
   DXGI_FORMAT format;
   uint32_t width, height;
   bool busy, mapped;
   D3D11_MAPPED_SUBRESOURCE map;
};

struct d3d11_copy
{
   d3d11_device *d;
   d3d11_shader vs;
   d3d11_shader ps[PS_COUNT];
   ID3D11SamplerState *point, *linear;
   struct readback_slot slots[D3D11_READBACK_SLOTS];
   uint32_t staging_made; /* staging textures made, for the tests */
};

uint32_t d3d11_copy_staging_made(const d3d11_copy *c)
{
   return c->staging_made;
}

/* The lines of up to three parts, joined (C89 keeps a string short) */
static char *join_lines(const char *const *a, const char *const *b, const char *const *c, size_t *len)
{
   const char *const *parts[3];
   size_t n = 0;
   char *out;
   unsigned p, i;
   parts[0] = a;
   parts[1] = b;
   parts[2] = c;
   for (p = 0; p < 3; p++)
      for (i = 0; parts[p] && parts[p][i]; i++)
         n += strlen(parts[p][i]);
   out = (char *)malloc(n + 1);
   if (!out)
      return NULL;
   n = 0;
   for (p = 0; p < 3; p++)
      for (i = 0; parts[p] && parts[p][i]; i++)
      {
         const size_t l = strlen(parts[p][i]);
         memcpy(out + n, parts[p][i], l);
         n += l;
      }
   out[n] = '\0';
   *len = n;
   return out;
}

static bool make_stage(d3d11_copy *c, d3d11_shader *s, enum d3d11_stage stage, const char *const *a,
      const char *const *b, const char *const *tail, char *err, size_t err_cap)
{
   size_t len;
   char *src = join_lines(a, b, tail, &len);
   bool ok;
   if (!src)
      return false;
   ok = d3d11_shader_make(c->d, s, stage, false, src, len, err, err_cap);
   free(src);
   return ok;
}

d3d11_copy *d3d11_copy_new(d3d11_device *d, char *err, size_t err_cap)
{
   D3D11_SAMPLER_DESC sd;
   d3d11_copy *c = (d3d11_copy *)calloc(1, sizeof(*c));
   unsigned i;
   if (!c)
      return NULL;
   c->d = d;
   for (i = 0; i < D3D11_READBACK_SLOTS; i++)
      c->slots[i].format = DXGI_FORMAT_UNKNOWN;
   if (!make_stage(c, &c->vs, D3D11_STAGE_VERTEX, s_vs, NULL, NULL, err, err_cap)
         || !make_stage(c, &c->ps[PS_BITS_UINT], D3D11_STAGE_PIXEL, s_common, s_bits_main, s_bits_uint, err, err_cap)
         || !make_stage(c, &c->ps[PS_BITS_FLOAT], D3D11_STAGE_PIXEL, s_common, s_bits_main, s_bits_float, err, err_cap)
         || !make_stage(c, &c->ps[PS_TO_COLOUR], D3D11_STAGE_PIXEL, s_common, NULL, s_to_colour, err, err_cap)
         || !make_stage(c, &c->ps[PS_TO_DEPTH], D3D11_STAGE_PIXEL, s_common, NULL, s_to_depth, err, err_cap)
         || !make_stage(c, &c->ps[PS_BLIT], D3D11_STAGE_PIXEL, s_common, NULL, s_blit, err, err_cap))
   {
      d3d11_copy_free(c);
      return NULL;
   }
   memset(&sd, 0, sizeof(sd));
   sd.Filter = D3D11_FILTER_MIN_MAG_MIP_POINT;
   sd.AddressU = sd.AddressV = sd.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
   sd.ComparisonFunc = D3D11_COMPARISON_NEVER;
   sd.MaxLOD = D3D11_FLOAT32_MAX;
   c->point = d3d11_sampler(d, &sd);
   sd.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
   c->linear = d3d11_sampler(d, &sd);
   if (!c->point || !c->linear)
   {
      d3d11_copy_free(c);
      return NULL;
   }
   return c;
}

void d3d11_copy_free(d3d11_copy *c)
{
   unsigned i;
   ID3D11DeviceContext1 *ctx;
   if (!c)
      return;
   ctx = d3d11_device_context(c->d);
   for (i = 0; i < D3D11_READBACK_SLOTS; i++)
   {
      struct readback_slot *s = &c->slots[i];
      if (s->mapped)
         ID3D11DeviceContext1_Unmap(ctx, (ID3D11Resource *)s->staging, 0);
      if (s->staging)
         ID3D11Texture2D_Release(s->staging);
      if (s->done)
         ID3D11Query_Release(s->done);
   }
   d3d11_shader_free(&c->vs);
   for (i = 0; i < PS_COUNT; i++)
      d3d11_shader_free(&c->ps[i]);
   free(c);
}

/* ------------------------------------------------------------------ */
/* Copies                                                              */
/* ------------------------------------------------------------------ */

struct copy_constants
{
   int32_t rect[4];
   int32_t where[4];
   uint32_t src[4];
   uint32_t dst[4];
   uint32_t widths[4];
};

static void layout_words(const struct raw_layout *r, uint32_t out[4], uint32_t *widths)
{
   unsigned i;
   out[0] = r->kind;
   out[1] = r->count;
   out[2] = 0;
   out[3] = 0;
   *widths = 0;
   for (i = 0; i < r->count; i++)
   {
      out[2] |= r->order[i] << (2 * i);
      out[3] |= r->bits[i] << (8 * i);
      *widths |= r->bits[i] << (8 * r->order[i]);
   }
}

/* A draw of @ps over the destination's @x, @y, @w x @h, reading @srv (a 2D
 * array view or, @src3d, a 3D one) at @slot, into @rtv or @dsv */
static bool copy_draw(d3d11_copy *c, enum copy_ps ps, const struct copy_constants *k, ID3D11ShaderResourceView *srv,
      unsigned slot, ID3D11SamplerState *sampler, ID3D11RenderTargetView *rtv, ID3D11DepthStencilView *dsv,
      uint32_t x, uint32_t y, uint32_t w, uint32_t h)
{
   ID3D11DeviceContext1 *ctx = d3d11_device_context(c->d);
   ID3D11ShaderResourceView *srvs[5];
   ID3D11SamplerState *samplers[5];
   ID3D11Buffer *cb = NULL;
   uint32_t offset = 0;
   UINT first, num = 16;
   D3D11_VIEWPORT vp;
   D3D11_RECT sc;
   D3D11_RASTERIZER_DESC rd;
   D3D11_DEPTH_STENCIL_DESC dd;
   D3D11_BLEND_DESC bd;
   ID3D11RenderTargetView *no_rtv = NULL;
   unsigned i;
   if (!srv || (!rtv && !dsv))
      return false;
   if (!d3d11_ring_write(c->d, D3D11_RING_CONSTANTS, k, sizeof(*k), 256, &cb, &offset))
      return false;
   first = offset / 16;
   memset(&rd, 0, sizeof(rd));
   rd.FillMode = D3D11_FILL_SOLID;
   rd.CullMode = D3D11_CULL_NONE;
   rd.DepthClipEnable = TRUE;
   rd.ScissorEnable = TRUE;
   memset(&dd, 0, sizeof(dd));
   dd.DepthEnable = dsv ? TRUE : FALSE;
   dd.DepthWriteMask = dsv ? D3D11_DEPTH_WRITE_MASK_ALL : D3D11_DEPTH_WRITE_MASK_ZERO;
   dd.DepthFunc = D3D11_COMPARISON_ALWAYS;
   dd.FrontFace.StencilFailOp = dd.FrontFace.StencilDepthFailOp = dd.FrontFace.StencilPassOp = D3D11_STENCIL_OP_KEEP;
   dd.FrontFace.StencilFunc = D3D11_COMPARISON_ALWAYS;
   dd.BackFace = dd.FrontFace;
   memset(&bd, 0, sizeof(bd));
   for (i = 0; i < 8; i++)
   {
      bd.RenderTarget[i].SrcBlend = bd.RenderTarget[i].SrcBlendAlpha = D3D11_BLEND_ONE;
      bd.RenderTarget[i].DestBlend = bd.RenderTarget[i].DestBlendAlpha = D3D11_BLEND_ZERO;
      bd.RenderTarget[i].BlendOp = bd.RenderTarget[i].BlendOpAlpha = D3D11_BLEND_OP_ADD;
      bd.RenderTarget[i].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
   }
   vp.TopLeftX = (float)x;
   vp.TopLeftY = (float)y;
   vp.Width = (float)w;
   vp.Height = (float)h;
   vp.MinDepth = 0.0f;
   vp.MaxDepth = 1.0f;
   sc.left = (LONG)x;
   sc.top = (LONG)y;
   sc.right = (LONG)(x + w);
   sc.bottom = (LONG)(y + h);
   for (i = 0; i < 5; i++)
   {
      srvs[i] = NULL;
      samplers[i] = sampler ? sampler : c->point;
   }
   srvs[slot] = srv;
   ID3D11DeviceContext1_IASetInputLayout(ctx, NULL);
   ID3D11DeviceContext1_IASetPrimitiveTopology(ctx, D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
   ID3D11DeviceContext1_VSSetShader(ctx, (ID3D11VertexShader *)c->vs.shader, NULL, 0);
   ID3D11DeviceContext1_GSSetShader(ctx, NULL, NULL, 0);
   ID3D11DeviceContext1_PSSetShader(ctx, (ID3D11PixelShader *)c->ps[ps].shader, NULL, 0);
   ID3D11DeviceContext1_PSSetConstantBuffers1(ctx, 0, 1, &cb, &first, &num);
   ID3D11DeviceContext1_PSSetShaderResources(ctx, 0, 5, srvs);
   ID3D11DeviceContext1_PSSetSamplers(ctx, 0, 5, samplers);
   ID3D11DeviceContext1_RSSetState(ctx, d3d11_raster(c->d, &rd));
   ID3D11DeviceContext1_RSSetViewports(ctx, 1, &vp);
   ID3D11DeviceContext1_RSSetScissorRects(ctx, 1, &sc);
   ID3D11DeviceContext1_OMSetDepthStencilState(ctx, d3d11_depth(c->d, &dd), 0);
   ID3D11DeviceContext1_OMSetBlendState(ctx, d3d11_blend(c->d, &bd), NULL, 0xFFFFFFFFu);
   ID3D11DeviceContext1_OMSetRenderTargets(ctx, rtv ? 1 : 0, rtv ? &rtv : &no_rtv, dsv);
   ID3D11DeviceContext1_Draw(ctx, 3, 0);
   /* nothing left bound that a later write to the source would meet */
   srvs[slot] = NULL;
   ID3D11DeviceContext1_PSSetShaderResources(ctx, 0, 5, srvs);
   ID3D11DeviceContext1_OMSetRenderTargets(ctx, 0, NULL, NULL);
   d3d11_device_forget_bindings(c->d);
   return true;
}

bool d3d11_copy_texels(d3d11_copy *c, d3d11_texture *dst, uint32_t dst_mip, uint32_t dst_slice,
      uint32_t dst_x, uint32_t dst_y, d3d11_texture *src, uint32_t src_mip, uint32_t src_slice,
      uint32_t src_x, uint32_t src_y, uint32_t width, uint32_t height)
{
   struct raw_layout rs, rd;
   struct copy_constants k;
   const bool src3d = src->dim == D3D11_DIM_3D;
   ID3D11ShaderResourceView *srv;
   ID3D11RenderTargetView *rtv;
   if (same_family(dst->format, src->format) || block_pair(dst->format, src->format))
   {
      d3d11_texture_copy(c->d, dst, dst_mip, dst_slice, dst_x, dst_y, src, src_mip, src_slice, src_x, src_y,
            width, height);
      return true;
   }
   if (!raw_layout_of(src->format, &rs) || !raw_layout_of(dst->format, &rd)
         || raw_total_bits(&rs) != raw_total_bits(&rd) || dst->depth_target || src->depth_target)
      return false;
   memset(&k, 0, sizeof(k));
   k.rect[0] = (int32_t)dst_x;
   k.rect[1] = (int32_t)dst_y;
   k.rect[2] = (int32_t)src_x;
   k.rect[3] = (int32_t)src_y;
   k.where[0] = src3d ? (int32_t)src_slice : 0;
   k.where[1] = src3d ? 1 : 0;
   layout_words(&rs, k.src, &k.widths[0]);
   layout_words(&rd, k.dst, &k.widths[1]);
   srv = d3d11_texture_srv_as(c->d, src, src_mip, src3d ? 0 : src_slice, 1, rs.view);
   rtv = d3d11_texture_rtv_as(c->d, dst, dst_mip, dst_slice, 1, rd.view);
   return copy_draw(c, rd.kind == RAW_UINT ? PS_BITS_UINT : PS_BITS_FLOAT, &k, srv,
         rs.kind == RAW_UINT ? (src3d ? 3 : 1) : (src3d ? 4 : 2), NULL, rtv, NULL, dst_x, dst_y, width, height);
}

bool d3d11_copy_surface(d3d11_copy *c, d3d11_texture *dst, uint32_t dst_mip, uint32_t dst_slice,
      d3d11_texture *src, uint32_t src_mip, uint32_t src_slice, uint32_t width, uint32_t height)
{
   struct copy_constants k;
   const bool src3d = src->dim == D3D11_DIM_3D;
   ID3D11ShaderResourceView *srv = d3d11_texture_srv_as(c->d, src, src_mip, src3d ? 0 : src_slice, 1,
         DXGI_FORMAT_UNKNOWN);
   memset(&k, 0, sizeof(k));
   k.where[0] = src3d ? (int32_t)src_slice : 0;
   k.where[1] = src3d ? 1 : 0;
   if (dst->depth_target)
      return copy_draw(c, PS_TO_DEPTH, &k, srv, src3d ? 4 : 2, NULL, NULL,
            d3d11_texture_dsv(c->d, dst, dst_mip, dst_slice, 1), 0, 0, width, height);
   return copy_draw(c, PS_TO_COLOUR, &k, srv, src3d ? 4 : 2, NULL, d3d11_texture_rtv(c->d, dst, dst_mip, dst_slice, 1),
         NULL, 0, 0, width, height);
}

bool d3d11_copy_blit(d3d11_copy *c, d3d11_texture *dst, uint32_t dst_x, uint32_t dst_y, uint32_t dst_w, uint32_t dst_h,
      d3d11_texture *src, uint32_t src_w, uint32_t src_h, bool linear)
{
   struct copy_constants k;
   if (src->depth_target || dst->depth_target || !dst_w || !dst_h || !src_w || !src_h)
      return false;
   memset(&k, 0, sizeof(k));
   k.rect[0] = (int32_t)dst_x;
   k.rect[1] = (int32_t)dst_y;
   k.rect[2] = (int32_t)dst_w;
   k.rect[3] = (int32_t)dst_h;
   k.src[0] = src_w;
   k.src[1] = src_h;
   return copy_draw(c, PS_BLIT, &k, d3d11_texture_srv_as(c->d, src, 0, 0, 1, DXGI_FORMAT_UNKNOWN), 2,
         linear ? c->linear : c->point, d3d11_texture_rtv(c->d, dst, 0, 0, 1), NULL, dst_x, dst_y, dst_w, dst_h);
}

/* ------------------------------------------------------------------ */
/* Reads                                                               */
/* ------------------------------------------------------------------ */

bool d3d11_readback_start(d3d11_copy *c, d3d11_readback *r, d3d11_texture *t, uint32_t mip, uint32_t slice)
{
   ID3D11DeviceContext1 *ctx = d3d11_device_context(c->d);
   const DXGI_FORMAT family = d3d11_format_typeless(t->format);
   const DXGI_FORMAT made = family != DXGI_FORMAT_UNKNOWN ? family : t->format;
   uint32_t w = t->width >> mip, h = t->height >> mip;
   struct readback_slot *s = NULL;
   unsigned i;
   r->slot = -1;
   r->mapped = false;
   if (t->dim == D3D11_DIM_3D || t->dim == D3D11_DIM_1D || t->dim == D3D11_DIM_2D_MS)
      return false;
   if (!w)
      w = 1;
   if (!h)
      h = 1;
   /* the same format and size first, then an empty one, then any free one */
   for (i = 0; i < D3D11_READBACK_SLOTS && !s; i++)
      if (!c->slots[i].busy && c->slots[i].staging && c->slots[i].format == made
            && c->slots[i].width == w && c->slots[i].height == h)
         s = &c->slots[i];
   for (i = 0; i < D3D11_READBACK_SLOTS && !s; i++)
      if (!c->slots[i].busy && !c->slots[i].staging)
         s = &c->slots[i];
   for (i = 0; i < D3D11_READBACK_SLOTS && !s; i++)
      if (!c->slots[i].busy)
         s = &c->slots[i];
   if (!s)
      return false;
   if (!s->staging || s->format != made || s->width != w || s->height != h)
   {
      D3D11_TEXTURE2D_DESC desc;
      if (s->staging)
         ID3D11Texture2D_Release(s->staging);
      s->staging = NULL;
      memset(&desc, 0, sizeof(desc));
      desc.Width = w;
      desc.Height = h;
      desc.MipLevels = 1;
      desc.ArraySize = 1;
      desc.Format = made;
      desc.SampleDesc.Count = 1;
      desc.Usage = D3D11_USAGE_STAGING;
      desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
      if (FAILED(ID3D11Device_CreateTexture2D(d3d11_device_get(c->d), &desc, NULL, &s->staging)))
      {
         s->staging = NULL;
         return false;
      }
      s->format = made;
      s->width = w;
      s->height = h;
      c->staging_made++;
   }
   if (!s->done)
   {
      D3D11_QUERY_DESC qd;
      qd.Query = D3D11_QUERY_EVENT;
      qd.MiscFlags = 0;
      if (FAILED(ID3D11Device_CreateQuery(d3d11_device_get(c->d), &qd, &s->done)))
      {
         s->done = NULL;
         return false;
      }
   }
   ID3D11DeviceContext1_CopySubresourceRegion(ctx, (ID3D11Resource *)s->staging, 0, 0, 0, 0, t->resource,
         D3D11_SUBRESOURCE(mip, slice, t->mips), NULL);
   ID3D11DeviceContext1_End(ctx, (ID3D11Asynchronous *)s->done);
   /* on its way to the GPU now, without waiting for it */
   ID3D11DeviceContext1_Flush(ctx);
   s->busy = true;
   r->slot = (int)(s - c->slots);
   r->width = w;
   r->height = h;
   return true;
}

bool d3d11_readback_ready(d3d11_copy *c, d3d11_readback *r)
{
   struct readback_slot *s;
   if (r->slot < 0)
      return false;
   s = &c->slots[r->slot];
   if (s->mapped)
      return true;
   return ID3D11DeviceContext1_GetData(d3d11_device_context(c->d), (ID3D11Asynchronous *)s->done, NULL, 0,
         D3D11_ASYNC_GETDATA_DONOTFLUSH) == S_OK;
}

const void *d3d11_readback_data(d3d11_copy *c, d3d11_readback *r, uint32_t *row_pitch, bool wait)
{
   struct readback_slot *s;
   HRESULT hr;
   if (r->slot < 0)
      return NULL;
   s = &c->slots[r->slot];
   if (!s->mapped)
   {
      if (!wait && !d3d11_readback_ready(c, r))
         return NULL;
      hr = ID3D11DeviceContext1_Map(d3d11_device_context(c->d), (ID3D11Resource *)s->staging, 0, D3D11_MAP_READ,
            wait ? 0 : D3D11_MAP_FLAG_DO_NOT_WAIT, &s->map);
      if (FAILED(hr))
         return NULL;
      s->mapped = true;
      r->mapped = true;
   }
   *row_pitch = s->map.RowPitch;
   return s->map.pData;
}

void d3d11_readback_release(d3d11_copy *c, d3d11_readback *r)
{
   struct readback_slot *s;
   if (r->slot < 0)
      return;
   s = &c->slots[r->slot];
   if (s->mapped)
      ID3D11DeviceContext1_Unmap(d3d11_device_context(c->d), (ID3D11Resource *)s->staging, 0);
   s->mapped = false;
   s->busy = false;
   r->slot = -1;
   r->mapped = false;
}
