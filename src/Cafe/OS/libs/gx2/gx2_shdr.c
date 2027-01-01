/* The words GX2's shader setters write (gx2_shdr.h). C89. */

#include <retro_endianness.h>

#include "Cafe/HW/Latte/Core/LattePM4.h"
#include "gx2_shdr.h"

/* LattePM4.h's type 3 header, in C types */
#define PM4_T3(it, words) (0xC0000000u | ((uint32_t)(it) << 8) \
      | ((uint32_t)((words) - 1) << 16))

#define CTX(reg) ((uint32_t)(reg) - 0xA000u)

static uint32_t rd(const uint8_t *p, uint32_t at)
{
   return retro_get_unaligned_32be((void*)(p + at));
}

/* a register field cleared and set, the value not masked (LatteReg.h) */
static uint32_t field(uint32_t reg, uint32_t at, uint32_t bits, uint32_t v)
{
   reg &= ~((((uint32_t)1 << bits) - 1) << at);
   return reg | (v << at);
}

/* a program's address and size: its pointer and size, else its GX2R
 * buffer's (element size at +4, count at +8, pointer at +12) */
static uint32_t program(const uint8_t *s, uint32_t ptr_at, uint32_t size_at,
      uint32_t rbuf_at, uint32_t *size)
{
   uint32_t ptr = rd(s, ptr_at);
   if (ptr)
   {
      *size = rd(s, size_at);
      return ptr;
   }
   *size = rd(s, rbuf_at + 4) * rd(s, rbuf_at + 8);
   return rd(s, rbuf_at + 12);
}

uint32_t gx2sh_vs_program(const uint8_t *vs, uint32_t *size)
{
   return program(vs, 0xD4, 0xD0, 0x124, size);
}

uint32_t gx2sh_ps_program(const uint8_t *ps, uint32_t *size)
{
   return program(ps, 0xA8, 0xA4, 0xD8, size);
}

uint32_t gx2sh_gs_program(const uint8_t *gs, uint32_t *size)
{
   return program(gs, 0x50, 0x4C, 0xA0, size);
}

uint32_t gx2sh_gs_copy_program(const uint8_t *gs, uint32_t *size)
{
   return program(gs, 0x58, 0x54, 0xB0, size);
}

uint32_t gx2sh_cs_program(const uint8_t *cs, uint32_t *size)
{
   return program(cs, 0x34, 0x30, 0x74, size);
}

/* one context register */
static uint32_t reg1(uint32_t *out, uint32_t reg, uint32_t v)
{
   out[0] = PM4_T3(IT_SET_CONTEXT_REG, 2);
   out[1] = CTX(reg);
   out[2] = v;
   return 3;
}

/* a program start: address, size, two ring sizes and its resources */
static uint32_t start(uint32_t *out, uint32_t reg, uint32_t phys,
      uint32_t size, uint32_t ring, uint32_t resources)
{
   out[0] = PM4_T3(IT_SET_CONTEXT_REG, 6);
   out[1] = CTX(reg);
   out[2] = phys >> 8;
   out[3] = size >> 3;
   out[4] = ring;
   out[5] = ring;
   out[6] = resources;
   return 7;
}

/* a run of context registers from a guest table */
static uint32_t run(uint32_t *out, uint32_t reg, const uint8_t *table,
      uint32_t n)
{
   uint32_t i;
   out[0] = PM4_T3(IT_SET_CONTEXT_REG, 1 + n);
   out[1] = CTX(reg);
   for (i = 0; i < n; i++)
      out[2 + i] = rd(table, i * 4);
   return 2 + n;
}

/* the four stream out vertex strides, in words */
static uint32_t strides(uint32_t *out, const uint8_t *s)
{
   static const uint32_t regs[4] = { 0xA2B5, 0xA2B9, 0xA2BD, 0xA2C1 };
   uint32_t n = 0;
   uint32_t i;
   for (i = 0; i < 4; i++)
      n += reg1(out + n, regs[i], rd(s, i * 4) >> 2);
   return n;
}

uint32_t gx2sh_fs_words(uint32_t *out, const uint8_t *fs)
{
   /* the fetch shader's address is the guest's, as the GPU takes it */
   uint32_t n = start(out, 0xA225, rd(fs, 0x0C), rd(fs, 0x08), 0x10000,
         rd(fs, 0x04));
   out[n++] = PM4_T3(IT_SET_CONTEXT_REG, 3);
   out[n++] = CTX(0xA2A8);
   out[n++] = rd(fs, 0x18);
   out[n++] = rd(fs, 0x1C);
   return n;
}

