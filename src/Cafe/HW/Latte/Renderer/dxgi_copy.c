/* Copies of texels between DXGI formats by a draw, for the Direct3D
 * renderers (dxgi_copy.h). C89. */

#include <stdlib.h>
#include <string.h>

#include "dxgi_copy.h"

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
   switch (dxgi_format_typeless(f))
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
bool dxgi_copy_block_pair(DXGI_FORMAT a, DXGI_FORMAT b)
{
   const unsigned sa = dxgi_format_block_side(a), sb = dxgi_format_block_side(b);
   DXGI_FORMAT plain;
   if ((sa > 1) == (sb > 1))
      return false;
   plain = sa > 1 ? b : a;
   if (dxgi_format_block_bytes(a) != dxgi_format_block_bytes(b))
      return false;
   plain = dxgi_format_typeless(plain);
   return plain == DXGI_FORMAT_R32G32_TYPELESS || plain == DXGI_FORMAT_R16G16B16A16_TYPELESS
         || plain == DXGI_FORMAT_R32G32B32A32_TYPELESS;
}

bool dxgi_copy_same_family(DXGI_FORMAT a, DXGI_FORMAT b)
{
   const DXGI_FORMAT ta = dxgi_format_typeless(a);
   return a == b || (ta != DXGI_FORMAT_UNKNOWN && ta == dxgi_format_typeless(b));
}

bool dxgi_copy_can(DXGI_FORMAT a, DXGI_FORMAT b)
{
   struct raw_layout ra, rb;
   if (dxgi_copy_same_family(a, b) || dxgi_copy_block_pair(a, b))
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

char *dxgi_copy_source(int stage, size_t *len)
{
   switch (stage)
   {
      case DXGI_COPY_VS:          return join_lines(s_vs, NULL, NULL, len);
      case DXGI_COPY_BITS_UINT:   return join_lines(s_common, s_bits_main, s_bits_uint, len);
      case DXGI_COPY_BITS_FLOAT:  return join_lines(s_common, s_bits_main, s_bits_float, len);
      case DXGI_COPY_TO_COLOUR:   return join_lines(s_common, NULL, s_to_colour, len);
      case DXGI_COPY_TO_DEPTH:    return join_lines(s_common, NULL, s_to_depth, len);
      case DXGI_COPY_BLIT:        return join_lines(s_common, NULL, s_blit, len);
      default:                    return NULL;
   }
}

bool dxgi_copy_texels_plan(dxgi_copy_plan *p, DXGI_FORMAT dst, DXGI_FORMAT src, bool src3d, uint32_t src_slice,
      uint32_t dst_x, uint32_t dst_y, uint32_t src_x, uint32_t src_y)
{
   struct raw_layout rs, rd;
   memset(p, 0, sizeof(*p));
   if (!raw_layout_of(src, &rs) || !raw_layout_of(dst, &rd) || raw_total_bits(&rs) != raw_total_bits(&rd))
      return false;
   p->k.rect[0] = (int32_t)dst_x;
   p->k.rect[1] = (int32_t)dst_y;
   p->k.rect[2] = (int32_t)src_x;
   p->k.rect[3] = (int32_t)src_y;
   p->k.where[0] = src3d ? (int32_t)src_slice : 0;
   p->k.where[1] = src3d ? 1 : 0;
   layout_words(&rs, p->k.src, &p->k.widths[0]);
   layout_words(&rd, p->k.dst, &p->k.widths[1]);
   p->ps = rd.kind == RAW_UINT ? DXGI_COPY_BITS_UINT : DXGI_COPY_BITS_FLOAT;
   p->src_view = rs.view;
   p->dst_view = rd.view;
   p->slot = rs.kind == RAW_UINT ? (src3d ? 3 : 1) : (src3d ? 4 : 2);
   return true;
}

DXGI_FORMAT dxgi_copy_raw_view(DXGI_FORMAT f)
{
   struct raw_layout r;
   return raw_layout_of(f, &r) ? r.view : DXGI_FORMAT_UNKNOWN;
}
