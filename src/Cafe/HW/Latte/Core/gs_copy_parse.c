/* A geometry shader's copy shader parsed (gs_copy_parse.h). C89. */

#include <string.h>

#include <retro_endianness.h>

#include "gs_copy_parse.h"

#define CF_NOP              0x00
#define CF_VTX              0x02
#define CF_CALL_FS          0x13
#define CF_MEM_STREAM0      0x20
#define CF_MEM_STREAM1      0x21
#define CF_EXPORT           0x27
#define CF_EXPORT_DONE      0x28
#define TEX_VFETCH          0x00

static uint32_t word_at(const uint8_t *p)
{
   uint32_t w;
   memcpy(&w, p, 4);
   return w; /* the program's words as the host reads them */
}

static void add_fetched(gs_copy_shader_t *s, uint32_t offset, uint32_t gpr)
{
   gs_copy_param_t *p;
   if (s->num_params >= GS_COPY_MAX_PARAMS)
      return;
   p               = &s->params[s->num_params++];
   p->export_type  = 0;
   p->export_param = 0xFF;
   p->offset       = (uint16_t)offset;
   p->gpr          = (uint16_t)gpr;
}

/* the most recently fetched parameter in a register, -1 for none */
static int32_t param_of(const gs_copy_shader_t *s, uint32_t gpr)
{
   int32_t i;
   for (i = s->num_params - 1; i >= 0; i--)
      if (s->params[i].gpr == gpr)
         return i;
   return -1;
}

/* a fetch clause: false where it stops (an instruction not a fetch) */
static int parse_vtx(gs_copy_shader_t *s, const uint8_t *program,
      uint32_t size, uint32_t addr, uint32_t count)
{
   uint32_t i;
   uint64_t at = (uint64_t)addr * 8;
   if (at + (uint64_t)count * 16 > size)
      return GS_COPY_PAST_PROGRAM;
   for (i = 0; i < count; i++)
   {
      const uint8_t *in = program + (size_t)at + i * 16;
      uint32_t word0    = word_at(in);
      uint32_t word1    = word_at(in + 4);
      uint32_t word2    = word_at(in + 8);
      if ((word0 & 0x1F) != TEX_VFETCH)
         break;
      if (((word0 >> 8) & 0xFF) != 0x9F)
         break; /* not from the ring buffer */
      add_fetched(s, word2 & 0xFFFF, word1 & 0x7F);
   }
   return GS_COPY_OK;
}

int gs_copy_parse(gs_copy_shader_t *s, const uint8_t *program, uint32_t size,
      int *unknown)
{
   uint32_t i;
   uint32_t n = size / 8;
   s->num_params = 0;
   s->num_writes = 0;
   if (unknown)
      *unknown = -1;
   for (i = 0; i < n; i++)
   {
      uint32_t w0   = word_at(program + i * 8);
      uint32_t w1   = word_at(program + i * 8 + 4);
      uint32_t inst = (w1 >> 23) & 0x7F;
      uint32_t count;
      if (inst >= 0x40)
         return GS_COPY_ALU; /* the bits overlap the ALU encoding */
      count = ((w1 >> 10) & 7) | (((w1 >> 19) & 1) << 3);
      count++;
      if (inst == CF_EXPORT || inst == CF_EXPORT_DONE)
      {
         uint32_t base  = w0 & 0x1FFF;
         uint32_t burst = (w1 >> 17) & 0xF;
         uint32_t gpr   = (w0 >> 15) & 0x7F;
         uint32_t type  = (w0 >> 13) & 3;
         uint32_t sel   = w1 & 0xFFF; /* x, y, z, w three bits each */
         if (sel == (0 | (1 << 3) | (2 << 6) | (3 << 9)))
         {
            uint32_t f;
            for (f = 0; f < burst + 1; f++)
            {
               int32_t p = param_of(s, gpr + f);
               if (p >= 0)
               {
                  s->params[p].export_type  = (uint8_t)type;
                  s->params[p].export_param = (uint8_t)(base + f);
               }
            }
         }
         /* else gl_Position = vec4(0.0) (all four 4), or a swizzle not
          * taken: nothing exported */
      }
      else if (inst == CF_VTX)
      {
         int r = parse_vtx(s, program, size, w0, count);
         if (r != GS_COPY_OK)
            return r;
      }
      else if (inst == CF_MEM_STREAM0 || inst == CF_MEM_STREAM1)
      {
         int32_t p = param_of(s, (w0 >> 15) & 0x7F);
         if (p >= 0)
         {
            gs_copy_stream_write_t *wr;
            if (s->num_writes >= GS_COPY_MAX_STREAM_WRITES)
               return GS_COPY_WRITES;
            wr = &s->writes[s->num_writes++];
            wr->buffer_index         = (uint8_t)(inst - CF_MEM_STREAM0);
            wr->offset               = s->params[p].offset;
            wr->export_array_base    = w0 & 0x1FFF;
            wr->mem_write_array_size = w1 & 0xFFF;
            wr->mem_write_comp_mask  = (w1 >> 12) & 0xF;
         }
      }
      else if (inst != CF_NOP && inst != CF_CALL_FS)
      {
         if (unknown)
            *unknown = (int)inst;
      }
      if ((w1 >> 21) & 1)
         break; /* end of program */
   }
   return GS_COPY_OK;
}

bool gs_copy_export_by_offset(const gs_copy_shader_t *s, uint32_t offset,
      uint32_t *export_type, uint32_t *export_param)
{
   int32_t i;
   for (i = 0; i < s->num_params; i++)
   {
      if (s->params[i].offset == offset)
      {
         *export_type  = s->params[i].export_type;
         *export_param = s->params[i].export_param;
         return true;
      }
   }
   return false;
}
