#ifndef GX2_REGS_H
#define GX2_REGS_H

/* The words of GX2's state registers (C89): alpha test, color control,
 * polygon control and offset, clip control, viewport, scissor, depth and
 * stencil control, stencil masks, channel masks, blend control and
 * constant, point size and limits. Each field is set in the order and the
 * way the registers' setters set it: a value too wide for its field reaches
 * the bits above it, a flag is set or cleared. */

#include <stdint.h>
#include <boolean.h>
#include <retro_common_api.h>

RETRO_BEGIN_DECLS

#define GX2REG_TARGETS 8 /* the blend controls there are */

/* SX_ALPHA_TEST_CONTROL, SX_ALPHA_REF */
void gx2reg_alpha_test(uint32_t out[2], uint32_t enable, uint32_t func,
      float ref);
uint32_t gx2reg_color_control(uint32_t logic_op, uint32_t blend_mask,
      uint32_t multiwrite, uint32_t color_buffer);
uint32_t gx2reg_polygon_control(uint32_t front_face, uint32_t cull_front,
      uint32_t cull_back, uint32_t poly_mode, uint32_t front_mode,
      uint32_t back_mode, uint32_t offset_front, uint32_t offset_back,
      uint32_t offset_para);
/* front scale, front offset, back scale, back offset, clamp */
void gx2reg_polygon_offset(uint32_t out[5], float front_offset,
      float front_scale, float back_offset, float back_scale, float clamp);
uint32_t gx2reg_clip_control(bool rasterizer, bool z_clip, bool half_z);
/* x scale, x offset, y scale, y offset, z scale, z offset */
void gx2reg_viewport(uint32_t out[6], float x, float y, float width,
      float height, float near_z, float far_z);
/* PA_SC_GENERIC_SCISSOR_TL and _BR, each corner held to 8192 */
void gx2reg_scissor(uint32_t out[2], uint32_t x, uint32_t y, uint32_t width,
      uint32_t height);
/* x, y, width, height of TL and BR */
void gx2reg_scissor_get(uint32_t out[4], uint32_t tl, uint32_t br);

/* the depth and stencil control's fields, in the calls' order: depth test,
 * depth write, depth function, stencil test, back stencil test, front
 * function, front z pass, front z fail, front fail, back function, back z
 * pass, back z fail, back fail */
#define GX2REG_DEPTH_FIELDS 13
uint32_t gx2reg_depth_control(const uint32_t f[GX2REG_DEPTH_FIELDS]);
void gx2reg_depth_control_get(uint32_t f[GX2REG_DEPTH_FIELDS], uint32_t reg);
/* the depth only control: no stencil */
uint32_t gx2reg_depth_only(bool test, bool write, uint32_t func);

/* DB_STENCILREFMASK and _BF */
void gx2reg_stencil_mask(uint32_t out[2], uint32_t compare_front,
      uint32_t write_front, uint32_t ref_front, uint32_t compare_back,
      uint32_t write_back, uint32_t ref_back);
uint32_t gx2reg_channel_masks(const uint32_t t[8]);
void gx2reg_channel_masks_get(uint32_t t[8], uint32_t reg);
uint32_t gx2reg_blend_control(uint32_t color_src, uint32_t color_dst,
      uint32_t color_func, uint32_t separate_alpha, uint32_t alpha_src,
      uint32_t alpha_dst, uint32_t alpha_func);
/* red, green, blue, alpha */
void gx2reg_blend_constant(uint32_t out[4], float r, float g, float b,
      float a);
/* in 1/8ths, held to 0 to 0xFFFF (not a number is 0) */
uint32_t gx2reg_point_size(float width, float height);
uint32_t gx2reg_point_limits(float min_size, float max_size);
/* PA_CL_VTE_CNTL and PA_CL_CLIP_CNTL of the fast clear special state, and
 * the VTE control that ends it */
uint32_t gx2reg_fast_clear_vte(void);
uint32_t gx2reg_fast_clear_clip(void);
uint32_t gx2reg_normal_vte(void);

RETRO_END_DECLS

#endif
