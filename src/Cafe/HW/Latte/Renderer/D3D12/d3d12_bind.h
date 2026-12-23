/* What the Direct3D 12 renderer binds for a draw, set where it changes and
 * recorded on the list only where it differs from what the list has. C89.
 *
 * A draw sets everything it uses (d3d12_bind_*); d3d12_bind_flush records
 * what is not bound already. A stage's textures, samplers and the
 * unordered-access views are tables of the root signature
 * (d3d12_device_root_signature): a table is copied into the device's
 * shader-visible ring only where one of its descriptors changed, unused
 * entries the device's null ones. The list is taken as the tracker left
 * it, except where something else set it (a submit, a copy's draw:
 * d3d12_device_epoch moved): then everything is recorded again. Resource
 * states are the renderer's, moved before the flush (d3d12_texture_
 * transition): this only binds. */

#ifndef CEMU_D3D12_BIND_H
#define CEMU_D3D12_BIND_H

#include "d3d12_device.h"

#ifdef __cplusplus
extern "C" {
#endif

#define D3D12_BIND_STAGES 3       /* indexed by enum d3d12_stage */
#define D3D12_BIND_VBS 16
#define D3D12_BIND_RTVS 8

typedef struct d3d12_bind_side
{
   ID3D12PipelineState *pso;
   D3D_PRIMITIVE_TOPOLOGY topology;
   D3D12_VERTEX_BUFFER_VIEW vb[D3D12_BIND_VBS];
   D3D12_INDEX_BUFFER_VIEW ib;
   D3D12_GPU_VIRTUAL_ADDRESS cbv[D3D12_BIND_STAGES];
   D3D12_CPU_DESCRIPTOR_HANDLE srv[D3D12_BIND_STAGES][D3D12_BIND_SRVS];
   D3D12_CPU_DESCRIPTOR_HANDLE sampler[D3D12_BIND_STAGES][D3D12_BIND_SAMPLERS];
   D3D12_CPU_DESCRIPTOR_HANDLE uav[D3D12_BIND_UAVS];
   D3D12_CPU_DESCRIPTOR_HANDLE rtv[D3D12_BIND_RTVS];
   D3D12_CPU_DESCRIPTOR_HANDLE dsv;
   D3D12_VIEWPORT viewport;
   D3D12_RECT scissor;
   float blend_factor[4];
   UINT stencil_ref;
} d3d12_bind_side;

typedef struct d3d12_binds
{
   d3d12_device *d;
   d3d12_bind_side want;   /* what the next draw is to have (ptr 0: none) */
   d3d12_bind_side bound;  /* what the list has */
   uint32_t epoch;         /* d3d12_device_epoch when bound was right */
   bool known;             /* bound is right at all */
   uint32_t calls;         /* list calls recorded, for the tests */
   uint32_t tables;        /* tables copied into the ring, for the tests */
} d3d12_binds;

void d3d12_bind_init(d3d12_binds *b, d3d12_device *d);
/* Everything the next draw is to have back to nothing */
void d3d12_bind_reset(d3d12_binds *b);
/* The list is no longer what was bound: all of it recorded again */
void d3d12_bind_forget(d3d12_binds *b);

void d3d12_bind_pipeline(d3d12_binds *b, ID3D12PipelineState *pso, D3D_PRIMITIVE_TOPOLOGY topology);
void d3d12_bind_vertex_buffer(d3d12_binds *b, unsigned slot, D3D12_GPU_VIRTUAL_ADDRESS address, UINT size, UINT stride);
void d3d12_bind_index_buffer(d3d12_binds *b, D3D12_GPU_VIRTUAL_ADDRESS address, UINT size, DXGI_FORMAT format);
/* A stage's uniform variables at b0: 0 for none */
void d3d12_bind_constants(d3d12_binds *b, enum d3d12_stage stage, D3D12_GPU_VIRTUAL_ADDRESS address);
void d3d12_bind_texture(d3d12_binds *b, enum d3d12_stage stage, unsigned slot, D3D12_CPU_DESCRIPTOR_HANDLE view);
void d3d12_bind_sampler(d3d12_binds *b, enum d3d12_stage stage, unsigned slot, D3D12_CPU_DESCRIPTOR_HANDLE sampler);
void d3d12_bind_storage(d3d12_binds *b, unsigned slot, D3D12_CPU_DESCRIPTOR_HANDLE view);
void d3d12_bind_target(d3d12_binds *b, unsigned slot, D3D12_CPU_DESCRIPTOR_HANDLE view);
void d3d12_bind_depth_target(d3d12_binds *b, D3D12_CPU_DESCRIPTOR_HANDLE view);
void d3d12_bind_viewport(d3d12_binds *b, const D3D12_VIEWPORT *viewport, const D3D12_RECT *scissor);
void d3d12_bind_states(d3d12_binds *b, const float blend_factor[4], UINT stencil_ref);

/* What differs recorded on the list being recorded (submitting what was
 * recorded where the shader-visible rings have no room, then all of it
 * again): false where a table could not be had even then */
bool d3d12_bind_flush(d3d12_binds *b);

#ifdef __cplusplus
}
#endif

#endif
