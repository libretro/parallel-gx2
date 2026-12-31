/* The words of GX2's state registers (gx2_regs.h). C89. */

#include <string.h>

#include "gx2_regs.h"

/* a field set as the registers' setters do: cleared, the value or'd in
 * unmasked */
static uint32_t field(uint32_t reg, uint32_t at, uint32_t bits, uint32_t v)
{
   reg &= ~((((uint32_t)1 << bits) - 1) << at);
   return reg | (v << at);
}

/* a flag set or cleared */
static uint32_t flag(uint32_t reg, uint32_t at, bool on)
{
   return on ? (reg | ((uint32_t)1 << at)) : (reg & ~((uint32_t)1 << at));
}

static uint32_t bits_of(float f)
{
   uint32_t v;
   memcpy(&v, &f, 4);
   return v;
}

static uint32_t get(uint32_t reg, uint32_t at, uint32_t bits)
{
   return (reg >> at) & (((uint32_t)1 << bits) - 1);
}

void gx2reg_alpha_test(uint32_t out[2], uint32_t enable, uint32_t func,
      float ref)
{
   uint32_t w = field(0, 0, 3, func);
   out[0] = flag(w, 3, enable != 0);
   out[1] = bits_of(ref);
}

uint32_t gx2reg_color_control(uint32_t logic_op, uint32_t blend_mask,
      uint32_t multiwrite, uint32_t color_buffer)
{
   uint32_t w = flag(0, 1, multiwrite != 0);
   w = field(w, 4, 3, color_buffer == 0 ? 1 : 0); /* disable or normal */
   w = field(w, 8, 8, blend_mask);
   return field(w, 16, 8, logic_op);
}

uint32_t gx2reg_polygon_control(uint32_t front_face, uint32_t cull_front,
      uint32_t cull_back, uint32_t poly_mode, uint32_t front_mode,
      uint32_t back_mode, uint32_t offset_front, uint32_t offset_back,
      uint32_t offset_para)
{
   uint32_t w = field(0, 2, 1, front_face);
   w = flag(w, 0, (cull_front & 1) != 0);
   w = flag(w, 1, (cull_back & 1) != 0);
   w = field(w, 3, 2, poly_mode);
   w = field(w, 5, 3, front_mode);
   w = field(w, 8, 3, back_mode);
   w = flag(w, 13, (offset_para & 1) != 0);
   w = flag(w, 11, (offset_front & 1) != 0);
   return flag(w, 12, (offset_back & 1) != 0);
}

void gx2reg_polygon_offset(uint32_t out[5], float front_offset,
      float front_scale, float back_offset, float back_scale, float clamp)
{
   /* the scales in 1/16ths, as double as the C++ multiplied */
   out[0] = bits_of((float)(front_scale * 16.0));
   out[1] = bits_of(front_offset);
   out[2] = bits_of((float)(back_scale * 16.0));
   out[3] = bits_of(back_offset);
   out[4] = bits_of(clamp);
}

uint32_t gx2reg_clip_control(bool rasterizer, bool z_clip, bool half_z)
{
   uint32_t w = flag(0, 26, !z_clip);
   w = flag(w, 27, !z_clip);
   w = flag(w, 22, !rasterizer);
   w = flag(w, 19, half_z);
   return flag(w, 24, true);
}

void gx2reg_viewport(uint32_t out[6], float x, float y, float width,
      float height, float near_z, float far_z)
{
   out[0] = bits_of(width * 0.5f);
   out[1] = bits_of(x + (width * 0.5f));
   out[2] = bits_of(height * -0.5f);
   out[3] = bits_of(y + (height * 0.5f));
   out[4] = bits_of((far_z - near_z) * 0.5f);
   out[5] = bits_of((near_z + far_z) * 0.5f);
}

static uint32_t at_most_8192(uint32_t v)
{
   return v < 8192 ? v : 8192;
}

void gx2reg_scissor(uint32_t out[2], uint32_t x, uint32_t y, uint32_t width,
      uint32_t height)
{
   /* the far corners wrap in 32 bits before they are held, as they did */
   uint32_t tl = field(0, 0, 15, at_most_8192(x));
   tl     = field(tl, 16, 15, at_most_8192(y));
   out[0] = flag(tl, 31, true);
   out[1] = field(field(0, 0, 15, at_most_8192(x + width)), 16, 15,
         at_most_8192(y + height));
}

void gx2reg_scissor_get(uint32_t out[4], uint32_t tl, uint32_t br)
{
   out[0] = get(tl, 0, 15);
   out[1] = get(tl, 16, 15);
   out[2] = get(br, 0, 15) - get(tl, 0, 15);
   out[3] = get(br, 16, 15) - get(tl, 16, 15);
}

