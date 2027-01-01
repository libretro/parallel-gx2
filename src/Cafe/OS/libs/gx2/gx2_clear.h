#ifndef GX2_CLEAR_H
#define GX2_CLEAR_H

/* GX2's clears, occlusion queries and stream out, the words they write
 * (C89). Color and depth buffers (0x9C and 0xAC bytes), queries (0x40) and
 * stream out buffers (0x20) are the guest's, as GX2 lays them out. */

#include <stdint.h>
#include <boolean.h>
#include <retro_common_api.h>

RETRO_BEGIN_DECLS

#define GX2C_CLEAR_WORDS 23

/* the clear packet's words after its header: what it clears (1 color, 2
 * depth, 4 stencil), the color buffer's address (virtual), format, tile
 * mode, size, pitch and slices, the depth buffer's, the color in 1/255ths
 * and the depth and stencil values; a buffer not given is zeros */
void gx2c_clear_words(uint32_t out[GX2C_CLEAR_WORDS], const uint8_t *color,
      const float rgba[4], const uint8_t *depth, float depth_value,
      uint32_t stencil, uint32_t clear);
/* a color component in 1/255ths, truncated; held to 0 (negative, not a
 * number) and the most 32 bits hold */
uint32_t gx2c_255ths(float c);
/* DB_STENCIL_CLEAR and DB_DEPTH_CLEAR */
uint32_t gx2c_stencil_reg(uint32_t stencil);
uint32_t gx2c_depth_reg(float depth);

/* a query begun on the CPU: its results cleared and its not-ready mark set */
void gx2q_begin_cpu(uint8_t *query);
/* the value of the GPU's write of a query's result i of 8 */
uint32_t gx2q_gpu_write_value(uint32_t i);
/* the pixels that passed; false while not ready or a result not written */
bool gx2q_result(const uint8_t *query, uint64_t *passed);
/* the predication flags of a conditional render */
uint32_t gx2q_predication_flags(uint32_t query_type, uint32_t dont_wait,
      uint32_t pixels_must_pass);

/* a stream out buffer's address and size: its data's, or its GX2R
 * buffer's where it has no data pointer */
void gx2so_buffer(const uint8_t *so, uint32_t *addr, uint32_t *size);
/* the control word of a stream out context's load (mode 0), reset (mode 1)
 * or save (mode 2); 0xFFFFFFFF for another mode */
uint32_t gx2so_update_control(uint32_t mode, uint32_t buffer_index);

RETRO_END_DECLS

#endif
