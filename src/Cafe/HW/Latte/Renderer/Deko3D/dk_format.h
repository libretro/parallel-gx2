/* Formats for the deko3d renderer: Vulkan's, as latte_format_choose names
 * the host formats, under deko3d's names, what the renderer needs to know of
 * them, and the vertex formats the fetch shaders read. C89. */

#ifndef CEMU_DK_FORMAT_H
#define CEMU_DK_FORMAT_H

#include <stdint.h>
#include <boolean.h>
#include "dk_include.h"

#ifdef __cplusplus
extern "C" {
#endif

/* What latte_format_choose may pick for deko3d (LATTE_CAP_*): the BC
 * formats and packed depth-stencil. The 4- and 5-bit packed colour layouts
 * are decoded to RGBA8, as their component orders are Vulkan's. */
uint32_t dk_format_caps(void);

/* The deko3d format of a Vulkan format (VkFormat's value), None where it
 * has none */
DkImageFormat dk_format_from_vk(unsigned vk_format);
bool dk_format_is_depth(DkImageFormat f);
bool dk_format_has_stencil(DkImageFormat f);
bool dk_format_is_compressed(DkImageFormat f);
/* An integer format of the same texel size, for a copy of raw texels
 * between formats of a size (the 2D engine copies a format to itself);
 * None for a compressed or depth one */
DkImageFormat dk_format_raw(DkImageFormat f);

/* Octets a texel (or a 4x4 block of a compressed format) takes, and the
 * block's side: 1 or 4 */
unsigned dk_format_block_bytes(DkImageFormat f);
unsigned dk_format_block_side(DkImageFormat f);

/* A vertex attribute's format (VulkanPipelineKey_VertexFormat's: raw
 * integers, the shader decodes them) as deko3d's size and type: false
 * where there is none */
bool dk_vertex_format(unsigned vk_format, DkVtxAttribSize *size, DkVtxAttribType *type);

#ifdef __cplusplus
}
#endif

#endif
