/* GX2's init arguments, cache invalidation and context state restore
 * (gx2_sync.h). C89. */

#include <retro_endianness.h>

#include "Cafe/HW/Latte/Core/LattePM4.h"
#include "gx2_sync.h"

/* LattePM4.h's type 3 header, in C types */
#define PM4_T3(it, words) (0xC0000000u | ((uint32_t)(it) << 8) \
      | ((uint32_t)((words) - 1) << 16))

uint32_t gx2m_init_args(const uint8_t *args, uint32_t *pool_base,
      uint32_t *pool_size, uint32_t *unknown)
{
   uint32_t at = 0;
   *unknown = 0;
   while (at < GX2M_INIT_ARGS_MAX)
   {
      uint32_t id = retro_get_unaligned_32be((void*)(args + at * 4));
      at++;
      if (id == 0)
         return at;
      if (id == 1 || id == 2 || id == 7 || id == 8 || id == 9 || id == 11)
      {
         uint32_t v;
         if (at >= GX2M_INIT_ARGS_MAX)
            break;
         v = retro_get_unaligned_32be((void*)(args + at * 4));
         at++;
         if (id == 1)
            *pool_base = v;
         else if (id == 2)
            *pool_size = v;
      }
      else
         *unknown = id; /* an id alone, the next word the next id */
   }
   return GX2M_INIT_ARGS_MAX;
}

#define ATTRIB        (1u << 0)
#define TEXTURE       (1u << 1)
#define UNIFORM_BLOCK (1u << 2)
#define SHADER        (1u << 3)
#define COLOR_BUFFER  (1u << 4)
#define DEPTH_BUFFER  (1u << 5)
#define STREAM_OUT    (1u << 7)
#define EXPORT_BUFFER (1u << 8)

#define DEST_BASE_0   (1u << 0)
#define SO_DEST_BASES (0xFu << 2)
#define CB_DEST_BASES (0xFFu << 6)
#define DB_DEST_BASE  (1u << 14)
#define TC_ACTION     (1u << 23)
#define CB_ACTION     (1u << 25)
#define DB_ACTION     (1u << 26)
#define SH_ACTION     (1u << 27)
#define SX_ACTION     (1u << 28)

uint32_t gx2m_coher(uint32_t f)
{
   uint32_t c = 0;
   if (f & (ATTRIB | TEXTURE))
      c |= TC_ACTION;
   if (f & UNIFORM_BLOCK)
      c |= TC_ACTION | SH_ACTION;
   if (f & SHADER)
      c |= SH_ACTION;
   if (f & COLOR_BUFFER)
      c |= CB_ACTION | CB_DEST_BASES;
   if (f & DEPTH_BUFFER)
      c |= DB_ACTION | DB_DEST_BASE;
   if (f & STREAM_OUT)
      c |= SX_ACTION | SO_DEST_BASES;
   if (f & EXPORT_BUFFER)
      c |= SX_ACTION | DB_ACTION | CB_ACTION | TC_ACTION | DEST_BASE_0;
   return c;
}

uint32_t gx2m_sync_units(uint32_t size)
{
   if (size == 0xFFFFFFFFu)
      return 0x00FFFFFFu;
   /* rounded up: the top sizes, which wrapped to nothing, take it all */
   if (size > 0xFFFFFF00u)
      return 0x00FFFFFFu;
   return (size + 0xFF) >> 8;
}

/* a register area to load: the registers' offset and count */
typedef struct
{
   uint16_t offset;
   uint16_t count;
} load_t;

