/* The Switch 2's shaders (dk_uam2.h). C89. */

#include <stdlib.h>
#include <string.h>

#include <boolean.h>
#include <gfx/shaders/rslc.h>

#include "dk_uam2.h"
#include "spv_drako3d.h"

#define ARENA_FIRST (8u * 1024 * 1024)
#define ARENA_MOST  (256u * 1024 * 1024)

static void *s_arena;
static size_t s_arena_len;

struct storage
{
   int32_t at[DK_GLSL_STORAGE_SLOTS];
   unsigned count, past;
};

/* The storage buffers a stage has, gathered before they are numbered */
static uint32_t gather(const void *user, enum dk2_kind kind, uint32_t set, uint32_t binding)
{
   struct storage *s = *(struct storage *const *)user;
   (void)set;
   if (kind != DK2_STORAGE)
      return binding;
   if (s->count < DK_GLSL_STORAGE_SLOTS)
      s->at[s->count++] = (int32_t)binding;
   else
      s->past = 1;
   return binding;
}

static uint32_t slot_of(const void *user, enum dk2_kind kind, uint32_t set, uint32_t binding)
{
   const struct storage *s = (const struct storage *)user;
   (void)set;
   return kind == DK2_STORAGE ? dk_glsl_storage_slot(s->at, s->count, (int32_t)binding) : binding;
}

static void say(char *err, size_t cap, const char *what)
{
   if (!cap)
      return;
   strncpy(err, what, cap - 1);
   err[cap - 1] = '\0';
}

size_t dk_uam2_compile(enum dk_glsl_stage stage, const char *glsl, size_t len, void *out, size_t cap,
      char *err, size_t err_cap)
{
   struct rslc_opts opts;
   struct rslc_result res;
   struct storage found, *gathered = &found;
   dk2_shader sh;
   uint32_t *words;
   size_t n, total = 0;
   const enum rslc_stage rstage = stage == DK_GLSL_FRAGMENT ? RSLC_STAGE_FRAGMENT
      : stage == DK_GLSL_GEOMETRY ? RSLC_STAGE_GEOMETRY : RSLC_STAGE_VERTEX;

   if (!s_arena)
   {
      s_arena     = malloc(ARENA_FIRST);
      s_arena_len = s_arena ? ARENA_FIRST : 0;
   }
   for (;;)
   {
      void *more;
      memset(&opts, 0, sizeof(opts));
      memset(&res, 0, sizeof(res));
      opts.dst       = RSLC_DST_SPIRV;
      opts.err       = err;
      opts.err_cap   = err_cap;
      opts.arena     = s_arena;
      opts.arena_len = s_arena_len;
      err[0] = '\0';
      if (rslc_compile(glsl, len, rstage, &opts, &res))
         break;
      if (!strstr(err, "caller arena") || s_arena_len >= ARENA_MOST || !(more = malloc(s_arena_len * 2)))
         return 0;
      free(s_arena);
      s_arena      = more;
      s_arena_len *= 2;
   }

   memset(&found, 0, sizeof(found));
   words = dk2_rewrite(res.spirv, res.spirv_len, gather, &gathered, &n, &sh);
   free(words);
   if (found.past)
      say(err, err_cap, "more storage buffers than a stage has");
   else if (words && dk2_from_spirv(res.spirv, res.spirv_len, slot_of, &found, &sh, err, err_cap))
   {
      total = (size_t)sh.dk2_control_size + sh.dk2_code_size;
      if (total <= cap)
         memcpy(out, sh.dk2_dksh, total);
      else
      {
         say(err, err_cap, "no room for the module");
         total = 0;
      }
      dk2_free(&sh);
   }
   rslc_result_free(&res, &opts);
   return total;
}

void dk_uam2_done(void)
{
   free(s_arena);
   s_arena     = NULL;
   s_arena_len = 0;
}
