/* The presentation's stages as the deko3d renderer asks for them
 * (RendererOuputShader.cpp, the Vulkan dialect: two vertex stages, three
 * filters), compiled as it compiles them and written as Deko3D/dk_baked.c
 * has them:
 *
 *   bake <RendererOuputShader.cpp> <.inc to write>
 *
 * Built with -D__SWITCH2__ by uam2, without by uam: "make baked1 baked2".
 * Built with -DBAKE_CHECK (baked_check) it compiles nothing, and says whether
 * each of the stages is among a console's modules:
 *
 *   baked_check <RendererOuputShader.cpp>
 *
 * C89. */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "dk_baked.h"
#include "dk_dksh.h"
#ifdef BAKE_CHECK
#elif defined(__SWITCH2__)
#include "dk_uam2.h"
#else
#include "dk_uam.h"
#endif

static char s_file[1 << 20], s_text[1 << 16];
static unsigned s_count;
#ifndef BAKE_CHECK
#ifndef __SWITCH2__
static char s_rewritten[1 << 20];
#endif
static unsigned char s_module[1 << 20];
static struct dk_baked_module s_modules[8];
static unsigned s_at, s_column;
#endif

/* The nth raw string after @from, appended to s_text */
static void append(const char *from, unsigned nth)
{
   const char *at = strstr(s_file, from), *end = NULL;
   unsigned i;
   for (i = 0; at && i <= nth; i++)
   {
      at  = strstr(end ? end : at, "R\"(");
      end = at ? strstr(at, ")\"") : NULL;
      at  = end ? at + 3 : NULL;
   }
   if (!at || strlen(s_text) + (size_t)(end - at) >= sizeof(s_text))
   {
      fprintf(stderr, "bake: %s, string %u: not found\n", from, nth);
      exit(1);
   }
   strncat(s_text, at, (size_t)(end - at));
}

#ifdef BAKE_CHECK
static unsigned s_missing;
static void bake(FILE *out, enum dk_glsl_stage stage)
{
   struct dk_baked_key key;
   dk_dksh read;
   size_t size = 0;
   const uint8_t *module;
   (void)out;
   s_count++;
   dk_baked_name(stage, s_text, strlen(s_text), &key);
   module = dk_baked_find(&key, &size);
   if (!module || !dk_dksh_read(module, size, &read)
         || read.stage != (stage == DK_GLSL_FRAGMENT ? DK_DKSH_FRAGMENT : DK_DKSH_VERTEX))
      s_missing++;
   s_text[0] = '\0';
}
#else
static void bake(FILE *out, enum dk_glsl_stage stage)
{
   char err[512];
   const size_t len          = strlen(s_text);
   struct dk_baked_module *m = &s_modules[s_count++];
   struct dk_baked_key key;
   dk_dksh read;
   size_t n, i;
   err[0] = '\0';
#ifdef __SWITCH2__
   n = dk_uam2_compile(stage, s_text, len, s_module, sizeof(s_module), err, sizeof(err));
#else
   n = dk_glsl_rewrite(s_text, len, stage, s_rewritten, sizeof(s_rewritten), err, sizeof(err));
   if (n)
      n = dk_uam_compile(stage, s_rewritten, s_module, sizeof(s_module), err, sizeof(err));
#endif
   if (!n || !dk_dksh_read(s_module, n, &read))
   {
      fprintf(stderr, "bake: stage %u: %s\n", s_count, err);
      exit(1);
   }
   dk_baked_name(stage, s_text, len, &key);
   m->name[0] = (uint32_t)(key.name1 >> 32);
   m->name[1] = (uint32_t)key.name1;
   m->name[2] = (uint32_t)(key.name2 >> 32);
   m->name[3] = (uint32_t)key.name2;
   m->offset  = s_at;
   m->size    = (uint32_t)n;
   /* a word at a time, for the alignment dkShaderInitialize reads it by; a
    * module is whole words, and the consoles little endian */
   for (i = 0; i < n; i += 4)
      fprintf(out, "0x%x,%s", (unsigned)(s_module[i] | s_module[i + 1] << 8 | s_module[i + 2] << 16)
            | (unsigned)s_module[i + 3] << 24, ++s_column % 12 ? "" : "\n");
   s_at += (unsigned)i;
   s_text[0] = '\0';
}
#endif

int main(int argc, char **argv)
{
   static const char vertex[]   = "RendererOutputShader::GetVulkanVertexSource";
   static const char preamble[] = "RendererOutputShader::PrependFragmentPreamble";
   static const char *const filters[3] = { "s_copy_shader_source =", "s_bicubic_shader_source =", "s_hermite_shader_source =" };
   FILE *f = argc > 1 ? fopen(argv[1], "rb") : NULL;
   size_t n;
   unsigned i, at;
   if (!f)
   {
      fprintf(stderr, "usage: bake <RendererOuputShader.cpp> <.inc to write>\n");
      return 2;
   }
   n = fread(s_file, 1, sizeof(s_file) - 1, f);
   fclose(f);
   f = NULL;
   /* a raw string has the compiler's line ends, not the file's */
   for (i = 0, at = 0; i < n; i++)
      if (s_file[i] != '\r')
         s_file[at++] = s_file[i];
   s_file[at] = '\0';
#ifndef BAKE_CHECK
   if (argc != 3 || !(f = fopen(argv[2], "wb")))
      return 1;
   fprintf(f, "/* Made by test/deko3d_shaders/bake.c: not to be edited */\nstatic const uint32_t s_words[] = {\n");
#endif
   for (i = 1; i <= 2; i++)
   {
      /* its head, one of the two tables, its tail */
      append(vertex, 0);
      append(vertex, i);
      append(vertex, 3);
      bake(f, DK_GLSL_VERTEX);
   }
   for (i = 0; i < 3; i++)
   {
      append(preamble, 0);
      append(filters[i], 0);
      bake(f, DK_GLSL_FRAGMENT);
   }
#ifdef BAKE_CHECK
   printf("dk_baked, " DK_BAKED_CONSOLE ": %u stages, %u without a module\n", s_count, s_missing);
   return s_missing != 0;
#else
#ifdef __SWITCH2__
   dk_uam2_done();
#endif
   fprintf(f, "\n};\nstatic const struct dk_baked_module s_modules[] = {\n");
   for (i = 0; i < s_count; i++)
      fprintf(f, "   { { 0x%08xu, 0x%08xu, 0x%08xu, 0x%08xu }, %uu, %uu },\n", (unsigned)s_modules[i].name[0],
            (unsigned)s_modules[i].name[1], (unsigned)s_modules[i].name[2], (unsigned)s_modules[i].name[3],
            (unsigned)s_modules[i].offset, (unsigned)s_modules[i].size);
   fprintf(f, "};\n");
   if (fclose(f))
      return 1;
   printf("%s: %u modules, %u octets\n", argv[2], s_count, s_at);
   return 0;
#endif
}
