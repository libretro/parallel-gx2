/* The temporal upscaler's motion vector pass on Direct3D 12 (upscaler.h).
 * C89.
 *
 * As Vulkan's (vk_motion.h): the scene's draws are recorded as they are
 * drawn and drawn again at the frame's end, each with its vertex shader's
 * motion variant (glsl_motion.h) and the pass's pixel stage for it, into a
 * two-channel float target the scene's size, tested against the depth the
 * scene left: every pixel gets the vector from where its surface is to
 * where it was, in pixels. The depth is copied beside it, so both outlive
 * the frame as the frontend reads them. The pipelines are the renderer's
 * to make on its compile threads (d3d12_motion_pipeline_state says what
 * they are of), never where a frame is drawn; nothing is allocated where
 * one is, but the targets when the scene's size changes.
 *
 * A recorded draw keeps what the draw had: its vertex buffers, its uniform
 * variables in the upload ring, its vertex stage's tables copied into the
 * shader-visible rings as it is recorded (again only where they changed).
 * Those are the GPU's until the pass's submit is done, which they are
 * unless a frame goes around a whole ring. All of it on the thread that
 * records, as d3d12_device. */

#ifndef CEMU_D3D12_MOTION_H
#define CEMU_D3D12_MOTION_H

#include "d3d12_bind.h"
#include "d3d12_state.h"
#include "d3d12_texture.h"
#include "../glsl_motion.h"
#include <libretro.h>

#ifdef __cplusplus
extern "C" {
#endif

#define D3D12_MOTION_MAX_DRAWS 8192u
#define D3D12_MOTION_SLOTS 3u
#define D3D12_MOTION_VECTOR_FORMAT DXGI_FORMAT_R16G16_FLOAT

/* A draw, as recorded: what the pass draws it with */
typedef struct d3d12_motion_draw
{
   ID3D12PipelineState *pso;          /* the motion pipeline */
   D3D_PRIMITIVE_TOPOLOGY topology;
   D3D12_VERTEX_BUFFER_VIEW vb[D3D12_BIND_VBS];
   D3D12_INDEX_BUFFER_VIEW ib;        /* BufferLocation 0: not indexed */
   D3D12_GPU_VIRTUAL_ADDRESS vars;    /* the vertex stage's uniform variables, 0 none */
   D3D12_GPU_DESCRIPTOR_HANDLE srvs, samplers;
   uint32_t count, instances, base, first_instance;
   D3D12_VIEWPORT viewport;
   D3D12_RECT scissor;
   struct glsl_motion_push push;
} d3d12_motion_draw;

typedef struct d3d12_motion d3d12_motion;

/* The pass for @d, its history @places vec4 long; its pixel stages are
 * compiled here (rslc). NULL on failure. */
d3d12_motion *d3d12_motion_new(d3d12_device *d, uint32_t places);
/* Its objects let go of once the GPU is done with them */
void d3d12_motion_free(d3d12_motion *m);

/* The pixel stage for vertex variants whose outputs are at @location: NULL
 * where there is none */
const d3d12_shader *d3d12_motion_pixel(const d3d12_motion *m, unsigned location);
/* A motion pipeline's state from its draw's @draw: the same vertices,
 * culling and depth test (an equal depth passing too), no depth or stencil
 * written, no bias, the vector target alone */
void d3d12_motion_pipeline_state(d3d12_pipeline_state *out, const d3d12_pipeline_state *draw);

/* The constants of a draw whose positions go to @first in the history (the
 * matched draw's at @prev, -1 none), @per_instance places an instance,
 * drawn from vertex @base_vertex (the base vertex of an indexed draw) and
 * instance @base_instance: Direct3D's vertex and instance ids count from
 * the draw's own first, so a vertex's place is its id itself (Vulkan's
 * counting from them is taken off) */
void d3d12_motion_push(struct glsl_motion_push *out, uint32_t first, int32_t prev, uint32_t per_instance,
      uint32_t base_vertex, uint32_t base_instance);

/* A frame's draws: begun as the frame is, one recorded per scene draw from
 * what @b has the draw bound with (after d3d12_bind_flush), drawn by @pso.
 * False where it is left out (the pass full, a table not had). */
void d3d12_motion_begin_frame(d3d12_motion *m);
bool d3d12_motion_record(d3d12_motion *m, const d3d12_binds *b, ID3D12PipelineState *pso, uint32_t count,
      uint32_t instances, uint32_t base, uint32_t first_instance, const struct glsl_motion_push *push);
uint32_t d3d12_motion_draws(const d3d12_motion *m);

/* The pass, recorded on the device's list: the draws against @depth (a
 * depth texture of the scene, through its depth target view @dsv), the
 * vectors and a copy of the depth into targets of the pass's for @slot (a
 * sync index, below D3D12_MOTION_SLOTS), @width x @height. Their handles
 * for the frontend in @vectors and @depth_out, in the shader-resource
 * state. What the list had bound is forgotten (d3d12_device_forget_
 * bindings). False where nothing could be made (the frame goes without). */
bool d3d12_motion_run(d3d12_motion *m, d3d12_texture *depth, D3D12_CPU_DESCRIPTOR_HANDLE dsv, uint32_t width,
      uint32_t height, unsigned slot, struct retro_hw_upscaler_image *vectors, struct retro_hw_upscaler_image *depth_out);

/* For the tests: the history buffer (in the unordered-access state), a
 * slot's vectors or depth copy */
ID3D12Resource *d3d12_motion_history(const d3d12_motion *m);
d3d12_texture *d3d12_motion_target(d3d12_motion *m, unsigned slot, bool depth);

#ifdef __cplusplus
}
#endif

#endif
