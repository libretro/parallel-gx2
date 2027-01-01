/* The words GX2's state setters write (gx2_stw.h). C89. */

#include <retro_endianness.h>

#include "Cafe/HW/Latte/Core/LattePM4.h"
#include "gx2_regs.h"
#include "gx2_stw.h"

/* LattePM4.h's type 3 header, in C types */
#define PM4_T3(it, words) (0xC0000000u | ((uint32_t)(it) << 8) \
      | ((uint32_t)((words) - 1) << 16))

#define STAGE_UNITS 18

static uint32_t rd(const uint8_t *p, uint32_t at)
{
   return retro_get_unaligned_32be((void*)(p + at));
}

/* a run of context registers from the struct's words at a byte offset */
typedef struct
{
   uint16_t reg;
   uint8_t  at;
   uint8_t  count;
} run_t;

static const run_t runs[GX2W_KINDS][2] = {
   { {0xA104, 0x00, 1}, {0xA10E, 0x04, 1} },
   { {0xA202, 0x00, 1}, {0, 0, 0} },
   { {0xA205, 0x00, 1}, {0, 0, 0} },
   { {0xA380, 0x00, 4}, {0xA37F, 0x10, 1} },
   { {0xA10F, 0x00, 6}, {0, 0, 0} },
   { {0xA090, 0x00, 2}, {0, 0, 0} },
   { {0xA200, 0x00, 1}, {0, 0, 0} },
   { {0xA10C, 0x00, 1}, {0xA10D, 0x04, 1} },
   { {0xA08E, 0x00, 1}, {0, 0, 0} },
   { {0xA105, 0x00, 4}, {0, 0, 0} },
   { {0xA280, 0x00, 1}, {0, 0, 0} },
   { {0xA281, 0x00, 1}, {0, 0, 0} }
};

uint32_t gx2w_reg_words(uint32_t *out, uint32_t kind, const uint8_t *reg)
{
   uint32_t n = 0;
   uint32_t r;
   if (!reg || kind >= GX2W_KINDS)
      return 0;
   for (r = 0; r < 2 && runs[kind][r].count; r++)
   {
      const run_t *run = &runs[kind][r];
      uint32_t i;
      out[n++] = PM4_T3(IT_SET_CONTEXT_REG, 1 + run->count);
      out[n++] = run->reg - 0xA000u;
      for (i = 0; i < run->count; i++)
         out[n++] = rd(reg, run->at + i * 4);
   }
   return n;
}

uint32_t gx2w_blend_words(uint32_t *out, const uint8_t *reg)
{
   uint32_t index;
   if (!reg)
      return 0;
   index = rd(reg, 0);
   /* a target past the eight would set other context registers */
   if (index >= 8)
      return 0;
   return gx2w_ctx_words(out, 0xA1E0 + index, rd(reg, 4));
}

uint32_t gx2w_ctx_words(uint32_t *out, uint32_t reg, uint32_t value)
{
   out[0] = PM4_T3(IT_SET_CONTEXT_REG, 2);
   out[1] = reg - 0xA000u;
   out[2] = value;
   return 3;
}

uint32_t gx2w_special_words(uint32_t *out, uint32_t state, uint32_t enabled)
{
   if (state == 0)
   {
      /* fast clear */
      uint32_t n = gx2w_ctx_words(out, 0xA206,
            enabled ? gx2reg_fast_clear_vte() : gx2reg_normal_vte());
      return n + gx2w_ctx_words(out + n, 0xA204, enabled
            ? gx2reg_fast_clear_clip() : gx2reg_clip_control(1, 1, 0));
   }
   if (state == 1)
      return 0; /* HiZ fast clear: flags to special state 0 still to do */
   out[0] = PM4_T3(IT_HLE_SPECIAL_STATE, 2);
   out[1] = state;
   out[2] = enabled;
   return 3;
}

uint32_t gx2w_texture_words(uint32_t *out, const uint8_t *tex,
      uint32_t stage, uint32_t unit, uint32_t image_phys, uint32_t mip_phys)
{
   static const uint16_t bases[3] = { 0xE000, 0xE460, 0xE930 };
   if (!tex || stage > 2 || unit >= STAGE_UNITS)
      return 0;
   out[0] = PM4_T3(IT_SET_RESOURCE, 8);
   out[1] = bases[stage] + unit * 7 - 0xE000u;
   out[2] = rd(tex, 0x88);
   out[3] = rd(tex, 0x8C);
   out[4] = image_phys >> 8;
   out[5] = mip_phys >> 8;
   out[6] = rd(tex, 0x90);
   out[7] = rd(tex, 0x94);
   out[8] = rd(tex, 0x98);
   return 9;
}

uint32_t gx2w_sampler_words(uint32_t *out, const uint8_t *sampler,
      uint32_t stage, uint32_t index)
{
   if (!sampler || stage > 2 || index >= STAGE_UNITS)
      return 0;
   out[0] = PM4_T3(IT_SET_SAMPLER, 4);
   out[1] = (stage * STAGE_UNITS + index) * 3;
   out[2] = rd(sampler, 0);
   out[3] = rd(sampler, 4);
   out[4] = rd(sampler, 8);
   return 5;
}

uint32_t gx2w_border_words(uint32_t *out, uint32_t stage, uint32_t index,
      const uint32_t *rgba)
{
   if (stage > 2 || index >= STAGE_UNITS)
      return 0;
   out[0] = PM4_T3(IT_SET_CONFIG_REG, 5);
   out[1] = 0x2900 + stage * 0x80 + index * 4 - 0x2000u;
   out[2] = rgba[0];
   out[3] = rgba[1];
   out[4] = rgba[2];
   out[5] = rgba[3];
   return 6;
}
