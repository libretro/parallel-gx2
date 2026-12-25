/* The Switch 2's compile (Deko3D/dk_uam2.c) of each stage named: the module
 * read as the renderer reads it, and its bindings those of the GLSL that uam
 * is given (dk_glsl.c's rewrite), slot for slot. Nothing here runs that
 * GPU's code. C89. */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "dk_device.h"
#include "dk_dksh.h"
#include "dk_uam2.h"

static char s_text[1 << 22], s_rewritten[1 << 23];
static unsigned char s_module[1 << 22];

/* storage buffers the rewritten text declares */
static unsigned storage_in(const char *text)
{
   unsigned n = 0;
   while ((text = strstr(text, "layout(")))
   {
      const char *end = strchr(text, '\n'), *b = strstr(text, " buffer ");
      if (b && (!end || b < end))
         n++;
      text += 7;
   }
   return n;
}

int main(int argc, char **argv)
{
   int i, bad = 0;
   uint32_t scratch = 0, largest = 0;
   unsigned buffers = 0;
   for (i = 1; i < argc; i++)
   {
      const char *name = strrchr(argv[i], '/');
      const enum dk_glsl_stage stage = !strncmp(name ? name + 1 : argv[i], "ps", 2) ? DK_GLSL_FRAGMENT
         : !strncmp(name ? name + 1 : argv[i], "gs", 2) ? DK_GLSL_GEOMETRY : DK_GLSL_VERTEX;
      const unsigned want = stage == DK_GLSL_FRAGMENT ? DK_DKSH_FRAGMENT
         : stage == DK_GLSL_GEOMETRY ? DK_DKSH_GEOMETRY : DK_DKSH_VERTEX;
      char err[512];
      FILE *f = fopen(argv[i], "rb");
      size_t len = f ? fread(s_text, 1, sizeof(s_text) - 1, f) : 0, n;
      dk_dksh m;
      if (f)
         fclose(f);
      s_text[len] = '\0';
      n = dk_uam2_compile(stage, s_text, len, s_module, sizeof(s_module), err, sizeof(err));
      if (!n || !dk_dksh_read(s_module, n, &m) || m.stage != want || m.control_size + m.code_size != n)
      {
         if (bad++ < 5)
            printf("FAIL: %s: %s\n", argv[i], n ? "not a module of its stage" : err);
         continue;
      }
      if (m.scratch > scratch)
         scratch = m.scratch;
      if (m.code_size > largest)
         largest = m.code_size;
      if (dk_glsl_rewrite(s_text, len, stage, s_rewritten, sizeof(s_rewritten), err, sizeof(err)))
         buffers += storage_in(s_rewritten);
      /* a module with no room for it says so */
      if (dk_uam2_compile(stage, s_text, len, s_module, n - 1, err, sizeof(err)) || !strstr(err, "no room"))
      {
         printf("FAIL: %s: written past its room\n", argv[i]);
         bad++;
      }
   }
   dk_uam2_done();
   printf("dk_uam2_check: %d stages, %d refused; %u storage buffers, %u octets of code at most, %u of scratch a warp\n",
         argc - 1, bad, buffers, (unsigned)largest, (unsigned)scratch);
   return bad || argc < 2 || scratch > DK_DEVICE_WARP_SCRATCH;
}
