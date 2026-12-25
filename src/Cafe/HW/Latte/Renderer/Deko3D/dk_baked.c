/* The modules that come with the core: dk_baked.h. C89. */

#include <encodings/xxh64.h>
#include "dk_baked.h"
#ifdef DK_BAKED_NONE
/* (the tool that makes them) */
static const uint32_t s_words[1] = { 0 };
static const struct dk_baked_module s_modules[1] = { { { 0, 0, 0, 0 }, 0, 0 } };
#elif defined(__SWITCH2__)
#include "baked/switch2.inc"
#else
#include "baked/switch1.inc"
#endif

void dk_baked_name(enum dk_glsl_stage stage, const char *glsl, size_t len, struct dk_baked_key *out)
{
   out->name1 = xxh64(glsl, len, (uint64_t)stage);
   out->name2 = xxh64(glsl, len, (uint64_t)stage + 0x100);
}

const uint8_t *dk_baked_find(const struct dk_baked_key *key, size_t *size)
{
   size_t i;
   for (i = 0; i < sizeof(s_modules) / sizeof(s_modules[0]); i++)
   {
      const struct dk_baked_module *m = &s_modules[i];
      if ((((uint64_t)m->name[0] << 32) | m->name[1]) == key->name1
            && (((uint64_t)m->name[2] << 32) | m->name[3]) == key->name2)
      {
         *size = m->size;
         return (const uint8_t *)s_words + m->offset;
      }
   }
   return NULL;
}
