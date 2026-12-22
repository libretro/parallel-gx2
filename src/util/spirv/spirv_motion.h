/* A vertex shader's motion variant for the temporal upscaler (upscaler.h),
 * made from its SPIR-V: the same shader, which then also keeps each vertex's
 * clip position in the history buffer and passes on this frame's and the
 * frame before's, for the motion vector pass to draw the difference. C89.
 *
 * Added to the module:
 *  - the history: a storage buffer of vec4 (set SPIRV_MOTION_SET, binding 0)
 *  - push constants (struct spirv_motion_push): where this draw's positions
 *    go and where the matched draw's are (-1 for none: the vertex is where
 *    it is now), from the draw's first vertex and instance
 *  - two vec4 outputs at the locations after the shader's own, written
 *    where main returns: this frame's position, then the frame before's.
 * The shader's own outputs are left as they are. */

#ifndef SPIRV_MOTION_H
#define SPIRV_MOTION_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* The history's descriptor set: after the stages' own (0 to 2) */
#define SPIRV_MOTION_SET 3

/* The variant's push constants, as its block lays them out */
struct spirv_motion_push
{
   uint32_t first;          /* this draw's first place in the history */
   int32_t  prev;           /* the matched draw's, -1 for none */
   int32_t  base_vertex;    /* the draw's lowest vertex index */
   int32_t  base_instance;  /* its first instance */
   uint32_t per_instance;   /* places an instance takes */
   uint32_t pad[3];
};

/* The variant of @in (@in_words words) written to @out (room for
 * @out_cap words): its length in words, or 0 where the module is not one
 * this can make a variant of (no vertex entry point, no position output,
 * no free output location). @locations, if not NULL, gets the location of
 * the first of the two outputs. Allocates nothing. */
size_t spirv_motion_variant(const uint32_t *in, size_t in_words,
      uint32_t *out, size_t out_cap, unsigned *location);

/* Words of room a variant of a module of @in_words words takes at most */
#define SPIRV_MOTION_ROOM(in_words) ((in_words) + 512)

#ifdef __cplusplus
}
#endif

#endif
