/* The Direct3D 11 renderer's device layer. C89.
 *
 * What the renderer above it (RendererD3D11) asks of Direct3D 11, in the
 * terms the Latte core already speaks: textures with their views, an upload
 * ring for what a draw streams (uniforms, indices, vertices), state objects
 * and input layouts by description, shaders from the decompiler's GLSL
 * (Vulkan's dialect, compiled by rslc to shader model 5.0 bytecode with the
 * clip space's y turned the way Direct3D has it). Every cache is a fixed
 * table made with the device: nothing is allocated where a frame is drawn,
 * no lock is taken. All of it on the thread that holds the context. */

#ifndef CEMU_D3D11_DEVICE_H
#define CEMU_D3D11_DEVICE_H

#ifndef COBJMACROS
#define COBJMACROS
#endif
#include <stdint.h>
#include <boolean.h>
#include <d3d11.h>
#include <d3d11_1.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct d3d11_device d3d11_device;

/* ---- the device ---- */

/* Over @device and its immediate @context. Direct3D 11.1 with constant
 * buffer offsets and no-overwrite maps of constant buffers is needed (the
 * ring binds constants at an offset). Each upload ring @ring_bytes long.
 * NULL on failure. */
d3d11_device *d3d11_device_new(ID3D11Device *device, ID3D11DeviceContext *context, uint32_t ring_bytes);
void d3d11_device_free(d3d11_device *d);
ID3D11Device *d3d11_device_get(d3d11_device *d);
ID3D11DeviceContext1 *d3d11_device_context(d3d11_device *d);

/* Something else had the context (the frontend: lock_context answered true;
 * a copy): nothing bound is what the renderer last bound. Each call moves
 * the epoch on, which the renderer compares with the one it bound at. */
void d3d11_device_forget_bindings(d3d11_device *d);
uint32_t d3d11_device_bindings_epoch(const d3d11_device *d);

/* ---- formats ---- */

/* The DXGI format of a Vulkan format (VkFormat's value):
 * latte_format_choose names host formats so for every renderer, and
 * Direct3D has the same formats under other names. DXGI_FORMAT_UNKNOWN where it has none. For a
 * depth format, the typeless one the texture is made with (its depth and
 * shader views are typed by d3d11_format_view). */
DXGI_FORMAT d3d11_format_from_vk(unsigned vk_format);
/* A depth texture's view formats: as a depth target and as read by a
 * shader (its depth, or its stencil when @stencil) */
DXGI_FORMAT d3d11_format_depth_view(DXGI_FORMAT typeless);
DXGI_FORMAT d3d11_format_shader_view(DXGI_FORMAT typeless, bool stencil);
bool d3d11_format_is_depth(DXGI_FORMAT typeless);
/* The typeless format of a typed one's family, DXGI_FORMAT_UNKNOWN where it
 * has none (the 16-bit packed layouts, R11G11B10): a colour texture is made
 * so, its views typed, so that a view of another format of the family (an
 * integer one, for a copy of raw texels) can be made of it */
DXGI_FORMAT d3d11_format_typeless(DXGI_FORMAT f);

/* What the device takes of the host formats latte_format_choose picks
 * among (LATTE_CAP_*): the 16-bit packed layouts and the BC formats where
 * it can sample them, D24S8 where it can depth-test it. Direct3D has no
 * 4-bit or 5-5-5-1 layouts Latte's can be held in, so those are never in. */
uint32_t d3d11_format_caps(d3d11_device *d);
/* Octets a texel (or a 4x4 block of a compressed format) takes, and the
 * block's side: 1 or 4 */
unsigned d3d11_format_block_bytes(DXGI_FORMAT f);
unsigned d3d11_format_block_side(DXGI_FORMAT f);

/* ---- textures ---- */

enum d3d11_dim
{
   D3D11_DIM_1D = 0,
   D3D11_DIM_2D,
   D3D11_DIM_2D_ARRAY,
   D3D11_DIM_3D,
   D3D11_DIM_CUBE,
   D3D11_DIM_CUBE_ARRAY,
   D3D11_DIM_2D_MS
};

#define D3D11_TEXTURE_VIEWS 16

