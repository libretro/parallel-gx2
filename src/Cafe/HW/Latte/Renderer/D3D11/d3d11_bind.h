/* What the Direct3D 11 renderer binds for a draw, set where it changes and
 * given to the context only where it differs from what the context has.
 * C89.
 *
 * A draw sets everything it uses (d3d11_bind_*); d3d11_bind_flush issues
 * the calls for what is not bound already, in runs of adjacent slots. The
 * context is taken as the tracker left it, except where something else had
 * it (the frontend, a copy: d3d11_device_bindings_epoch moved): then
 * everything is bound again. The runtime's own changes are followed: a
 * texture bound as a render target or depth target is unbound wherever it
 * is bound to be read, and is not bound to be read while it is a target,
 * so a view to be read of a current target is taken as none. Each view
 * comes with its resource for that. */

#ifndef CEMU_D3D11_BIND_H
#define CEMU_D3D11_BIND_H

#include "d3d11_device.h"

#ifdef __cplusplus
extern "C" {
#endif

#define D3D11_BIND_STAGES 3       /* indexed by enum d3d11_stage */
#define D3D11_BIND_CBS 14
#define D3D11_BIND_SRVS 32
#define D3D11_BIND_SAMPLERS 16
#define D3D11_BIND_VBS 16
#define D3D11_BIND_RTVS 8
#define D3D11_BIND_SO 4

typedef struct d3d11_bind_srv
{
   ID3D11ShaderResourceView *view;
   ID3D11Resource *resource;
} d3d11_bind_srv;

typedef struct d3d11_bind_side
{
   ID3D11DeviceChild *shader[D3D11_BIND_STAGES];
   ID3D11InputLayout *layout;
   D3D11_PRIMITIVE_TOPOLOGY topology;
   ID3D11Buffer *vb[D3D11_BIND_VBS];
   UINT vb_stride[D3D11_BIND_VBS], vb_offset[D3D11_BIND_VBS];
   ID3D11Buffer *ib;
   DXGI_FORMAT ib_format;
   UINT ib_offset;
   ID3D11Buffer *cb[D3D11_BIND_STAGES][D3D11_BIND_CBS];
   UINT cb_first[D3D11_BIND_STAGES][D3D11_BIND_CBS], cb_num[D3D11_BIND_STAGES][D3D11_BIND_CBS];
   d3d11_bind_srv srv[D3D11_BIND_STAGES][D3D11_BIND_SRVS];
   ID3D11SamplerState *sampler[D3D11_BIND_STAGES][D3D11_BIND_SAMPLERS];
   ID3D11RenderTargetView *rtv[D3D11_BIND_RTVS];
   ID3D11Resource *rt_resource[D3D11_BIND_RTVS];
   ID3D11DepthStencilView *dsv;
   ID3D11Resource *ds_resource;
   /* one storage buffer a vertex or geometry stage writes (streamout,
    * TF-via-SSBO), at u<uav_slot>: Direct3D 11.1 binds it with the targets,
    * at a slot past the targets bound (those at uav_slot and after drop) */
   ID3D11UnorderedAccessView *uav;
   UINT uav_slot;
   D3D11_VIEWPORT viewport;
   D3D11_RECT scissor;
   ID3D11BlendState *blend;
   float blend_factor[4];
   ID3D11DepthStencilState *depth;
   UINT stencil_ref;
   ID3D11RasterizerState *raster;
} d3d11_bind_side;

typedef struct d3d11_binds
{
   d3d11_device *d;
   d3d11_bind_side want;   /* what the next draw is to have */
   d3d11_bind_side bound;  /* what the context has */
   uint32_t epoch;         /* d3d11_device_bindings_epoch when bound was right */
   bool known;             /* bound is right at all */
   /* streamout: set again for each draw that writes it (an offset of -1
    * appends), so not compared */
   bool so_dirty;
   ID3D11Buffer *so[D3D11_BIND_SO];
   UINT so_offset[D3D11_BIND_SO];
   uint32_t calls;         /* context calls made, for the tests */
} d3d11_binds;

void d3d11_bind_init(d3d11_binds *b, d3d11_device *d);
/* Everything the next draw is to have back to nothing (a default viewport,
 * scissor and states: NULL) */
void d3d11_bind_reset(d3d11_binds *b);
/* The context is no longer what was bound: all of it bound again */
void d3d11_bind_forget(d3d11_binds *b);

void d3d11_bind_shader(d3d11_binds *b, enum d3d11_stage stage, ID3D11DeviceChild *shader);
void d3d11_bind_input(d3d11_binds *b, ID3D11InputLayout *layout, D3D11_PRIMITIVE_TOPOLOGY topology);
void d3d11_bind_vertex_buffer(d3d11_binds *b, unsigned slot, ID3D11Buffer *buffer, UINT stride, UINT offset);
void d3d11_bind_index_buffer(d3d11_binds *b, ID3D11Buffer *buffer, DXGI_FORMAT format, UINT offset);
/* @first and @num in 16-octet constants, as Set*ConstantBuffers1 */
void d3d11_bind_constants(d3d11_binds *b, enum d3d11_stage stage, unsigned slot, ID3D11Buffer *buffer,
      UINT first, UINT num);
void d3d11_bind_texture(d3d11_binds *b, enum d3d11_stage stage, unsigned slot, ID3D11ShaderResourceView *view,
      ID3D11Resource *resource);
void d3d11_bind_sampler(d3d11_binds *b, enum d3d11_stage stage, unsigned slot, ID3D11SamplerState *sampler);
void d3d11_bind_target(d3d11_binds *b, unsigned slot, ID3D11RenderTargetView *view, ID3D11Resource *resource);
void d3d11_bind_depth_target(d3d11_binds *b, ID3D11DepthStencilView *view, ID3D11Resource *resource);
void d3d11_bind_storage(d3d11_binds *b, unsigned slot, ID3D11UnorderedAccessView *view);
void d3d11_bind_viewport(d3d11_binds *b, const D3D11_VIEWPORT *viewport, const D3D11_RECT *scissor);
void d3d11_bind_states(d3d11_binds *b, ID3D11BlendState *blend, const float factor[4],
      ID3D11DepthStencilState *depth, UINT stencil_ref, ID3D11RasterizerState *raster);
void d3d11_bind_streamout(d3d11_binds *b, unsigned count, ID3D11Buffer *const *buffers, const UINT *offsets);

/* What differs to the context */
void d3d11_bind_flush(d3d11_binds *b);

#ifdef __cplusplus
}
#endif

#endif
