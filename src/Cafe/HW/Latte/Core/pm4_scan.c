/* The read ahead of a command buffer (pm4_scan.h). C89. */

#include <string.h>

#include <retro_endianness.h>

#include "LattePM4.h"
#include "pm4_scan.h"

#define BE(w) retro_be_to_cpu32(w)

/* a register range written, as LatteCP_itSetRegistersGeneric writes it */
static void write_regs(pm4_scan_t *scan, uint32_t base, const uint32_t *data,
      uint32_t n)
{
   uint32_t start;
   uint32_t count;
   uint32_t i;
   if (n < 1)
      return;
   start = base + BE(data[0]);
   count = n - 1;
   if (start >= PM4_MAX_REGISTER || count > PM4_MAX_REGISTER - start)
      return;
   for (i = 0; i < count; i++)
      scan->regs[start + i] = BE(data[1 + i]);
   /* the command processor's one special range */
   if (base == LATTE_REG_BASE_CONTEXT && start <= PM4_VTX_SEMANTIC_CLEAR
         && start + count >= PM4_VTX_SEMANTIC_CLEAR)
   {
      for (i = 0; i < 32; i++)
         scan->regs[PM4_VTX_SEMANTIC_0 + i] = 0xFF;
   }
}

/* registers loaded from guest memory, as LatteCP_itLoadReg loads them */
static bool load_regs(pm4_scan_t *scan, uint32_t base, const uint32_t *data,
      uint32_t n)
{
   uint32_t mem;
   uint32_t entries;
   uint32_t e;
   if (n < 2 || (n & 1) != 0)
      return true;
   mem     = BE(data[0]);
   entries = (n - 2) / 2;
   for (e = 0; e < entries; e++)
   {
      uint32_t start = base + BE(data[2 + e * 2]);
      uint32_t count = BE(data[3 + e * 2]);
      const uint32_t *src = NULL;
      uint32_t i;
      if (start >= PM4_MAX_REGISTER || count > PM4_MAX_REGISTER - start)
         return false;
      if (count)
      {
         src = scan->map(scan->ctx, mem, count);
         if (!src)
            return false;
      }
      for (i = 0; i < count; i++)
         scan->regs[start + i] = retro_get_unaligned_32be((void*)(src + i));
      mem += count * 4;
   }
   return true;
}

/* a 64-bit little-endian semaphore count in guest memory, as
 * LatteCP_itMemSemaphore reads it */
static bool semaphore_count(pm4_scan_t *scan, uint32_t addr, uint64_t *count)
{
   const uint8_t *b = (const uint8_t*)scan->map(scan->ctx, addr, 2);
   int i;
   if (!b)
      return false;
   *count = 0;
   for (i = 7; i >= 0; i--)
      *count = (*count << 8) | b[i];
   return true;
}

bool pm4_wait_passes(uint32_t compare_op, uint32_t value, uint32_t reference)
{
   switch (compare_op & 7)
   {
      case 1: return value < reference;
      case 2: return value <= reference;
      case 3: return value == reference;
      case 4: return value != reference;
      case 5: return value >= reference;
      case 6: return value > reference;
      default: return true; /* always, and never (passed there too) */
   }
}

/* whether the command processor would pass this wait now */
static bool wait_passed(pm4_scan_t *scan, uint32_t it, const uint32_t *data,
      uint32_t n)
{
   if (it == IT_WAIT_REG_MEM)
   {
      uint32_t word0;
      const uint32_t *fence;
      if (n < 5)
         return false;
      word0 = BE(data[0]);
      if ((word0 & 0x10) == 0)
         return true; /* a register's: not waited on */
      fence = scan->map(scan->ctx, BE(data[1]) & ~3u, 1);
      return fence && pm4_wait_passes(word0 & 7, BE(fence[0]) & BE(data[4]),
            BE(data[3]));
   }
   if (it == IT_MEM_SEMAPHORE)
   {
      uint32_t signal;
      uint64_t count;
      if (n < 2)
         return false;
      signal = (BE(data[1]) >> 29) & 7;
      if (signal == 6)
         return true; /* a signal: never waits */
      if (signal != 7 || !semaphore_count(scan, BE(data[0]), &count)
            || count <= scan->semaphore_waits)
         return false;
      scan->semaphore_waits++;
      return true;
   }
   return false; /* a flip, a sync with the asynchronous commands */
}