typedef struct d3d11_texture
{
   ID3D11Resource *resource;
   enum d3d11_dim dim;
   DXGI_FORMAT format;          /* as asked for: typeless for depth; made typeless (d3d11_format_typeless) */
   uint32_t width, height, depth; /* depth: slices of a 3D texture, layers of the others */
   uint32_t mips, samples;
   bool depth_target;
   /* views made as they are asked for, kept with the texture */
   struct
   {
      uint64_t key;
      ID3D11View *view;
   } views[D3D11_TEXTURE_VIEWS];
} d3d11_texture;

/* A texture for render targets and sampling (a depth one for a depth
 * target). False on failure, @t then empty. */
bool d3d11_texture_make(d3d11_device *d, d3d11_texture *t, enum d3d11_dim dim, DXGI_FORMAT format,
      uint32_t width, uint32_t height, uint32_t depth, uint32_t mips, uint32_t samples);
/* The same made in its own format, not its family's typeless one: a texture
 * handed to the frontend, which views it in the format it was made in */
bool d3d11_texture_make_typed(d3d11_device *d, d3d11_texture *t, enum d3d11_dim dim, DXGI_FORMAT format,
      uint32_t width, uint32_t height, uint32_t depth, uint32_t mips, uint32_t samples);
void d3d11_texture_free(d3d11_texture *t);

/* Its views of one mip (@mip) and @first + @count slices or layers: a
 * render target's, a depth target's, a shader's (all mips from @mip when
 * @mips is 0). Made the first time and kept; NULL on failure or when the
 * texture's views are all taken. */
ID3D11RenderTargetView *d3d11_texture_rtv(d3d11_device *d, d3d11_texture *t, uint32_t mip, uint32_t first, uint32_t count);
ID3D11DepthStencilView *d3d11_texture_dsv(d3d11_device *d, d3d11_texture *t, uint32_t mip, uint32_t first, uint32_t count);
ID3D11ShaderResourceView *d3d11_texture_srv(d3d11_device *d, d3d11_texture *t, uint32_t mip, uint32_t mips,
      uint32_t first, uint32_t count, bool stencil);
/* The same typed as @format, another of the texture's family (its own when
 * DXGI_FORMAT_UNKNOWN); a shader's of the slices as a 2D array, or the depth
 * slices of a 3D texture */
ID3D11RenderTargetView *d3d11_texture_rtv_as(d3d11_device *d, d3d11_texture *t, uint32_t mip, uint32_t first,
      uint32_t count, DXGI_FORMAT format);
ID3D11ShaderResourceView *d3d11_texture_srv_as(d3d11_device *d, d3d11_texture *t, uint32_t mip, uint32_t first,
      uint32_t count, DXGI_FORMAT format);

/* Texels into one mip of one slice or layer: @rows rows of @row_pitch
 * octets (blocks of a compressed format) */
void d3d11_texture_upload(d3d11_device *d, d3d11_texture *t, uint32_t mip, uint32_t slice,
      const void *data, uint32_t row_pitch, uint32_t slice_pitch);
void d3d11_texture_clear_color(d3d11_device *d, d3d11_texture *t, uint32_t mip, uint32_t slice, const float rgba[4]);
void d3d11_texture_clear_depth(d3d11_device *d, d3d11_texture *t, uint32_t mip, uint32_t slice,
      bool depth, bool stencil, float depth_value, uint8_t stencil_value);
/* A region of one texture's mip and slice to another's, of the same
 * texel size */
void d3d11_texture_copy(d3d11_device *d, d3d11_texture *dst, uint32_t dst_mip, uint32_t dst_slice,
      uint32_t dst_x, uint32_t dst_y, d3d11_texture *src, uint32_t src_mip, uint32_t src_slice,
      uint32_t src_x, uint32_t src_y, uint32_t width, uint32_t height);

/* ---- the upload rings ---- */

/* Constants (bound at 256-octet offsets) and geometry (vertices and
 * indices): Direct3D 11 binds a constant buffer as nothing else */
enum d3d11_ring_kind
{
   D3D11_RING_CONSTANTS = 0,
   D3D11_RING_GEOMETRY
};

