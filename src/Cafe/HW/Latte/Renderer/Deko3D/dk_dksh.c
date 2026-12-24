/* A DKSH module read (dk_dksh.h). C89. */

#include <string.h>

#include "dk_dksh.h"

static uint32_t word(const unsigned char *p)
{
   /* little endian, as the module is written on every host uam runs on */
   return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

int dk_dksh_read(const void *data, size_t len, dk_dksh *out)
{
   const unsigned char *p = (const unsigned char *)data;
   uint32_t header_sz, control_sz, code_sz, programs_off, programs;
   const unsigned char *prog;

   memset(out, 0, sizeof(*out));
   /* DkshHeader: magic, header_sz, control_sz, code_sz, programs_off, num_programs */
   if (!p || len < 24 || word(p) != DK_DKSH_MAGIC)
      return 0;
   header_sz = word(p + 4);
   control_sz = word(p + 8);
   code_sz = word(p + 12);
   programs_off = word(p + 16);
   programs = word(p + 20);
   if (header_sz < 24 || programs != 1 || (control_sz & 0xFF) || (code_sz & 0xFF) || !code_sz)
      return 0;
   if ((size_t)control_sz > len || (size_t)code_sz > len - control_sz)
      return 0;
   /* DkshProgramHeader: type, entrypoint, num_gprs, constbuf1_off,
    * constbuf1_sz, per_warp_scratch_sz, then the stage's own */
   if (programs_off < header_sz || (size_t)programs_off + 24 > control_sz)
      return 0;
   prog = p + programs_off;
   out->stage = word(prog);
   if (out->stage > DK_DKSH_GEOMETRY)
      return 0;
   out->gprs = word(prog + 8);
   out->scratch = word(prog + 20);
   out->control = p;
   out->control_size = control_sz;
   out->code = p + control_sz;
   out->code_size = code_sz;
   return 1;
}