uint32_t gx2sh_vs_words(uint32_t *out, const uint8_t *vs, uint32_t phys)
{
   uint32_t size;
   uint32_t n   = 0;
   uint32_t ids = rd(vs, 0x0C);
   uint32_t sem = rd(vs, 0x40);
   gx2sh_vs_program(vs, &size);
   if (ids > 10)
      ids = 10;
   if (rd(vs, 0xD8) == 2)
      /* geometry mode: the vertex shader runs as the ES */
      n += start(out, 0xA220, phys, size, 0x100000, rd(vs, 0x00));
   else
   {
      n += start(out, 0xA216, phys, size, 0x100000, rd(vs, 0x00));
      n += reg1(out + n, 0xA2A1, rd(vs, 0x04));
      n += reg1(out + n, 0xA1B1, rd(vs, 0x08));
      n += reg1(out + n, 0xA207, rd(vs, 0x38));
      n += run(out + n, 0xA185, vs + 0x10, ids);
      if (rd(vs, 0x110) != 0)
         n += strides(out + n, vs + 0x114);
   }
   if (sem > 0)
   {
      n += reg1(out + n, 0xA238, 0xFFFFFFFFu);
      if (sem > 32)
         sem = 32;
      n += run(out + n, 0xA0E0, vs + 0x44, sem);
   }
   return n;
}

uint32_t gx2sh_ps_words(uint32_t *out, const uint8_t *ps, uint32_t phys)
{
   uint32_t size;
   uint32_t n      = 0;
   uint32_t inputs = rd(ps, 4 * 4);
   gx2sh_ps_program(ps, &size);
   if (inputs > 0x20)
      inputs = 0x20;
   n += start(out, 0xA210, phys, size, 0x100000, rd(ps, 0));
   n += run(out + n, 0xA1B3, ps + 2 * 4, 2);
   n += run(out + n, 0xA191, ps + 5 * 4, inputs);
   n += reg1(out + n, 0xA08F, rd(ps, 37 * 4));
   n += reg1(out + n, 0xA1E8, rd(ps, 38 * 4));
   n += reg1(out + n, 0xA203, rd(ps, 39 * 4));
   n += reg1(out + n, 0xA1B6, rd(ps, 40 * 4));
   return n;
}

uint32_t gx2sh_gs_words(uint32_t *out, const uint8_t *gs, uint32_t phys,
      uint32_t copy_phys)
{
   uint32_t size;
   uint32_t copy_size;
   uint32_t n   = 0;
   uint32_t ids = rd(gs, 7 * 4);
   gx2sh_gs_program(gs, &size);
   gx2sh_gs_copy_program(gs, &copy_size);
   if (ids > 10)
      ids = 10;
   n += start(out, 0xA21B, phys, size, 0x100000, rd(gs, 0));
   n += reg1(out + n, 0xA29B, rd(gs, 1 * 4));
   n += reg1(out + n, 0xA290, rd(gs, 2 * 4));
   n += reg1(out + n, 0xA21F, rd(gs, 0));
   n += reg1(out + n, 0xA232, rd(gs, 5 * 4));
   if (rd(gs, 0x8C) != 0)
      n += strides(out + n, gs + 0x90);
   n += reg1(out + n, 0xA2C8, rd(gs, 18 * 4));
   /* the copy shader runs as the VS */
   n += start(out + n, 0xA216, copy_phys, copy_size, 0x100000, rd(gs, 4 * 4));
   n += reg1(out + n, 0xA207, rd(gs, 3 * 4));
   if (ids != 0)
      n += run(out + n, 0xA185, gs + 8 * 4, ids);
   n += reg1(out + n, 0xA1B1, rd(gs, 6 * 4));
   n += reg1(out + n, 0xA22B, rd(gs, 0x88) & 0x7FFF);
   return n;
}

uint32_t gx2sh_cs_words(uint32_t *out, const uint8_t *cs, uint32_t phys)
{
   uint32_t size;
   gx2sh_cs_program(cs, &size);
   return start(out, 0xA220, phys, size, 0x100000, rd(cs, 0));
}