typedef struct
{
   const uint32_t *cmd;
   const uint32_t *end;
} frame_t;

void pm4_scan(pm4_scan_t *scan, const uint32_t *words, uint32_t count)
{
   frame_t stack[8];
   uint32_t max_depth = scan->max_depth < 7 ? scan->max_depth : 7;
   uint32_t depth     = 0;
   uint32_t packets   = 0;
   scan->draws  = 0;
   scan->called = 0;
   scan->end    = PM4_END_DONE;
   stack[0].cmd = words;
   stack[0].end = words + count;
   for (;;)
   {
      frame_t *f = &stack[depth];
      uint32_t header;
      uint32_t type;
      uint32_t it;
      uint32_t n;
      const uint32_t *data;
      if (f->cmd >= f->end)
      {
         if (depth == 0)
            return;
         if (--depth == 0)
            scan->called++;
         continue;
      }
      if (++packets > scan->max_packets)
      {
         scan->end = PM4_END_LIMIT;
         return;
      }
      header = BE(*f->cmd++);
      type   = (header >> 30) & 3;
      if (type == 2)
         continue; /* filler */
      if (type == 0)
      {
         /* the two register writes the command processor takes */
         uint32_t reg = header & 0xFFFF;
         n = ((header >> 16) & 0x3FFF) + 1;
         if ((reg != 0x304A && reg != 0x304B)
               || n > (uint32_t)(f->end - f->cmd))
         {
            scan->end = PM4_END_UNREADABLE;
            return;
         }
         f->cmd += n;
         continue;
      }
      if (type != 3)
      {
         scan->end = PM4_END_UNREADABLE;
         return;
      }
      it = (header >> 8) & 0xFF;
      n  = ((header >> 16) & 0x3FFF) + 1;
      if (n > (uint32_t)(f->end - f->cmd))
      {
         scan->end = PM4_END_UNREADABLE;
         return;
      }
      data    = f->cmd;
      f->cmd += n;
      switch (it)
      {
         case IT_SET_CONTEXT_REG:
         case IT_SET_ALL_CONTEXTS:
            write_regs(scan, LATTE_REG_BASE_CONTEXT, data, n);
            break;
         case IT_SET_RESOURCE:
            write_regs(scan, LATTE_REG_BASE_RESOURCE, data, n);
            break;
         case IT_SET_ALU_CONST:
            write_regs(scan, LATTE_REG_BASE_ALU_CONST, data, n);
            break;
         case IT_SET_CTL_CONST:
            write_regs(scan, PM4_VTX_BASE_VTX_LOC, data, n);
            break;
         case IT_SET_SAMPLER:
            write_regs(scan, LATTE_REG_BASE_SAMPLER, data, n);
            break;
         case IT_SET_CONFIG_REG:
            write_regs(scan, LATTE_REG_BASE_CONFIG, data, n);
            break;
         case IT_LOAD_CONFIG_REG:
         case IT_LOAD_CONTEXT_REG:
         case IT_LOAD_ALU_CONST:
         case IT_LOAD_LOOP_CONST:
         case IT_LOAD_RESOURCE:
         case IT_LOAD_SAMPLER:
            {
               uint32_t base = it == IT_LOAD_CONFIG_REG ? LATTE_REG_BASE_CONFIG
                  : it == IT_LOAD_CONTEXT_REG ? LATTE_REG_BASE_CONTEXT
                  : it == IT_LOAD_ALU_CONST ? LATTE_REG_BASE_ALU_CONST
                  : it == IT_LOAD_LOOP_CONST ? LATTE_REG_BASE_LOOP_CONST
                  : it == IT_LOAD_RESOURCE ? LATTE_REG_BASE_RESOURCE
                  : LATTE_REG_BASE_SAMPLER;
               if (!load_regs(scan, base, data, n))
               {
                  scan->end = PM4_END_UNREADABLE;
                  return;
               }
            }
            break;
         case IT_INDIRECT_BUFFER_PRIV:
            {
               uint32_t addr;
               uint32_t size;
               const uint32_t *sub;
               if (n < 3)
                  break;
               addr = BE(data[0]);
               size = BE(data[2]);
               if (size == 0)
                  break;
               if (depth >= max_depth)
               {
                  scan->end = PM4_END_LIMIT;
                  return;
               }
               sub = scan->map(scan->ctx, addr, size);
               if (!sub)
               {
                  scan->end = PM4_END_UNREADABLE;
                  return;
               }
               depth++;
               stack[depth].cmd = sub;
               stack[depth].end = sub + size;
            }
            break;
         case IT_DRAW_INDEX_2:
         case IT_DRAW_INDEX_AUTO:
         case IT_DRAW_INDEX_IMMD:
            scan->draws++;
            if (!scan->on_draw(scan->ctx, scan->regs))
            {
               scan->end = PM4_END_STOPPED;
               return;
            }
            break;
         case IT_WAIT_REG_MEM:
         case IT_MEM_SEMAPHORE:
         case IT_HLE_WAIT_FOR_FLIP:
         case IT_HLE_SYNC_ASYNC_OPERATIONS:
            /* what follows may be written only once this is passed: read
             * on only where the command processor would pass it now */
            if (wait_passed(scan, it, data, n))
               break;
            scan->end = PM4_END_WAITED;
            return;
         default:
            /* the rest writes no register the reader keeps */
            break;
      }
   }
}

