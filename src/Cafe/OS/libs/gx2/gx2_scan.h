#ifndef GX2_SCAN_H
#define GX2_SCAN_H

/* GX2's scan buffer sizes and the words of its scan buffer copy, swap,
 * semaphores, GPU fences and user time stamps (C89). Words come out in
 * host order, as the command buffer takes them. */

#include <stdint.h>
#include <retro_common_api.h>

RETRO_BEGIN_DECLS

#define GX2V_TV_MODES     6  /* none, 480, 480 wide, 720, 720i, 1080 */
#define GX2V_COPY_WORDS   10
#define GX2V_SWAP_WORDS   4
#define GX2V_SEM_WORDS    3
#define GX2V_FENCE_WORDS  7
#define GX2V_STAMP_MAX    11

/* a TV render mode's scan buffer size; 0 x 0 for none or an unknown mode */
void gx2v_tv_res(uint32_t mode, uint32_t *width, uint32_t *height);
/* the DRC's scan buffer size: 854 x 480 for a mode above 0 */
void gx2v_drc_res(int32_t mode, uint32_t *width, uint32_t *height);
/* GX2CalcTVSize's buffered size of a scan buffer image: the render modes
 * below 720p (and an unknown one, as none) take four buffers, 720i twice
 * the size */
uint32_t gx2v_tv_size(uint32_t mode, uint32_t image_size, uint32_t alignment,
      uint32_t buffering);
/* GX2CalcDRCSize's buffered size */
uint32_t gx2v_drc_size(uint32_t image_size, uint32_t alignment,
      uint32_t buffering);

/* GX2CopyColorBufferToScanBuffer of the guest's color buffer, its image at
 * the physical address given */
uint32_t gx2v_copy_words(uint32_t *out, const uint8_t *color_buffer,
      uint32_t phys, uint32_t target);
/* GX2SwapScanBuffers' swap request and scan buffer swap */
uint32_t gx2v_swap_words(uint32_t *out);
/* GX2SetSemaphore's wait (mode 0) or signal (1); 0 words for another */
uint32_t gx2v_semaphore_words(uint32_t *out, uint32_t phys, int32_t mode);
/* GX2SetGPUFence's wait on the word at phys */
uint32_t gx2v_fence_words(uint32_t *out, uint32_t phys, uint32_t mask,
      uint32_t compare_op, uint32_t value);
/* GX2SubmitUserTimeStamp's write of value to phys at the top (0), bottom
 * (1) or bottom after flush (2) of the pipe; 0 words for another */
uint32_t gx2v_stamp_words(uint32_t *out, uint32_t phys, uint32_t value_hi,
      uint32_t value_lo, uint32_t event_type, int interrupt);

RETRO_END_DECLS

#endif
