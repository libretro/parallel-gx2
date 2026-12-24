/* The decompiler's GLSL as uam (deko3d's GLSL compiler) takes it. C89.
 *
 * The deko3d renderer decompiles in the Direct3D renderers' dialect
 * (Vulkan's GLSL, with the uniform var block first, uniform buffers read
 * from the buffer cache and each unit's swizzle in the shader) and hands
 * the source to uam, which is mesa's desktop GLSL front end. What differs:
 *  - #version 460, with VULKAN defined so that the source keeps its Vulkan
 *    branches (the var block in a uniform block, which uam requires), and
 *    gl_VertexIndex and gl_InstanceIndex named as GLSL names them
 *  - no descriptor sets: "set = N" is left out of every layout
 *  - each resource class numbered on its own: textures and the var block
 *    keep their bindings (the var block is binding 0, the textures follow
 *    it, all below deko3d's 32 and 16), storage buffers - the uniform
 *    buffers read from the cache, streamout - are numbered 0 up in the
 *    order of their bindings (dk_glsl_storage_slot)
 *  - no SPIR-V intrinsics (the rounding mode lines rslc takes)
 *  - in a vertex or geometry stage, which have no derivatives, a lookup
 *    with a bias at the level of the bias (texture with three arguments,
 *    but a shadow cube array's third, its reference, as textureLod;
 *    textureOffset with four as textureLodOffset, the bias moved third)
 *    and no level queried (textureQueryLod as level 0), its derivatives
 *    (dFdx, dFdy, fwidth) zero, as GLSL allows those in pixel stages
 *    alone where Vulkan's dialect takes them anywhere.
 * Line numbers stay the source's. Allocates nothing. */

#ifndef CEMU_DK_GLSL_H
#define CEMU_DK_GLSL_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* deko3d's storage buffer bindings a stage has */
#define DK_GLSL_STORAGE_SLOTS 16

/* Characters of room the rewrite of @len characters takes at most (a
 * level query's replacement is shorter than the call; textureLod and
 * textureLodOffset are three longer than the names they replace, which
 * are each a dozen characters or more with their arguments) */
#define DK_GLSL_ROOM(len) ((len) + (len) / 4 + 256)

enum dk_glsl_stage
{
   DK_GLSL_VERTEX = 0,
   DK_GLSL_GEOMETRY,
   DK_GLSL_FRAGMENT
};

/* @src (@len characters), a stage of @stage, rewritten into @out (room for
 * @cap, nul terminated): its length, or 0 with a message in @err where
 * @cap is too small or the source declares more storage buffers than a
 * stage has */
size_t dk_glsl_rewrite(const char *src, size_t len, enum dk_glsl_stage stage,
      char *out, size_t cap, char *err, size_t err_cap);

/* The storage slot the rewrite gives the buffer at Vulkan binding @binding
 * of a stage whose storage buffers are at @bindings (@count of them, in
 * any order, negative ones not counted): how many are below it */
unsigned dk_glsl_storage_slot(const int32_t *bindings, unsigned count, int32_t binding);

#ifdef __cplusplus
}
#endif

#endif
