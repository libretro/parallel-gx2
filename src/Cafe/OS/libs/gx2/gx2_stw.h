#ifndef GX2_STW_H
#define GX2_STW_H

/* The words GX2's state setters write: the Set*Reg calls on the guest's
 * register structs, single context registers, the special states and the
 * texture, sampler and border color setters (C89). Words come out in host
 * order, as the command buffer takes them. */

#include <stdint.h>
#include <retro_common_api.h>

RETRO_BEGIN_DECLS

/* the guest's register structs (GX2_State.h) */
#define GX2W_ALPHA_TEST      0  /* control, ref */
#define GX2W_COLOR_CONTROL   1
#define GX2W_POLYGON_CONTROL 2
#define GX2W_POLYGON_OFFSET  3  /* front scale and offset, back, clamp */
#define GX2W_VIEWPORT        4  /* x, y, z scale and offset */
#define GX2W_SCISSOR         5  /* top left, bottom right */
#define GX2W_DEPTH_STENCIL   6
#define GX2W_STENCIL_MASK    7  /* front, back */
#define GX2W_CHANNEL_MASKS   8
#define GX2W_BLEND_CONSTANT  9  /* red, green, blue, alpha */
#define GX2W_POINT_SIZE      10
#define GX2W_POINT_LIMITS    11
#define GX2W_KINDS           12

/* the stages of textures, samplers and border colors */
#define GX2W_PIXEL    0
#define GX2W_VERTEX   1 /* compute too */
#define GX2W_GEOMETRY 2

#define GX2W_MAX 9

/* a register struct's words; 0 for none or an unknown kind */
uint32_t gx2w_reg_words(uint32_t *out, uint32_t kind, const uint8_t *reg);
/* a GX2BlendControlReg's words (index, then the control); 0 for none or a
 * target past the eight */
uint32_t gx2w_blend_words(uint32_t *out, const uint8_t *reg);
/* one context register */
uint32_t gx2w_ctx_words(uint32_t *out, uint32_t reg, uint32_t value);
/* GX2SetSpecialState: fast clear's viewport transform and clip control (on,
 * or back to the normal ones), nothing for the HiZ one, else the HLE
 * packet */
uint32_t gx2w_special_words(uint32_t *out, uint32_t state, uint32_t enabled);

/* a texture's resource words at unit (past the 18 a stage has: 0), its
 * image and mips at the physical addresses given */
uint32_t gx2w_texture_words(uint32_t *out, const uint8_t *texture,
      uint32_t stage, uint32_t unit, uint32_t image_phys, uint32_t mip_phys);
/* a sampler's words at index (past the 18: 0) */
uint32_t gx2w_sampler_words(uint32_t *out, const uint8_t *sampler,
      uint32_t stage, uint32_t index);
/* a sampler's border color (the floats' bits) at index (past the 18: 0) */
uint32_t gx2w_border_words(uint32_t *out, uint32_t stage, uint32_t index,
      const uint32_t *rgba);

RETRO_END_DECLS

#endif