uint32_t gx2sh_mode_words(uint32_t *out, uint32_t mode,
      uint32_t gprs_vs, uint32_t stack_vs, uint32_t gprs_gs,
      uint32_t stack_gs, uint32_t gprs_ps, uint32_t stack_ps,
      int thread_grouping)
{
   uint32_t n        = 0;
   int      geometry = mode == 2;
   int      compute  = mode == 3;
   uint32_t config   = 0;
   uint32_t gpr1     = 0;
   uint32_t gpr2     = 0;
   uint32_t stack1   = 0;
   uint32_t stack2   = 0;
   uint32_t threads  = 0x04043088u;
   if (mode > 3)
      return 0;
   if (!geometry)
   {
      /* geometry mode sets VGT_GS_MODE in GX2SetGeometryShader */
      uint32_t gs_mode = 0;
      if (compute)
      {
         gs_mode = field(gs_mode, 0, 2, 3);  /* SCENARIO_G */
         gs_mode = field(gs_mode, 14, 2, 3); /* compute on */
         gs_mode |= (uint32_t)1 << 17;       /* partial thread at EOI */
      }
      n += reg1(out + n, 0xA290, gs_mode);
   }
   if (mode == 0)
      config |= (uint32_t)1 << 2;            /* DX9 constants */
   config |= (uint32_t)1 << 3;               /* prefer vector ALU */
   config = field(config, 24, 2, compute ? 0 : 3);
   config = field(config, 26, 2, compute ? 1 : 2);
   config = field(config, 28, 2, compute ? 2 : 1);
   config = field(config, 30, 2, compute ? 3 : 0);
   if (compute)
   {
      threads = 0xBD010101u;
      gpr2    = field(gpr2, 8, 8, 0xF8);
      stack2  = field(stack2, 16, 12, 0x100);
   }
   else
   {
      gpr1   = field(gpr1, 0, 8, gprs_ps);
      stack1 = field(stack1, 0, 12, stack_ps);
      if (geometry)
      {
         /* the VS runs as the ES and the VS runs the copy shader */
         gpr1    = field(gpr1, 8, 8, 0x40);
         gpr2    = field(gpr2, 0, 8, gprs_gs);
         gpr2    = field(gpr2, 8, 8, gprs_vs);
         stack2  = field(stack2, 0, 12, stack_gs);
         stack2  = field(stack2, 16, 12, stack_vs);
         threads = 0x1C08207Cu;
      }
      else
      {
         gpr1   = field(gpr1, 8, 8, gprs_vs);
         stack1 = field(stack1, 16, 12, stack_vs);
      }
   }
   out[n++] = PM4_T3(IT_SET_CONFIG_REG, 7);
   out[n++] = 0x2300 - 0x2000;               /* SQ_CONFIG */
   out[n++] = config;
   out[n++] = gpr1 | 0x40000000u;
   out[n++] = gpr2;
   out[n++] = threads;
   out[n++] = stack1;
   out[n++] = stack2;
   if (compute)
   {
      out[n++] = PM4_T3(IT_SET_CONFIG_REG, 5);
      out[n++] = 0x2310 - 0x2000;            /* SQ_ESGS_RING_BASE */
      out[n++] = 0;
      out[n++] = 0xFFFFFF;
      out[n++] = 0;
      out[n++] = 0xFFFFFF;
      n += reg1(out + n, 0xA22A, 0);
      n += reg1(out + n, 0xA22B, 1);
      n += reg1(out + n, 0xA2AC, 0);
   }
   else if (thread_grouping)
   {
      out[n++] = PM4_T3(IT_SET_ALL_CONTEXTS, 2);
      out[n++] = CTX(0xA1B2);                /* SPI_THREAD_GROUPING */
      out[n++] = 1;
   }
   return n;
}

uint32_t gx2sh_ureg_count(uint32_t base, uint32_t offset, uint32_t size,
      int *skip)
{
   uint32_t room;
   *skip = (offset & 0x8000) != 0;
   if (*skip)
      return 0;
   size &= ~3u;
   /* past the 0x800 ALU constants there are other registers */
   room = base + offset < 0x800 ? 0x800 - base - offset : 0;
   return size < room ? size : (room & ~3u);
}

uint32_t gx2sh_ublock_words(uint32_t *out, uint32_t reg_base, uint32_t index,
      uint32_t phys, uint32_t size)
{
   if (index >= 16)
      return 0;
   out[0] = PM4_T3(IT_SET_RESOURCE, 8);
   out[1] = reg_base + index * 7;
   out[2] = phys;
   /* the last byte (a block of nothing wraps to a size of 0 again) */
   out[3] = size - 1;
   out[4] = 0;
   out[5] = 1;
   out[6] = 0;
   out[7] = 0;
   out[8] = 0xC0000000u;
   return 9;
}