static const load_t config_loads[15] = {
   {0x300, 0x6}, {0x900, 0x48}, {0x980, 0x48}, {0xA00, 0x48}, {0x310, 0xC},
   {0x542, 0x1}, {0x235, 0x1}, {0x232, 0x2}, {0x23A, 0x1}, {0x256, 0x1},
   {0x60C, 0x1}, {0x5C5, 0x1}, {0x2C8, 0x1}, {0x363, 0x1}, {0x404, 0x2}
};
static const load_t context_loads[45] = {
   {0x0, 0x2}, {0x3, 0x3}, {0xA, 0x4}, {0x10, 0x38}, {0x50, 0x34},
   {0x8E, 0x4}, {0x94, 0x40}, {0x100, 0x9}, {0x10C, 0x3}, {0x10F, 0x60},
   {0x185, 0xA}, {0x191, 0x27}, {0x1E0, 0x9}, {0x200, 0x1}, {0x202, 0x7},
   {0xE0, 0x20}, {0x210, 0x29}, {0x250, 0x34}, {0x290, 0x1}, {0x292, 0x2},
   {0x2A1, 0x1}, {0x2A5, 0x1}, {0x2A8, 0x2}, {0x2AC, 0x3}, {0x2CA, 0x1},
   {0x2CC, 0x1}, {0x2CE, 0x1}, {0x300, 0x9}, {0x30C, 0x1}, {0x312, 0x1},
   {0x316, 0x2}, {0x343, 0x2}, {0x349, 0x3}, {0x34C, 0x2}, {0x351, 0x1},
   {0x37E, 0x6}, {0x2B4, 0x3}, {0x2B8, 0x3}, {0x2BC, 0x3}, {0x2C0, 0x3},
   {0x2C8, 0x1}, {0x29B, 0x1}, {0x8C, 0x1}, {0xD5, 0x1}, {0x284, 0xC}
};
static const load_t alu_loads[1] = { {0, 0x800} };
static const load_t loop_loads[1] = { {0, 0x60} };
static const load_t resource_loads[9] = {
   {0, 0x70}, {0x380, 0x70}, {0x460, 0x70}, {0x7E0, 0x70}, {0x8B9, 0x7},
   {0x8C0, 0x70}, {0x930, 0x70}, {0xCB0, 0x70}, {0xD89, 0x7}
};
static const load_t sampler_loads[3] = { {0, 0x36}, {0x36, 0x36}, {0x6C, 0x36} };

/* the register areas the context state shadows, in its order: their
 * registers, rounded up to 256 bytes */
static const uint32_t area_regs[6] = { 0xB00, 0x400, 0x800, 0x60, 0xD9E, 0xA2 };

static uint32_t area_bytes(uint32_t regs)
{
   return (regs * 4 + 0xFF) & ~0xFFu;
}

uint32_t gx2ctx_area_offset(uint32_t area)
{
   uint32_t o = 0;
   uint32_t i;
   for (i = 0; i < area && i < 6; i++)
      o += area_bytes(area_regs[i]);
   return o;
}

uint32_t gx2ctx_state_size(void)
{
   uint32_t s = 0;
   uint32_t i;
   for (i = 0; i < 6; i++)
      s += area_bytes(area_regs[i]);
   return s;
}

static uint32_t load(uint32_t *out, uint32_t it, uint32_t addr, uint32_t wait,
      const load_t *loads, uint32_t n)
{
   uint32_t i;
   out[0] = PM4_T3(it, 2 + n * 2);
   out[1] = addr;
   out[2] = wait;
   for (i = 0; i < n; i++)
   {
      out[3 + i * 2] = loads[i].offset;
      out[4 + i * 2] = loads[i].count;
   }
   return 3 + n * 2;
}

uint32_t gx2ctx_restore_words(uint32_t *out, const uint32_t *phys)
{
   uint32_t n = 0;
   out[n++] = PM4_T3(IT_CONTEXT_CONTROL, 2);
   out[n++] = 0x80000077u;
   out[n++] = 0x80000077u;
   n += load(out + n, IT_LOAD_CONFIG_REG, phys[0], 0x80000000u, config_loads, 15);
   n += load(out + n, IT_LOAD_CONTEXT_REG, phys[1], 0, context_loads, 45);
   n += load(out + n, IT_LOAD_ALU_CONST, phys[2], 0, alu_loads, 1);
   n += load(out + n, IT_LOAD_LOOP_CONST, phys[3], 0, loop_loads, 1);
   n += load(out + n, IT_LOAD_RESOURCE, phys[4], 0, resource_loads, 9);
   n += load(out + n, IT_LOAD_SAMPLER, phys[5], 0, sampler_loads, 3);
   return n;
}