/* @size octets of @data into a ring at an offset aligned to @align, for the
 * GPU to read once: the buffer and the offset in @buffer and @offset. False
 * when it is larger than the ring. Appended without overwriting; where the
 * ring is full it starts again from the front with a discard, and the driver
 * gives the GPU's reads their own copy: nothing waits. */
bool d3d11_ring_write(d3d11_device *d, enum d3d11_ring_kind kind, const void *data, uint32_t size,
      uint32_t align, ID3D11Buffer **buffer, uint32_t *offset);

/* ---- state objects, made the first time a description is asked for ---- */

ID3D11BlendState *d3d11_blend(d3d11_device *d, const D3D11_BLEND_DESC *desc);
ID3D11DepthStencilState *d3d11_depth(d3d11_device *d, const D3D11_DEPTH_STENCIL_DESC *desc);
ID3D11RasterizerState *d3d11_raster(d3d11_device *d, const D3D11_RASTERIZER_DESC *desc);
ID3D11SamplerState *d3d11_sampler(d3d11_device *d, const D3D11_SAMPLER_DESC *desc);

/* ---- shaders ---- */

enum d3d11_stage
{
   D3D11_STAGE_VERTEX = 0,
   D3D11_STAGE_PIXEL,
   D3D11_STAGE_GEOMETRY
};

typedef struct d3d11_shader
{
   enum d3d11_stage stage;
   ID3D11DeviceChild *shader;   /* the stage's shader object */
   void *bytecode;              /* a vertex shader's, for its input layouts */
   uint32_t bytecode_len;
   uint32_t id;                 /* for the input layout cache */
} d3d11_shader;

/* A stage from GLSL as the decompiler writes it for Vulkan (#version 450,
 * descriptor bindings as Direct3D registers): compiled to bytecode by rslc
 * and made. @flip_y for the last stage before the rasterizer (a vertex
 * stage with no geometry stage after it, a geometry stage): clip space's y
 * is turned as Direct3D has it, up. False with a message in @err when rslc
 * or Direct3D refuses it. Not where a frame is drawn: where the shader is
 * registered. */
bool d3d11_shader_make(d3d11_device *d, d3d11_shader *s, enum d3d11_stage stage, bool flip_y,
      const char *glsl, size_t len, char *err, size_t err_cap);
/* A thread's room for d3d11_shader_make_in: the source with y turned, the
 * arena rslc works in and the bytecode it returns, each grown only past the
 * largest shader the thread has made (the arena doubled, from
 * D3D11_SHADER_ARENA up to D3D11_SHADER_ARENA_MAX) - so once warm a compile
 * allocates nothing but a vertex shader's kept bytecode. Zeroed to start. */
#define D3D11_SHADER_ARENA (2u << 20)
#define D3D11_SHADER_ARENA_MAX (64u << 20)
typedef struct d3d11_shader_scratch
{
   char *src;
   size_t src_cap;
   void *arena;
   size_t arena_len;
   void *blob;
   size_t blob_cap;
   bool blob_lent;
   unsigned grown;   /* times any of it grew */
} d3d11_shader_scratch;
void d3d11_shader_scratch_free(d3d11_shader_scratch *sc);

/* d3d11_shader_make in a thread's scratch, on any thread: the device is
 * free-threaded and shader ids are taken atomically */
bool d3d11_shader_make_in(d3d11_device *d, d3d11_shader *s, enum d3d11_stage stage, bool flip_y,
      const char *glsl, size_t len, d3d11_shader_scratch *sc, char *err, size_t err_cap);
/* The same from bytecode already made (a cache) */
bool d3d11_shader_from_bytecode(d3d11_device *d, d3d11_shader *s, enum d3d11_stage stage,
      const void *bytecode, uint32_t len);
void d3d11_shader_free(d3d11_shader *s);

/* The input layout of a vertex shader for @elements, made the first time */
ID3D11InputLayout *d3d11_input_layout(d3d11_device *d, const d3d11_shader *vs,
      const D3D11_INPUT_ELEMENT_DESC *elements, uint32_t count);

#ifdef __cplusplus
}
#endif

#endif