uint32_t pm4_whole_packets(const uint32_t *words, uint32_t count,
      uint32_t *calls)
{
   uint32_t at = 0;
   *calls = 0;
   while (at < count)
   {
      uint32_t header = BE(words[at]);
      uint32_t type   = (header >> 30) & 3;
      uint32_t size   = 1;
      if (type == 0 || type == 3)
         size += ((header >> 16) & 0x3FFF) + 1;
      if (size > count - at)
         break;
      if (type == 3 && ((header >> 8) & 0xFF) == IT_INDIRECT_BUFFER_PRIV)
         (*calls)++;
      at += size;
   }
   return at;
}

typedef struct
{
   uint32_t start;
   uint32_t count;
} range_t;

#define TEX_RANGE (18 * 7)

/* the registers each kind of shader's decompile and its hashes read */
static const range_t pixel_inputs[] = {
   {0xA08F, 1},  /* CB_SHADER_MASK */
   {0xA104, 1},  /* SX_ALPHA_TEST_CONTROL */
   {0xA185, 10}, /* SPI_VS_OUT_ID_0 */
   {0xA191, 32}, /* SPI_PS_INPUT_CNTL_0 */
   {0xA1B3, 3},  /* SPI_PS_IN_CONTROL_0, _1, SPI_INTERP_CONTROL_0 */
   {0xA1E8, 1},  /* CB_SHADER_CONTROL */
   {0xA203, 4},  /* DB_SHADER_CONTROL, PA_CL_CLIP_CNTL, PA_CL_VTE_CNTL */
   {0xA210, 6},  /* SQ_PGM_START_PS: size, resources, exports */
   {0xA290, 1},  /* VGT_GS_MODE */
   {0xA29B, 1},  /* VGT_GS_OUT_PRIM_TYPE */
   {0xA2AC, 1},  /* VGT_STRMOUT_EN */
   {0x2256, 1},  /* VGT_PRIMITIVE_TYPE */
   {0xE000, TEX_RANGE} /* SQ_TEX_RESOURCE_WORD0_N_PS */
};
static const range_t vertex_inputs[] = {
   {0xA0E0, 32}, /* SQ_VTX_SEMANTIC_0 */
   {0xA08F, 1},
   {0xA104, 1},
   {0xA185, 10},
   {0xA191, 32}, /* the PS input table the vertex shader writes for */
   {0xA1B1, 1},  /* SPI_VS_OUT_CONFIG */
   {0xA1B3, 3},
   {0xA1E8, 1},
   {0xA203, 5},  /* ... PA_CL_VS_OUT_CNTL */
   {0xA216, 5},  /* SQ_PGM_START_VS: size, resources */
   {0xA225, 5},  /* SQ_PGM_START_FS: the fetch shader's */
   {0xA22B, 1},  /* SQ_GSVS_RING_ITEMSIZE */
   {0xA232, 1},  /* SQ_GS_VERT_ITEMSIZE */
   {0xA290, 1},
   {0xA29B, 1},
   {0xA2A1, 1},  /* VGT_PRIMITIVEID_EN */
   {0xA2A8, 2},  /* VGT_INSTANCE_STEP_RATE_0: the fetch shader's parse */
   {0xA2AC, 1},
   {0xA2B5, 13}, /* VGT_STRMOUT_VTX_STRIDE_0: the four, four apart */
   {0x2256, 1},
   {0xE460, TEX_RANGE} /* SQ_TEX_RESOURCE_WORD0_N_VS */
};
static const range_t geometry_inputs[] = {
   {0xA08F, 1},
   {0xA104, 1},
   {0xA185, 10},
   {0xA191, 32},
   {0xA1B1, 1},
   {0xA1B3, 3},
   {0xA1E8, 1},
   {0xA203, 5},
   {0xA216, 5},  /* the copy shader's */
   {0xA21B, 5},  /* SQ_PGM_START_GS: size, resources */
   {0xA22B, 1},
   {0xA232, 1},
   {0xA290, 1},
   {0xA29B, 1},
   {0xA2A1, 1},
   {0xA2AC, 1},
   {0xA2B5, 13},
   {0x2256, 1},
   {0xE930, TEX_RANGE} /* SQ_TEX_RESOURCE_WORD0_N_GS */
};

