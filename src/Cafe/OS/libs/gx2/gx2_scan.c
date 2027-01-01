/* GX2's scan buffers, semaphores, fences and time stamps (gx2_scan.h).
 * C89. */

#include <retro_endianness.h>

#include "Cafe/HW/Latte/Core/LattePM4.h"
#include "gx2_scan.h"

/* LattePM4.h's type 3 header, in C types */
#define PM4_T3(it, words) (0xC0000000u | ((uint32_t)(it) << 8) \
      | ((uint32_t)((words) - 1) << 16))

#define TV_720  3
#define TV_720I 4

static uint32_t rd(const uint8_t *p, uint32_t at)
{
   return retro_get_unaligned_32be((void*)(p + at));
}

void gx2v_tv_res(uint32_t mode, uint32_t *width, uint32_t *height)
{
   static const uint16_t res[GX2V_TV_MODES][2] = {
      {0, 0}, {640, 480}, {854, 480}, {1280, 720}, {1280, 720}, {1920, 1080}
   };
   if (mode >= GX2V_TV_MODES)
      mode = 0;
   *width  = res[mode][0];
   *height = res[mode][1];
}

void gx2v_drc_res(int32_t mode, uint32_t *width, uint32_t *height)
{
   *width  = mode > 0 ? 854 : 0;
   *height = mode > 0 ? 480 : 0;
}

/* the padding up to the next multiple of alignment; none for no alignment */
static uint32_t padding(uint32_t size, uint32_t alignment)
{
   if (alignment == 0)
      return 0;
   return (alignment - size % alignment) % alignment;
}

uint32_t gx2v_tv_size(uint32_t mode, uint32_t image_size, uint32_t alignment,
      uint32_t buffering)
{
   uint32_t pad = padding(image_size, alignment);
   if (mode >= GX2V_TV_MODES)
      mode = 0; /* as none */
   if (mode < TV_720)
      buffering = 4;
   buffering *= mode == TV_720I ? 2 : 1;
   return (image_size + pad) * buffering - pad;
}

uint32_t gx2v_drc_size(uint32_t image_size, uint32_t alignment,
      uint32_t buffering)
{
   uint32_t pad = padding(image_size, alignment);
   return (image_size + pad) * buffering - pad;
}

uint32_t gx2v_copy_words(uint32_t *out, const uint8_t *cb, uint32_t phys,
      uint32_t target)
{
   out[0] = PM4_T3(IT_HLE_COPY_COLORBUFFER_TO_SCANBUFFER, 9);
   out[1] = phys;
   out[2] = rd(cb, 0x04); /* width */
   out[3] = rd(cb, 0x08); /* height */
   out[4] = rd(cb, 0x3C); /* pitch */
   out[5] = rd(cb, 0x30); /* tile mode */
   out[6] = rd(cb, 0x34); /* swizzle */
   out[7] = rd(cb, 0x78); /* first slice */
   out[8] = rd(cb, 0x14); /* format */
   out[9] = target;
   return GX2V_COPY_WORDS;
}

uint32_t gx2v_swap_words(uint32_t *out)
{
   out[0] = PM4_T3(IT_HLE_REQUEST_SWAP_BUFFERS, 1);
   out[1] = 0;
   out[2] = PM4_T3(IT_HLE_TRIGGER_SCANBUFFER_SWAP, 1);
   out[3] = 0;
   return GX2V_SWAP_WORDS;
}

uint32_t gx2v_semaphore_words(uint32_t *out, uint32_t phys, int32_t mode)
{
   if (mode != 0 && mode != 1)
      return 0;
   out[0] = PM4_T3(IT_MEM_SEMAPHORE, 2);
   out[1] = phys;
   /* SEM_SEL wait 7, signal 6; WAIT_ON_SIGNAL */
   out[2] = ((uint32_t)(mode == 0 ? 7 : 6) << 29) | 0x1000;
   return GX2V_SEM_WORDS;
}

uint32_t gx2v_fence_words(uint32_t *out, uint32_t phys, uint32_t mask,
      uint32_t compare_op, uint32_t value)
{
   static const uint8_t ops[8] = { 0x7, 0x1, 0x3, 0x2, 0x6, 0x4, 0x5, 0x0 };
   out[0] = PM4_T3(IT_WAIT_REG_MEM, 6);
   out[1] = (uint32_t)ops[compare_op & 7] | 0x10; /* memory */
   out[2] = phys | 2;
   out[3] = 0;
   out[4] = value;
   out[5] = mask;
   out[6] = 0xA;
   return GX2V_FENCE_WORDS;
}

static uint32_t mem_write(uint32_t *out, uint32_t phys, uint32_t hi,
      uint32_t lo)
{
   out[0] = PM4_T3(IT_MEM_WRITE, 4);
   out[1] = phys | 2;
   out[2] = 0; /* a 64-bit write */
   out[3] = lo;
   out[4] = hi;
   return 5;
}

static uint32_t bottom_cb(uint32_t *out, uint32_t phys, uint32_t hi,
      uint32_t lo)
{
   out[0] = PM4_T3(IT_HLE_BOTTOM_OF_PIPE_CB, 3);
   out[1] = phys;
   out[2] = lo;
   out[3] = hi;
   return 4;
}

uint32_t gx2v_stamp_words(uint32_t *out, uint32_t phys, uint32_t hi,
      uint32_t lo, uint32_t event_type, int interrupt)
{
   uint32_t n = 0;
   if (event_type == 1)
      /* bottom: the callback writes the value where it is asked for */
      return interrupt ? bottom_cb(out, phys, hi, lo)
         : mem_write(out, phys, hi, lo);
   if (event_type > 2)
      return 0;
   n = mem_write(out, phys, hi, lo);
   if (interrupt)
   {
      out[n++] = event_type == 0 ? 0x0000304Au : 0x0000304Bu;
      out[n++] = 0x40000000u;
      if (event_type == 2)
         n += bottom_cb(out + n, phys, hi, lo);
   }
   return n;
}
