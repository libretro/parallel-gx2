/* A DKSH module (uam's output) read for the deko3d renderer. C89.
 *
 * DKSH is a control section (a header, then one program header a stage)
 * and a code section, each a multiple of 256 octets. A module the renderer
 * takes has one program, of the stage it was compiled for: its control
 * section is what dkShaderInitialize reads, its code section what goes into
 * the code memory. Nothing here touches the GPU. */

#ifndef CEMU_DK_DKSH_H
#define CEMU_DK_DKSH_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define DK_DKSH_MAGIC 0x48534B44u /* "DKSH" */

/* DkshProgramHeader's type */
enum dk_dksh_stage
{
   DK_DKSH_VERTEX = 0,
   DK_DKSH_FRAGMENT = 1,
   DK_DKSH_GEOMETRY = 2
};

typedef struct dk_dksh
{
   const unsigned char *control;  /* in the module */
   uint32_t control_size;
   const unsigned char *code;
   uint32_t code_size;
   uint32_t stage;                /* enum dk_dksh_stage */
   uint32_t gprs;                 /* registers a thread takes */
   uint32_t scratch;              /* per-warp scratch the program needs */
} dk_dksh;

/* @data (@len octets) read into @out: 0 where it is no DKSH module of one
 * program, or its sections run past @len */
int dk_dksh_read(const void *data, size_t len, dk_dksh *out);

#ifdef __cplusplus
}
#endif

#endif
