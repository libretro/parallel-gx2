/* What the deko3d renderer binds for a draw, given to the command buffer
 * where it differs from what was bound. C89.
 *
 * A draw sets all of it here - each stage's shader, textures (an image and
 * a sampler descriptor a handle), storage and uniform buffers, the vertex
 * buffers and their layout, the index buffer, the targets, viewport and
 * scissor and the fixed-function state - and dk_bind_flush records what is
 * not what the command buffer has: all of it after a submit, or after the
 * device's bindings were set behind the renderer's back (the epoch moved
 * on). Compares and copies, never allocates: a draw's binding costs what
 * changed. */

#ifndef CEMU_DK_BIND_H
#define CEMU_DK_BIND_H

#include "dk_device.h"

#ifdef __cplusplus
extern "C" {
#endif

/* the renderer's stages, in the core's order (vertex, pixel, geometry) */
enum dk_bind_stage
{
   DK_BIND_VERTEX = 0,
   DK_BIND_PIXEL,
   DK_BIND_GEOMETRY,
   DK_BIND_STAGES
};

typedef struct dk_bind_state
{
   const DkShader *shaders[DK_BIND_STAGES];
   DkResHandle textures[DK_BIND_STAGES][DK_BIND_TEXTURES];
   DkBufExtents storage[DK_BIND_STAGES][DK_BIND_STORAGE];
   DkBufExtents uniforms[DK_BIND_STAGES][DK_BIND_UNIFORMS];
   DkBufExtents vertex[DK_BIND_VERTEX_BUFFERS];
   DkVtxBufferState vertex_state[DK_BIND_VERTEX_BUFFERS];
   DkVtxAttribState attribs[DK_BIND_ATTRIBS];
   uint32_t vertex_count, attrib_count;
   DkIdxFormat index_format;
   DkGpuAddr index;
   DkImageView targets[8];
   uint32_t target_mask;          /* the colour targets set */
   DkImageView depth;
   bool has_depth;
   DkViewport viewport;
   DkScissor scissor;
   DkRasterizerState raster;
   DkColorState color;
   DkColorWriteState write;
   DkBlendState blend[8];
   DkDepthStencilState depth_stencil;
   uint8_t stencil_ref, stencil_mask, stencil_write;
   float blend_const[4];
   float bias_constant, bias_slope, bias_clamp;
   float point_size;
   bool restart;
   uint32_t restart_index;
} dk_bind_state;

typedef struct dk_binds
{
   dk_device *d;
   uint32_t epoch;
   bool fresh;          /* nothing bound yet */
   dk_bind_state want;  /* what the draw set */
   dk_bind_state have;  /* what the command buffer has */
} dk_binds;

void dk_bind_init(dk_binds *b, dk_device *d);

void dk_bind_shader(dk_binds *b, enum dk_bind_stage stage, const DkShader *shader);
void dk_bind_texture(dk_binds *b, enum dk_bind_stage stage, unsigned slot, DkResHandle handle);
void dk_bind_storage(dk_binds *b, enum dk_bind_stage stage, unsigned slot, DkGpuAddr addr, uint32_t size);
void dk_bind_uniform(dk_binds *b, enum dk_bind_stage stage, unsigned slot, DkGpuAddr addr, uint32_t size);
/* every slot of every stage unbound: a draw sets what its shaders read */
void dk_bind_clear_resources(dk_binds *b);
void dk_bind_vertex_buffer(dk_binds *b, unsigned slot, DkGpuAddr addr, uint32_t size);
/* the layout: @count buffers' strides and divisors, @attrib_count attributes */
void dk_bind_vertex_layout(dk_binds *b, const DkVtxBufferState *buffers, uint32_t count,
      const DkVtxAttribState *attribs, uint32_t attrib_count);
void dk_bind_index_buffer(dk_binds *b, DkIdxFormat format, DkGpuAddr addr);
/* the colour targets of @mask from @targets, and the depth one (NULL none) */
void dk_bind_targets(dk_binds *b, const DkImageView targets[8], uint32_t mask, const DkImageView *depth);
void dk_bind_viewport(dk_binds *b, const DkViewport *viewport, const DkScissor *scissor);
void dk_bind_states(dk_binds *b, const DkRasterizerState *raster, const DkColorState *color,
      const DkColorWriteState *write, const DkBlendState blend[8], const DkDepthStencilState *ds);
void dk_bind_stencil(dk_binds *b, uint8_t ref, uint8_t mask, uint8_t write_mask);
void dk_bind_blend_constant(dk_binds *b, const float rgba[4]);
void dk_bind_depth_bias(dk_binds *b, float constant, float slope, float clamp);
void dk_bind_point_size(dk_binds *b, float size);
/* primitive restart, at @index where on */
void dk_bind_restart(dk_binds *b, bool enable, uint32_t index);

/* What differs recorded on the device's command buffer; how many groups
 * of bindings it recorded (for the tests) */
unsigned dk_bind_flush(dk_binds *b);

#ifdef __cplusplus
}
#endif

#endif
