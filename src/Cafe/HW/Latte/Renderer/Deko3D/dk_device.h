/* The deko3d renderer's device layer. C89.
 *
 * What the renderer above it asks of deko3d on the frontend's device: a
 * queue of its own (the frontend's is not shared), one command buffer
 * recorded and submitted, each submit marked by a fence; two rings - the
 * command memory the command buffer records into, and the data the GPU
 * reads once (uniform vars, uploads on their way into the buffer cache and
 * images) - each handing out room the GPU may still read only once the
 * submit that read it is done (positions counted up, never back, so what is
 * free is the size less what the GPU has not finished); a heap of image
 * memory; a code arena the compile threads load shaders into without a
 * lock; the image and sampler descriptor sets, their slots from free lists;
 * what is freed handed out again once the work that may use it is done.
 * Nothing is allocated where a frame is drawn: every table is made with the
 * device. All of it on the thread that records (the GPU thread), but the
 * code arena, which any thread loads into.
 *
 * Waits: the GPU thread waits for the GPU only where a ring or a table is
 * full of what the GPU still reads, where something must be read now (a
 * readback the guest waits on) and at teardown; never for the frontend. */

#ifndef CEMU_DK_DEVICE_H
#define CEMU_DK_DEVICE_H

#include <stddef.h>
#include <stdint.h>
#include <boolean.h>
#include <retro_atomic.h>

#include "dk_include.h"
#include "dk_dksh.h"
#include "../granule_heap.h"

