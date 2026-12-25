/* The Switch 2's shaders: a stage's GLSL, as the decompiler writes it for
 * the deko3d renderer, compiled on the console. rslc makes SPIR-V of it and
 * uam2's runtime library the module (spv_drako3d.h). In the place of
 * dk_glsl.c and dk_uam.cpp there, which are for uam. C89.
 *
 * The bindings come out as dk_glsl.h's rewrite numbers them: textures and
 * the var block keep theirs, storage buffers are numbered in the order of
 * their bindings (dk_glsl_storage_slot). */

#ifndef CEMU_DK_UAM2_H
#define CEMU_DK_UAM2_H

#include <stddef.h>
#include "dk_glsl.h"

#ifdef __cplusplus
extern "C" {
#endif

/* The module of @glsl (@len characters) written to @out (room for @cap): its
 * length, 0 where the stage is refused or @cap is too small ("no room" in
 * @err). One thread at a time: rslc's room is kept between compiles. */
size_t dk_uam2_compile(enum dk_glsl_stage stage, const char *glsl, size_t len, void *out, size_t cap,
      char *err, size_t err_cap);
/* That room given back */
void dk_uam2_done(void);

#ifdef __cplusplus
}
#endif

#endif
