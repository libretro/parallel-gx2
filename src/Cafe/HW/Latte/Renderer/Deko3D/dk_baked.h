/* The deko3d renderer's finished modules (DKSH), by the hash of the GLSL
 * they are made of. The core's own shaders, the presentation's, come with it
 * made ahead: baked/switch1.inc by uam and baked/switch2.inc by uam2, which
 * "make baked1 baked2" in test/deko3d_shaders makes. A title's are compiled once and kept in
 * its cache file under the same hash (RendererShaderDeko3D). C89. */

#ifndef CEMU_DK_BAKED_H
#define CEMU_DK_BAKED_H

#include <stddef.h>
#include <stdint.h>
#include "dk_glsl.h"

#ifdef __cplusplus
extern "C" {
#endif

/* The console whose machine code the modules are, and the cache files' name
 * for it */
#ifdef __SWITCH2__
#define DK_BAKED_CONSOLE "dksh2"
#else
#define DK_BAKED_CONSOLE "dksh1"
#endif
/* To be raised as uam, uam2, rslc or dk_glsl.c write other code for the same
 * source: the cache files of before are made anew, and they are made again */
#define DK_BAKED_COMPILER 1u

struct dk_baked_key
{
   uint64_t name1, name2;
};

struct dk_baked_module
{
   uint32_t name[4];   /* name1 and name2, the high half of each first */
   uint32_t offset, size;
};

void dk_baked_name(enum dk_glsl_stage stage, const char *glsl, size_t len, struct dk_baked_key *out);
/* The module that came with the core, NULL for a source it has none of */
const uint8_t *dk_baked_find(const struct dk_baked_key *key, size_t *size);

#ifdef __cplusplus
}
#endif

#endif
