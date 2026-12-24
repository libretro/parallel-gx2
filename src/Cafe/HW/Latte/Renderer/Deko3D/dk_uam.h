/* uam, deko3d's GLSL compiler, as the deko3d renderer runs it: a stage's
 * GLSL (dk_glsl.h's dialect) compiled to a DKSH module in memory. C89
 * header; dk_uam.cpp is the bridge to uam's DekoCompiler.
 *
 * uam keeps one GL context of mesa's for the process, so only one thread
 * may compile at a time: the renderer's single compile thread
 * (RendererShaderDeko3D). It allocates while it compiles, as mesa does;
 * that thread is not the GPU thread, and never a draw's. */

#ifndef CEMU_DK_UAM_H
#define CEMU_DK_UAM_H

#include <stddef.h>
#include "dk_glsl.h"

#ifdef __cplusplus
extern "C" {
#endif

/* The module of @glsl, a stage of @stage, written to @out (room for @cap):
 * its length, 0 where uam refuses the stage or @cap is too small (@err
 * says which) */
size_t dk_uam_compile(enum dk_glsl_stage stage, const char *glsl, void *out, size_t cap, char *err, size_t err_cap);
/* The same, uam's own output of the compile written to @file as well
 * (DekoCompiler::OutputDksh): the tests compare the two, as mesa's code
 * generation is not the same octet for octet from one compile to the next */
size_t dk_uam_compile_beside(enum dk_glsl_stage stage, const char *glsl, void *out, size_t cap, const char *file,
      char *err, size_t err_cap);

#ifdef __cplusplus
}
#endif

#endif
