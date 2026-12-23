/* DXGI formats for the Direct3D renderers: Vulkan's formats, as
 * latte_format_choose names the host formats, under DXGI's names, and what
 * the renderers need to know of them. C89. */

#ifndef CEMU_DXGI_FORMAT_H
#define CEMU_DXGI_FORMAT_H

#include <boolean.h>
#include <dxgiformat.h>

#ifdef __cplusplus
extern "C" {
#endif

/* The DXGI format of a Vulkan format (VkFormat's value):
 * latte_format_choose names host formats so for every renderer, and
 * Direct3D has the same formats under other names. DXGI_FORMAT_UNKNOWN where it has none. For a
 * depth format, the typeless one the texture is made with (its depth and
 * shader views are typed by dxgi_format_depth_view and
 * dxgi_format_shader_view). */
DXGI_FORMAT dxgi_format_from_vk(unsigned vk_format);
/* A depth texture's view formats: as a depth target and as read by a
 * shader (its depth, or its stencil when @stencil) */
DXGI_FORMAT dxgi_format_depth_view(DXGI_FORMAT typeless);
DXGI_FORMAT dxgi_format_shader_view(DXGI_FORMAT typeless, bool stencil);
bool dxgi_format_is_depth(DXGI_FORMAT typeless);
/* The typeless format of a typed one's family, DXGI_FORMAT_UNKNOWN where it
 * has none (the 16-bit packed layouts, R11G11B10): a colour texture is made
 * so, its views typed, so that a view of another format of the family (an
 * integer one, for a copy of raw texels) can be made of it */
DXGI_FORMAT dxgi_format_typeless(DXGI_FORMAT f);

/* Octets a texel (or a 4x4 block of a compressed format) takes, and the
 * block's side: 1 or 4 */
unsigned dxgi_format_block_bytes(DXGI_FORMAT f);
unsigned dxgi_format_block_side(DXGI_FORMAT f);

#ifdef __cplusplus
}
#endif

#endif