#define N_OF(a) ((uint32_t)(sizeof(a) / sizeof((a)[0])))

static uint64_t digest(const uint32_t *regs, const range_t *ranges,
      uint32_t n)
{
   uint64_t h = ((uint64_t)0xcbf29ce4 << 32) | 0x84222325;
   const uint64_t prime = ((uint64_t)0x100 << 32) | 0x000001b3;
   uint32_t r;
   for (r = 0; r < n; r++)
   {
      const uint32_t *p   = regs + ranges[r].start;
      const uint32_t *end = p + ranges[r].count;
      for (; p < end; p++)
      {
         h ^= *p;
         h *= prime;
         h ^= h >> 29;
      }
   }
   return h;
}

uint64_t pm4_pixel_inputs(const uint32_t *regs)
{
   return digest(regs, pixel_inputs, N_OF(pixel_inputs));
}

uint64_t pm4_vertex_inputs(const uint32_t *regs)
{
   return digest(regs, vertex_inputs, N_OF(vertex_inputs));
}

uint64_t pm4_geometry_inputs(const uint32_t *regs)
{
   return digest(regs, geometry_inputs, N_OF(geometry_inputs));
}

void pm4_copy_inputs(int kind, uint32_t *to, const uint32_t *from)
{
   const range_t *ranges = geometry_inputs;
   uint32_t n            = N_OF(geometry_inputs);
   uint32_t r;
   if (kind == PM4_INPUTS_PIXEL)
   {
      ranges = pixel_inputs;
      n      = N_OF(pixel_inputs);
   }
   else if (kind == PM4_INPUTS_VERTEX)
   {
      ranges = vertex_inputs;
      n      = N_OF(vertex_inputs);
   }
   for (r = 0; r < n; r++)
      memcpy(to + ranges[r].start, from + ranges[r].start,
            ranges[r].count * sizeof(uint32_t));
}
