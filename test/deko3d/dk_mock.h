/* A deko3d for the host (dk_mock.c): the calls the deko3d renderer's C89
 * layers make, recorded, over memory of the host's; fences signalled in
 * order and passed by the GPU only as far as the test says. C89. */

#ifndef CEMU_DK_MOCK_H
#define CEMU_DK_MOCK_H

#include "Deko3D/dk_include.h"

enum mock_op
{
   OP_COPY_BUFFER = 0,
   OP_COPY_BUFFER_TO_IMAGE,
   OP_COPY_IMAGE,
   OP_COPY_IMAGE_TO_BUFFER,
   OP_BLIT,
   OP_BARRIER,
   OP_CLEAR_COLOR,
   OP_CLEAR_DEPTH,
   OP_BIND_SHADERS,
   OP_BIND_TEXTURES,
   OP_BIND_STORAGE,
   OP_BIND_UNIFORMS,
   OP_BIND_VERTEX,
   OP_BIND_VERTEX_STATE,
   OP_BIND_INDEX,
   OP_BIND_TARGETS,
   OP_VIEWPORT,
   OP_STATE,
   OP_REPORT,
   OP_SUBMIT,
   OP_SIGNAL,
   OP_DESCRIPTOR_SETS,
   OP_COUNT
};

typedef struct mock_state
{
   unsigned ops[OP_COUNT];
   uint64_t signalled;       /* fences signalled so far, each the next value */
   uint64_t gpu_done;        /* what the GPU has passed */
   unsigned waits;           /* fences waited for without a timeout */
   unsigned blocks;          /* memory blocks live */
   unsigned cmd_memory;      /* dkCmdBufAddMemory calls */
   DkGpuAddr last_copy_src, last_copy_dst;
   struct { DkGpuAddr src, dst; uint32_t size; } copies[64];  /* the first 64 buffer copies */
   unsigned copy_count;
   uint32_t last_copy_size;
   uint32_t last_texture_count;
   DkResHandle last_textures[32];
   uint32_t last_storage_count;
   uint32_t last_barrier_flags;
   int last_barrier_mode;
   uint32_t last_row_length;
   unsigned overwrites;      /* command memory written that a list not done is in */
   unsigned unordered;       /* one engine's work with no barrier after another's */
   DkBlendFactor alpha_dst[8];  /* the GPU's destination factors for alpha */
   unsigned most_barriers;   /* full ones in a list */
} mock_state;

extern mock_state g_mock;
void mock_reset(void);
DkDevice mock_device(void);
/* the GPU done with everything signalled so far */
void mock_gpu_catch_up(void);

#endif
