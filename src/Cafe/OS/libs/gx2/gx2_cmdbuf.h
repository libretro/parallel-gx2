#ifndef GX2_CMDBUF_H
#define GX2_CMDBUF_H

/* GX2's command buffers: where the next one is taken from in the command
 * pool, the padding and words of their submission, the read ahead steps,
 * display list calls and patches (C89). Words come out in host order. */

#include <stdint.h>
#include <retro_common_api.h>

RETRO_BEGIN_DECLS

#define GX2CB_MIN_WORDS   0x100   /* the least a buffer takes */
#define GX2CB_MAX_WORDS   0x20000 /* the most */
#define GX2CB_POOL_BYTES  0x400000
#define GX2CB_SUBMIT_MAX  9
#define GX2CB_CALL_WORDS  4

/* the words a buffer asked for takes: 32-byte aligned, at least the least */
uint32_t gx2cb_need(uint32_t words);
/* the command pool's words of a GX2Init size (0 for the default); 0 for a
 * pool too small to ever hold a buffer */
uint32_t gx2cb_pool_words(uint32_t bytes);
/* a buffer of need words from the pool (pool words, the GPU reading at
 * read, the last buffer ending at write): its start in *start and its
 * size; 0 for no room until the GPU reads on. The pool is never filled:
 * the write index never reaches the read one */
uint32_t gx2cb_take(uint32_t read, uint32_t write, uint32_t pool,
      uint32_t need, uint32_t *start);
/* the filler words that pad a buffer of the words written to 32 bytes */
uint32_t gx2cb_pad(uint32_t written);
/* the next read ahead after written words of a buffer of size: the words
 * further on, 0 for none */
uint32_t gx2cb_read_ahead(uint32_t written, uint32_t size, uint32_t first);
/* the ring words that submit a buffer, and where complete_phys is not 0
 * write the pool read address end_addr there when the GPU is done */
uint32_t gx2cb_submit_words(uint32_t *out, uint32_t phys, uint32_t words,
      uint32_t complete_phys, uint32_t end_addr);
/* GX2CallDisplayList's indirect buffer call */
uint32_t gx2cb_call_words(uint32_t *out, uint32_t phys, uint32_t bytes);
/* the program address GX2PatchDisplayList puts in (fetch 1, vertex 2,
 * geometry copy 3, geometry 4, pixel 5) of the guest's shader, in *addr;
 * 0 for another type or no shader */
int gx2cb_patch_program(uint32_t type, const uint8_t *shader, uint32_t *addr);

RETRO_END_DECLS

#endif
