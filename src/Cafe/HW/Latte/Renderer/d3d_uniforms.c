/* The Direct3D dialect's own uniforms (d3d_uniforms.h). C89. */

#include <string.h>

#include "d3d_uniforms.h"
#include "latte_format.h"

uint32_t d3d_uniform_swizzle(int has_view, uint32_t format, uint32_t word4,
      int has_sampler, uint32_t sampler_word0)
{
   uint32_t v = has_view ? latte_format_swizzle(format, word4) : D3D_UNIFORM_SWIZZLE_IDENTITY;
   if (has_sampler)
   {
      const uint32_t mag_filter = (sampler_word0 >> 9) & 7u, min_filter = (sampler_word0 >> 12) & 7u;
      v |= (sampler_word0 & 0x3Fu) << D3D_UNIFORM_CLAMP_SHIFT;
      v |= ((sampler_word0 >> 26) & 7u) << D3D_UNIFORM_COMPARE_SHIFT;
      /* POINT and ANISO_POINT are point sampled, as Vulkan's samplers */
      if (mag_filter != 0u && mag_filter != 4u)
         v |= D3D_UNIFORM_MAG_LINEAR;
      if (min_filter != 0u && min_filter != 4u)
         v |= D3D_UNIFORM_MIN_LINEAR;
      v |= ((sampler_word0 >> 17) & 3u) << D3D_UNIFORM_MIP_SHIFT;
      if (((sampler_word0 >> 22) & 3u) == 2u)
         v |= D3D_UNIFORM_BORDER_WHITE;
   }
   return v;
}

/* the comparison, the wrap (repeat, mirror, the edge, mirrored once to the
 * edge, -1 past a border's; floored, Direct3D having no signed remainder)
 * and the border's depth */
static const char *const s_cmp_common[] = {
   "float _cmpOp(float r, float d, uint f) { bool p = f == 1u ? r < d : f == 2u ? r == d : f == 3u ? r <= d"
   " : f == 4u ? r > d : f == 5u ? r != d : f == 6u ? r >= d : f == 7u; return p ? 1.0 : 0.0; }\r\n",
   "int _cmpWrap(int i, int n, uint m) { if (m == 0u) return i - n * int(floor(float(i) / float(n)));"
   " if (m == 1u) { int p = i - 2 * n * int(floor(float(i) / float(2 * n))); return p < n ? p : 2 * n - 1 - p; }"
   " if (m == 3u && i < 0) i = -1 - i; if (m >= 5u && (i < 0 || i >= n)) return -1; return clamp(i, 0, n - 1); }\r\n",
   "float _cmpBorder(uint w) { return (w & 33554432u) != 0u ? 1.0 : 0.0; }\r\n",
   NULL
};

/* A dimension's, each texel of the one or two levels in one loop: its
 * weight the level's and the filter's, the texels of a point sample's but
 * the first weighed nothing. @T the sampler type, @C the coordinate's,
 * @XY its coordinate, @REF its reference, @S the size's type, @SIZE_XY and
 * @SX the size across and down and across, @FETCH the texel at (u, v),
 * @V_WRAP v, @O the offset's type (in texels of the level, as
 * textureLodOffset's), @OFF it as an ivec2 */
