/* The point emulation geometry stage of the Direct3D renderers, which have
 * no point sprites: a point drawn as the square of the size its vertex
 * stage gives (the decompiler's Direct3D dialect writes it to an output at
 * POINTS_GS_LOCATION in place of gl_PointSize), its varyings passed on to
 * every corner and the coordinate across it (gl_PointCoord: 0, 0 at the
 * top left, 1, 1 at the bottom right) written at POINTS_GS_LOCATION for the
 * pixel stage. C89. */

#ifndef CEMU_POINTS_GS_H
#define CEMU_POINTS_GS_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* (the last Direct3D links stages by, past the pixel stage's inputs: its
 * import table's indices) */
#define POINTS_GS_LOCATION 19

/* A varying the pixel stage reads: its location, the vertex stage's
 * semantic it is (passParameterSem<semantic>), its interpolation */
struct points_gs_varying
{
   int location;
   unsigned semantic;
   int flat, noperspective;
};

/* The stage's GLSL for @n varyings @v, drawn into a viewport @width x
 * @height pixels, into @out (room for @cap, nul-terminated): its length,
 * 0 where @cap is too small */
size_t points_gs_source(char *out, size_t cap, const struct points_gs_varying *v, unsigned n, float width, float height);

#ifdef __cplusplus
}
#endif

#endif
