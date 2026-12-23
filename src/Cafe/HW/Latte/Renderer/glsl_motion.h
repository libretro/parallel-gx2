/* A vertex shader's motion variant for the temporal upscaler (upscaler.h),
 * made from the decompiler's GLSL for the Direct3D renderers, which compile
 * from GLSL (rslc) where Vulkan's variant is made from SPIR-V
 * (spirv_motion.h): the same shader, which then also keeps each vertex's
 * clip position in the history buffer and passes on this frame's and the
 * frame before's, for the motion vector pass to draw the difference. C89.
 *
 * Added to the source:
 *  - the history: a storage buffer of vec4 at GLSL_MOTION_HISTORY_BINDING
 *    (u7 in Direct3D)
 *  - the draw's constants (struct glsl_motion_push) in a uniform block at
 *    GLSL_MOTION_PUSH_BINDING (b1): where this draw's positions go, where
 *    the matched draw's are (-1 for none), the draw's first vertex and
 *    instance as the shader counts them, the places an instance takes, and
 *    the target's size for the pixel stage
 *  - two vec4 outputs at the locations after the shader's own, written
 *    after its main: this frame's position, then the frame before's.
 * The shader's own outputs are left as they are; its main is called first. */

#ifndef CEMU_GLSL_MOTION_H
#define CEMU_GLSL_MOTION_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define GLSL_MOTION_HISTORY_BINDING 7
#define GLSL_MOTION_PUSH_BINDING 1
/* (Direct3D links stages by location below this: rslc's dx_link_by_location) */
#define GLSL_MOTION_LOCATIONS 20

/* The block, as std140 lays it out: eight 32-bit words */
struct glsl_motion_push
{
   uint32_t first;          /* this draw's first place in the history */
   int32_t  prev;           /* the matched draw's, -1 for none */
   int32_t  base_vertex;    /* the lowest vertex index the shader sees */
   int32_t  base_instance;  /* the first instance index the shader sees */
   uint32_t per_instance;   /* places an instance takes */
   uint32_t pad;
   float    width, height;  /* the target's, for the pixel stage */
};

/* The variant of @src (@len characters) written to @out (room for @cap,
 * nul-terminated): its length, or 0 where the source is not one this can
 * make a variant of (no main, no room for two locations) or @cap is too
 * small. @location gets the location of the first of the two outputs.
 * Allocates nothing. */
size_t glsl_motion_variant(const char *src, size_t len, char *out, size_t cap, unsigned *location);
/* Characters of room a variant of @len characters takes at most */
#define GLSL_MOTION_ROOM(len) ((len) + 1024)

/* The pixel stage of the motion vector pass for the variants whose
 * outputs are at @location: each pixel's vector from where its surface is
 * to where it was, in pixels of the target (x right, y down), into a
 * two-channel float target. Its length, 0 where @cap is too small. */
size_t glsl_motion_pixel(unsigned location, char *out, size_t cap);

#ifdef __cplusplus
}
#endif

#endif