#define CMP_LEVEL(NAME, T, C, XY, REF, S, SIZE_XY, SX, FETCH, V_WRAP, O, OFF) \
   "float " NAME "(" T " t, " C " c, float lod, " O " o, uint w) { int n = textureQueryLevels(t); uint m = (w >> 23u) & 3u;" \
   " float l = m == 0u ? clamp(lod, 0.0, 0.25) : max(lod, 0.0); bool lin = ((l > 0.0 ? w >> 22u : w >> 21u) & 1u) != 0u;" \
   " int d0 = 0; float lf = 0.0; if (m >= 2u) { d0 = min(int(floor(l)), n - 1); lf = d0 >= n - 1 ? 0.0 : l - floor(l); }", \
   " else if (m == 1u && l > 0.5) d0 = min(int(ceil(l + 0.5)) - 1, n - 1); float b = _cmpBorder(w); float sum = 0.0;" \
   " for (int k = 0; k < 8; k++) { int lv = d0 + (k >> 2); " S " s = textureSize(t, lv); vec2 p = " XY " * vec2(" SIZE_XY ") - (lin ? 0.5 : 0.0);" \
   " vec2 fr = lin ? p - floor(p) : vec2(0.0); ivec2 i = ivec2(floor(p)) + ivec2(k & 1, (k >> 1) & 1) + " OFF ";", \
   " float wt = ((k >> 2) != 0 ? lf : 1.0 - lf) * ((k & 1) != 0 ? fr.x : 1.0 - fr.x) * (((k >> 1) & 1) != 0 ? fr.y : 1.0 - fr.y);" \
   " if (wt > 0.0) { int u = _cmpWrap(i.x, " SX ", (w >> 12u) & 7u); int v = " V_WRAP ";" \
   " float d = u < 0 || v < 0 ? b : " FETCH "; sum += wt * _cmpOp(" REF ", d, (w >> 18u) & 7u); } } return sum; }\r\n"

static const char *const s_cmp_2d[] = {
   CMP_LEVEL("_cmpL2", "sampler2D", "vec3", "c.xy", "c.z", "ivec2", "s", "s.x", "texelFetch(t, ivec2(u, v), lv).x",
         "_cmpWrap(i.y, s.y, (w >> 15u) & 7u)", "ivec2", "o"),
   NULL
};

static const char *const s_cmp_2d_array[] = {
   CMP_LEVEL("_cmpL2A", "sampler2DArray", "vec4", "c.xy", "c.w", "ivec3", "s.xy", "s.x",
         "texelFetch(t, ivec3(u, v, clamp(int(floor(c.z + 0.5)), 0, s.z - 1)), lv).x", "_cmpWrap(i.y, s.y, (w >> 15u) & 7u)",
         "ivec2", "o"),
   NULL
};

/* a 1D's down is its one texel: i.y is 0 or, a point sample's second, 1
 * and weighed nothing */
static const char *const s_cmp_1d[] = {
   CMP_LEVEL("_cmpL1", "sampler1D", "vec3", "vec2(c.x, 0.5)", "c.z", "int", "s, 1", "s", "texelFetch(t, u, lv).x",
         "i.y == 0 ? 0 : -1", "int", "ivec2(o, 0)"),
   NULL
};

static int cmp_add(char *out, size_t cap, size_t *n, const char *const *parts)
{
   for (; *parts; parts++)
   {
      const size_t len = strlen(*parts);
      if (*n + len + 1 > cap)
         return 0;
      memcpy(out + *n, *parts, len);
      *n += len;
   }
   out[*n] = '\0';
   return 1;
}

size_t d3d_uniform_compare_level_source(char *out, size_t cap, unsigned dims)
{
   size_t n = 0;
   if (!cap)
      return 0;
   out[0] = '\0';
   if (!dims)
      return 0;
   if (     !cmp_add(out, cap, &n, s_cmp_common)
         || ((dims & D3D_COMPARE_LEVEL_1D) && !cmp_add(out, cap, &n, s_cmp_1d))
         || ((dims & D3D_COMPARE_LEVEL_2D) && !cmp_add(out, cap, &n, s_cmp_2d))
         || ((dims & D3D_COMPARE_LEVEL_2D_ARRAY) && !cmp_add(out, cap, &n, s_cmp_2d_array)))
   {
      out[0] = '\0';
      return 0;
   }
   return n;
}

void d3d_uniform_draw_base(int32_t *out, uint32_t base_vertex, uint32_t base_instance)
{
   out[0] = (int32_t)base_vertex;
   out[1] = (int32_t)base_instance;
}
