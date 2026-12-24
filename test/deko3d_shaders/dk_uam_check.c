/* Each stage the uam program compiled (run_tests.sh), compiled again in
 * memory through the deko3d renderer's bridge to uam (Deko3D/dk_uam.cpp),
 * as its compile thread does, one after the other in one process: the
 * module must be what uam itself writes of the same compile octet for
 * octet (OutputDksh, beside it), the size of the program's, read as the
 * renderer reads it; a room too small refused. Also the compile times, for
 * the shader numbers. C89. */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "dk_uam.h"
#include "dk_dksh.h"

static char s_src[1 << 20];
static unsigned char s_mem[1 << 22], s_file[1 << 22];

static int by_value(const void *a, const void *b)
{
   const double x = *(const double *)a, y = *(const double *)b;
   return x < y ? -1 : x > y;
}

int main(int argc, char **argv)
{
   static double ms[8192];
   int i, bad = 0, same = 0, n = 0;
   for (i = 1; i < argc; i++)
   {
      char dksh[1024];
      const char *name = strrchr(argv[i], '/');
      enum dk_glsl_stage stage;
      FILE *f;
      size_t len, mlen, flen;
      char err[128];
      clock_t t0;
      dk_dksh m;
      name = name ? name + 1 : argv[i];
      stage = strncmp(name, "ps", 2) == 0 ? DK_GLSL_FRAGMENT : strncmp(name, "gs", 2) == 0 ? DK_GLSL_GEOMETRY : DK_GLSL_VERTEX;
      if (strlen(argv[i]) + 1 > sizeof(dksh) - 8 || !(f = fopen(argv[i], "rb")))
         continue;
      len = fread(s_src, 1, sizeof(s_src) - 1, f);
      fclose(f);
      s_src[len] = '\0';
      strcpy(dksh, argv[i]);
      strcpy(dksh + strlen(dksh) - 5, ".dksh");
      if (!(f = fopen(dksh, "rb")))
         continue;
      flen = fread(s_file, 1, sizeof(s_file), f);
      fclose(f);
      t0 = clock();
      mlen = dk_uam_compile(stage, s_src, s_mem, sizeof(s_mem), err, sizeof(err));
      if (n < (int)(sizeof(ms) / sizeof(ms[0])))
         ms[n] = (double)(clock() - t0) * 1000.0 / CLOCKS_PER_SEC;
      n++;
      if (!mlen || mlen != flen || !dk_dksh_read(s_mem, mlen, &m))
      {
         printf("FAIL: %s compiled in memory is not the size of the module uam wrote (%u octets, %u in the file)%s%s\n", name,
               (unsigned)mlen, (unsigned)flen, mlen ? "" : ": ", mlen ? "" : err);
         bad++;
         continue;
      }
      /* uam's own of a compile against the bridge's of the same */
      mlen = dk_uam_compile_beside(stage, s_src, s_mem, sizeof(s_mem), "dk_uam_check.dksh", err, sizeof(err));
      f = fopen("dk_uam_check.dksh", "rb");
      flen = f ? fread(s_file, 1, sizeof(s_file), f) : 0;
      if (f)
         fclose(f);
      if (!mlen || mlen != flen || memcmp(s_mem, s_file, mlen) != 0)
      {
         printf("FAIL: %s: the module in memory is not the one uam writes of the same compile\n", name);
         bad++;
         continue;
      }
      /* the room one octet short: refused, nothing written past it */
      if (i == 1 && dk_uam_compile(stage, s_src, s_mem, mlen - 1, err, sizeof(err)) != 0)
      {
         printf("FAIL: a module larger than the room was written\n");
         bad++;
      }
      same++;
   }
   remove("dk_uam_check.dksh");
   if (n)
   {
      const int k = n < (int)(sizeof(ms) / sizeof(ms[0])) ? n : (int)(sizeof(ms) / sizeof(ms[0]));
      qsort(ms, (size_t)k, sizeof(ms[0]), by_value);
      printf("dk_uam_check: %d of %d modules the same in memory; compile ms median %.2f p95 %.2f p99 %.2f max %.2f\n", same, n,
            ms[k / 2], ms[k * 95 / 100], ms[k * 99 / 100], ms[k - 1]);
   }
   if (!same)
   {
      printf("FAIL: no module compared\n");
      bad++;
   }
   return bad ? 1 : 0;
}
