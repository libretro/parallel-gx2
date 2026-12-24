/* The uniforms the decompiler's Direct3D dialect adds, as both Direct3D
 * renderers fill them: a sampled unit's swizzle and clamp (its view holds
 * neither) and the draw's base vertex and instance (Direct3D's ids count
 * from them). C89. */

#ifndef CEMU_D3D_UNIFORMS_H
#define CEMU_D3D_UNIFORMS_H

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

/* uf_tex<N>Swizzle: the selects of @word4 (SQ_TEX_RESOURCE_WORD4) as the
 * host format of @format holds the channels (identity with no view), and
 * the clamp of @sampler_word0 when the unit has a sampler */
uint32_t d3d_uniform_swizzle(int has_view, uint32_t format, uint32_t word4,
      int has_sampler, uint32_t sampler_word0);

/* uf_drawBase: the base vertex and instance of a draw issued with them */
void d3d_uniform_draw_base(int32_t *out, uint32_t base_vertex, uint32_t base_instance);

#ifdef __cplusplus
}
#endif

#endif
