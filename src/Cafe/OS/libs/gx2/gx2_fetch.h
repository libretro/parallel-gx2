#ifndef GX2_FETCH_H
#define GX2_FETCH_H

/* A GX2 fetch shader built (C89): its size, its program (the control flow
 * words, a fetch clause per 16 attributes and the return, then a fetch per
 * attribute) and its GX2FetchShader. The fetch shader (0x20 bytes) and the
 * attribute descriptions (0x20 each) are the guest's, big-endian words;
 * the program's words are written as the host reads them. Fields are set as
 * the instructions' setters set them: a value too wide for its field reaches
 * the bits above it. */

#include <stdint.h>
#include <retro_common_api.h>

RETRO_BEGIN_DECLS

#define GX2FS_SIZE        0x20
#define GX2FS_ATTRIB_SIZE 0x20

uint32_t gx2fs_size(uint32_t attribs);

/* GX2InitFetchShaderEx: program at program_addr in the guest's memory */
void gx2fs_init(uint8_t *fetch_shader, uint8_t *program,
      uint32_t program_addr, uint32_t attribs, const uint8_t *descriptions);

/* the stack entries of a pixel shader's SQ_PGM_RESOURCES_PS, as stored */
uint32_t gx2fs_ps_stack_entries(uint32_t resources_be);

RETRO_END_DECLS

#endif
