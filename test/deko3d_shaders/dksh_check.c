/* Each module uam wrote read as the deko3d renderer reads it
 * (dk_dksh_read): one program, of the stage its name says (vs, gs, ps),
 * its sections within the file. C89. */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "dk_device.h"
#include "dk_dksh.h"

static unsigned char s_buf[1 << 22];

int main(int argc, char **argv)
{
   int i, bad = 0, read = 0;
   uint32_t most = 0;
   for (i = 1; i < argc; i++)
   {
      const char *name = strrchr(argv[i], '/');
      FILE *f = fopen(argv[i], "rb");
      size_t len;
      dk_dksh m;
      unsigned want;
      name = name ? name + 1 : argv[i];
      want = strncmp(name, "ps", 2) == 0 ? DK_DKSH_FRAGMENT : strncmp(name, "gs", 2) == 0 ? DK_DKSH_GEOMETRY : DK_DKSH_VERTEX;
      if (!f)
      {
         printf("FAIL: %s not opened\n", argv[i]);
         bad++;
         continue;
      }
      len = fread(s_buf, 1, sizeof(s_buf), f);
      fclose(f);
      if (!dk_dksh_read(s_buf, len, &m))
      {
         printf("FAIL: %s is not a module of one program\n", argv[i]);
         bad++;
         continue;
      }
      if (m.stage != want || m.control_size + m.code_size != len || m.gprs == 0 || m.gprs > 255)
      {
         printf("FAIL: %s: stage %u (want %u), %u + %u octets of %u, %u registers\n", argv[i], (unsigned)m.stage, want,
               (unsigned)m.control_size, (unsigned)m.code_size, (unsigned)len, (unsigned)m.gprs);
         bad++;
         continue;
      }
      if (m.scratch > DK_DEVICE_WARP_SCRATCH)
      {
         printf("FAIL: %s: %u octets of scratch a warp, the renderer's queue has %u\n", argv[i],
               (unsigned)m.scratch, (unsigned)DK_DEVICE_WARP_SCRATCH);
         bad++;
         continue;
      }
      if (m.scratch > most)
         most = m.scratch;
      read++;
   }
   /* a module cut short is refused */
   if (argc > 1)
   {
      FILE *f = fopen(argv[1], "rb");
      size_t len = f ? fread(s_buf, 1, sizeof(s_buf), f) : 0;
      dk_dksh m;
      if (f)
         fclose(f);
      if (len > 256 && dk_dksh_read(s_buf, len - 256, &m))
      {
         printf("FAIL: a module cut short was read\n");
         bad++;
      }
   }
   printf("dksh_check: %d modules read as the renderer reads them, %d refused; %u octets of scratch a warp at most\n", read, bad, (unsigned)most);
   return bad ? 1 : 0;
}