#ifdef __cplusplus
extern "C" {
#endif

/* The scratch memory a warp has: a stage that indexes its registers keeps
 * all 128 of them there, four words each for 32 threads, which is 64 KB,
 * and a little beside. In steps of 2 KB, as drako3d rounds what is between
 * down. */
#define DK_DEVICE_WARP_SCRATCH (80u * 1024)

/* fences marking submits: a ring's room is handed out again as the GPU
 * passes them */
#define DK_DEVICE_MARKS 64
/* the command memory the command buffer is handed at a time */
#define DK_DEVICE_CMD_CHUNK (64u * 1024u)
/* image memory in granules of */
#define DK_DEVICE_IMAGE_GRANULE 4096u
/* deko3d's limits a stage binds */
#define DK_BIND_TEXTURES 32
#define DK_BIND_UNIFORMS 16
#define DK_BIND_STORAGE 16
#define DK_BIND_VERTEX_BUFFERS 16
#define DK_BIND_ATTRIBS 32

typedef struct dk_device dk_device;

typedef struct dk_device_config
{
   uint32_t cmd_bytes;    /* the command ring */
   uint32_t data_bytes;   /* the data ring */
   uint32_t image_bytes;  /* the image heap */
   uint32_t code_bytes;   /* the shader code arena */
   uint32_t images;       /* image descriptors */
   uint32_t samplers;     /* sampler descriptors */
} dk_device_config;

/* Whether the frontend has the library, all of what is called of it */
bool dk_library_present(void);

/* Over the frontend's @device, whose origin is its upper left on the Switch
 * and the Switch 2: NULL on failure */
dk_device *dk_device_new(DkDevice device, const dk_device_config *cfg);
/* Waits for everything submitted (teardown only), then frees it all */
void dk_device_free(dk_device *d);

DkDevice dk_device_get(const dk_device *d);
DkQueue dk_device_queue(const dk_device *d);

/* ---- the command buffer ---- */

/* The command buffer being recorded: the descriptor sets bound on it at
 * the start of each list */
DkCmdBuf dk_device_cmd(dk_device *d);
/* Whether the list recorded so far is large enough to be submitted (a
 * quarter of a ring, or as many full barriers as deko3d keeps count of in
 * memory it gets back): the renderer submits at the next draw's start */
bool dk_device_should_submit(const dk_device *d);
/* The list recorded so far submitted and flushed, a fence signalled after
 * it: the value it marks (the last one's where nothing was recorded).
 * What was bound on the list is gone: the epoch moves on. */
uint64_t dk_device_submit(dk_device *d);
uint32_t dk_device_epoch(const dk_device *d);
/* The last value the GPU has reached (never past the last submitted),
 * asked of the fences without waiting; what the rings and releases had up
 * to it is reclaimed */
uint64_t dk_device_completed(dk_device *d);
/* The value by which everything recorded so far is done: the next submit's
 * while something is recorded, the last submitted otherwise */
uint64_t dk_device_retire(const dk_device *d);
/* Until the GPU has reached @value: a read the guest waits on, teardown */
void dk_device_wait(dk_device *d, uint64_t value);
/* Bindings the renderer keeps (dk_bind.h) set behind its back (a clear's
 * target, a copy's): the epoch moves on as at a submit */
void dk_device_forget_bindings(dk_device *d);
/* The GPU's engines, none of which waits for another by itself: the copy
 * engine (which has its own copies in order) and the 2D engine (blits)
 * beside the 3D engine's draws and clears */
enum dk_work
{
   DK_WORK_DRAW = 1,
   DK_WORK_COPY = 2,
   DK_WORK_BLIT = 4
};
/* Before a copy, a blit or a clear is recorded: ordered after what the
 * other engines were given; the next draw is ordered after it
 * (dk_device_order_draw) */
void dk_device_order(dk_device *d, enum dk_work work);
/* What is drawn next may read what was drawn before: another target, or a
 * target that is a texture too */
void dk_device_drawn(dk_device *d);
/* Before a draw: the barrier after transfers recorded since the last one
 * (dk_device_order) or drawing it may read (dk_device_drawn),
 * and the GPU's descriptor and shader caches invalidated where descriptors
 * were written or code loaded since; one barrier for all of them */
void dk_device_order_draw(dk_device *d);

/* ---- the data ring ---- */

typedef struct dk_alloc
{
   void *cpu;
   DkGpuAddr gpu;
} dk_alloc;
/* @size octets at @align: where the CPU writes them and the GPU reads them.
 * False where the ring has no room even after what the GPU finished: the
 * caller submits and asks again (dk_device_reserve); false then too means
 * larger than the ring. */
bool dk_data_alloc(dk_device *d, uint32_t size, uint32_t align, dk_alloc *out);
/* Room for @size octets of data made before a draw records anything,
 * submitting what was recorded where the ring needs it: the draw's
 * dk_data_alloc calls then succeed */
void dk_device_reserve(dk_device *d, uint32_t size);
uint32_t dk_data_capacity(const dk_device *d);

/* ---- memory ---- */

/* A block of @size octets of @flags (DkMemBlockFlags_*), made where the
 * device is made: NULL on failure */
DkMemBlock dk_device_block(dk_device *d, uint32_t size, uint32_t flags);
void dk_device_block_free(DkMemBlock block);
/* Image memory: @size octets at @align, as a granule of the heap (~0 where
 * none is free) and its block and offset */
uint32_t dk_image_memory(dk_device *d, uint32_t size, uint32_t align, DkMemBlock *block, uint32_t *offset);
/* The image memory at @granule handed out again once what was recorded so
 * far is done */
void dk_image_memory_release(dk_device *d, uint32_t granule);

/* ---- descriptors ---- */

/* A slot of the image descriptor set, its descriptor written from @view;
 * ~0 where none is free */
uint32_t dk_image_descriptor(dk_device *d, const DkImageView *view);
/* The slot handed out again once what was recorded so far is done */
void dk_image_descriptor_release(dk_device *d, uint32_t slot);
/* The sampler descriptor of @sampler: one slot for each sampler seen,
 * found again by its value (an open table made with the device); slot 0, a
 * point sampler, where the table is full */
uint32_t dk_sampler_descriptor(dk_device *d, const DkSampler *sampler);

/* ---- shaders ---- */

/* A stage from a DKSH module, its code loaded into the code arena: on any
 * thread, without a lock (the arena only grows, until dk_device_code_reset).
 * False where the module is not one or the arena is full. */
bool dk_shader_load(dk_device *d, DkShader *shader, const dk_dksh *module);
/* The arena emptied (a title unloaded, no shader of it left) */
void dk_device_code_reset(dk_device *d);

#ifdef __cplusplus
}
#endif

#endif