uint32_t gx2reg_depth_control(const uint32_t f[GX2REG_DEPTH_FIELDS])
{
   uint32_t w = flag(0, 1, f[0] != 0);
   w = flag(w, 2, f[1] != 0);
   w = field(w, 4, 3, f[2]);
   w = flag(w, 0, f[3] != 0);
   w = flag(w, 7, f[4] != 0);
   w = field(w, 8, 3, f[5]);
   w = field(w, 20, 3, f[9]);
   w = field(w, 14, 3, f[6]);
   w = field(w, 17, 3, f[7]);
   w = field(w, 11, 3, f[8]);
   w = field(w, 26, 3, f[10]);
   w = field(w, 29, 3, f[11]);
   return field(w, 23, 3, f[12]);
}

void gx2reg_depth_control_get(uint32_t f[GX2REG_DEPTH_FIELDS], uint32_t r)
{
   f[0]  = get(r, 1, 1);
   f[1]  = get(r, 2, 1);
   f[2]  = get(r, 4, 3);
   f[3]  = get(r, 0, 1);
   f[4]  = get(r, 7, 1);
   f[5]  = get(r, 8, 3);
   f[6]  = get(r, 14, 3);
   f[7]  = get(r, 17, 3);
   f[8]  = get(r, 11, 3);
   f[9]  = get(r, 20, 3);
   f[10] = get(r, 26, 3);
   f[11] = get(r, 29, 3);
   f[12] = get(r, 23, 3);
}

uint32_t gx2reg_depth_only(bool test, bool write, uint32_t func)
{
   return field(flag(flag(0, 1, test), 2, write), 4, 3, func);
}

void gx2reg_stencil_mask(uint32_t out[2], uint32_t compare_front,
      uint32_t write_front, uint32_t ref_front, uint32_t compare_back,
      uint32_t write_back, uint32_t ref_back)
{
   out[0] = field(field(field(0, 0, 8, ref_front), 8, 8, compare_front), 16,
         8, write_front);
   out[1] = field(field(field(0, 0, 8, ref_back), 8, 8, compare_back), 16,
         8, write_back);
}

uint32_t gx2reg_channel_masks(const uint32_t t[8])
{
   uint32_t m = 0;
   uint32_t i;
   for (i = 0; i < 8; i++)
      m |= (t[i] & 0xF) << (i * 4);
   return m;
}

void gx2reg_channel_masks_get(uint32_t t[8], uint32_t reg)
{
   uint32_t i;
   for (i = 0; i < 8; i++)
      t[i] = (reg >> (i * 4)) & 0xF;
}

uint32_t gx2reg_blend_control(uint32_t color_src, uint32_t color_dst,
      uint32_t color_func, uint32_t separate_alpha, uint32_t alpha_src,
      uint32_t alpha_dst, uint32_t alpha_func)
{
   uint32_t w = field(0, 0, 5, color_src);
   w = field(w, 8, 5, color_dst);
   w = field(w, 5, 3, color_func);
   w = field(w, 16, 5, alpha_src);
   w = field(w, 24, 5, alpha_dst);
   w = field(w, 21, 3, alpha_func);
   return flag(w, 29, separate_alpha != 0);
}

void gx2reg_blend_constant(uint32_t out[4], float r, float g, float b,
      float a)
{
   out[0] = bits_of(r);
   out[1] = bits_of(g);
   out[2] = bits_of(b);
   out[3] = bits_of(a);
}

/* v * 8 truncated, held to 0..0xFFFF */
static uint32_t eighths(float v)
{
   float f = v * 8.0f;
   if (!(f > 0.0f))
      return 0; /* negative, or not a number */
   if (f >= 65535.0f)
      return 0xFFFF;
   return (uint32_t)f;
}

uint32_t gx2reg_point_size(float width, float height)
{
   return field(field(0, 16, 16, eighths(width)), 0, 16, eighths(height));
}

uint32_t gx2reg_point_limits(float min_size, float max_size)
{
   return field(field(0, 0, 16, eighths(min_size)), 16, 16,
         eighths(max_size));
}

uint32_t gx2reg_fast_clear_vte(void)
{
   return flag(flag(0, 8, true), 9, true);
}

uint32_t gx2reg_fast_clear_clip(void)
{
   return flag(flag(flag(0, 16, true), 19, true), 22, true);
}

uint32_t gx2reg_normal_vte(void)
{
   uint32_t w = flag(flag(0, 1, true), 0, true);
   w = flag(flag(w, 3, true), 2, true);
   w = flag(flag(w, 5, true), 4, true);
   return flag(w, 10, true);
}
