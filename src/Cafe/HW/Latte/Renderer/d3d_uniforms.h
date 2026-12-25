/* The uniforms the decompiler's Direct3D dialect adds, as both Direct3D
 * renderers fill them: a sampled unit's swizzle and clamp (its view holds
 * neither), its comparison and filters for a compared lookup at a level
 * (which Direct3D has at level zero alone), and the draw's base vertex and
 * instance (Direct3D's ids count from them). C89. */

#ifndef CEMU_D3D_UNIFORMS_H
#define CEMU_D3D_UNIFORMS_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* The vertex and geometry stages' ids as Vulkan's (gl_VertexIndex and
 * gl_InstanceIndex: Direct3D's ids, which count from the draw's first
 * vertex, base vertex and instance) with uf_drawBase added */
#define D3D_UNIFORM_IDS \
   "#define gl_VertexID (gl_VertexIndex + uf_drawBase.x)\r\n" \
   "#define gl_InstanceID (gl_InstanceIndex + uf_drawBase.y)\r\n"

/* The four selects at three bits each from bit 0 */
#define D3D_UNIFORM_SWIZZLE_IDENTITY (0u | (1u << 3) | (2u << 6) | (3u << 9))
/* A sampler's clamp across and down (SQ_TEX_SAMPLER_WORD0 bits 0 to 5) at
 * bits 12 to 17, for an integer texture's fetch */
#define D3D_UNIFORM_CLAMP_SHIFT 12

/* A sampler's comparison (DEPTH_COMPARE_FUNCTION) at bits 18 to 20, its
 * magnifying and minifying filters linear at 21 and 22, its mip filter
 * (MIP_FILTER) at 23 and 24 and its border white at 25, for a compared
 * lookup at a level made of fetches (d3d_uniform_compare_level_source) */
#define D3D_UNIFORM_COMPARE_SHIFT 18
#define D3D_UNIFORM_MAG_LINEAR    (1u << 21)
#define D3D_UNIFORM_MIN_LINEAR    (1u << 22)
#define D3D_UNIFORM_MIP_SHIFT     23
#define D3D_UNIFORM_BORDER_WHITE  (1u << 25)

/* uf_tex<N>Swizzle: the selects of @word4 (SQ_TEX_RESOURCE_WORD4) as the
 * host format of @format holds the channels (identity with no view), and
 * the clamp, comparison, filters and border of @sampler_word0 when the unit
 * has a sampler */
uint32_t d3d_uniform_swizzle(int has_view, uint32_t format, uint32_t word4,
      int has_sampler, uint32_t sampler_word0);

/* The dimensions of a compared lookup at a level: a 1D's, a 2D's, a 2D
 * array's */
#define D3D_COMPARE_LEVEL_1D       1u
#define D3D_COMPARE_LEVEL_2D       2u
#define D3D_COMPARE_LEVEL_2D_ARRAY 4u

/* The GLSL of _cmpL1, _cmpL2 and _cmpL2A for the dimensions in @dims: a
 * compared lookup at a level (textureLodOffset of a shadow sampler, its
 * arguments, the offset always, with the unit's uf_tex<N>Swizzle after
 * them) made of fetches of the
 * texture through a plain sampler of its binding, compared, filtered and
 * wrapped as the unit's sampler would (the bits above), Vulkan's way. The
 * sampler's LOD bias and range are not applied: the level is clamped to the
 * view's. Written into @out (room for @cap, nul-terminated): its length, 0
 * where @cap is too small */
size_t d3d_uniform_compare_level_source(char *out, size_t cap, unsigned dims);

/* uf_drawBase: the base vertex and instance of a draw issued with them */
void d3d_uniform_draw_base(int32_t *out, uint32_t base_vertex, uint32_t base_instance);

#ifdef __cplusplus
}
#endif

#endif
