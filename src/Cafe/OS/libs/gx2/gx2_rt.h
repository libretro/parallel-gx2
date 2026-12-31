#ifndef GX2_RT_H
#define GX2_RT_H

/* A GX2ColorBuffer's and GX2DepthBuffer's registers (C89). The buffers are
 * the guest's, big-endian words as GX2_Surface.h lays them out: the surface,
 * then the view and the registers. */

#include <stdint.h>
#include <retro_common_api.h>

RETRO_BEGIN_DECLS

#define GX2RT_COLOR_SIZE   0x9C
#define GX2RT_DEPTH_SIZE   0xAC
#define GX2RT_TARGETS      8 /* color buffers bound at once */

/* GX2InitColorBufferRegs: size, info, view and mask */
void gx2rt_color_regs(uint8_t *color);
/* GX2InitDepthBufferRegs: the size */
void gx2rt_depth_regs(uint8_t *depth);

/* the address a color buffer's view starts at, and what its base is xor'd
 * with for the swizzle; a view past the levels the surface's offsets hold
 * starts at its mips */
void gx2rt_color_base(const uint8_t *color, uint32_t *addr, uint32_t *xor_with);
/* DB_DEPTH_INFO of a depth buffer's format and tile mode */
uint32_t gx2rt_depth_info(const uint8_t *depth);
/* a view's first and last slice, the register CB_COLOR*_VIEW and
 * DB_DEPTH_VIEW take */
uint32_t gx2rt_view(uint32_t first, uint32_t count);

RETRO_END_DECLS

#endif
