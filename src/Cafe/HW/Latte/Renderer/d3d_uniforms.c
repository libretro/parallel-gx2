/* The Direct3D dialect's own uniforms (d3d_uniforms.h). C89. */

#include "d3d_uniforms.h"
#include "latte_format.h"

uint32_t d3d_uniform_swizzle(int has_view, uint32_t format, uint32_t word4,
      int has_sampler, uint32_t sampler_word0)
{
   uint32_t v = has_view ? latte_format_swizzle(format, word4) : D3D_UNIFORM_SWIZZLE_IDENTITY;
   if (has_sampler)
      v |= (sampler_word0 & 0x3Fu) << D3D_UNIFORM_CLAMP_SHIFT;
   return v;
}

void d3d_uniform_draw_base(int32_t *out, uint32_t base_vertex, uint32_t base_instance)
{
   out[0] = (int32_t)base_vertex;
   out[1] = (int32_t)base_instance;
}
