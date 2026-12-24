/* The decompiler's GLSL as uam takes it (dk_glsl.h). C89. */

#include <string.h>
#include <stdio.h>

#include "dk_glsl.h"

#define MAX_STORAGE 64
#define MAX_SAMPLERS 48
#define SAMPLER_NAME 32

/* the samplers a source declares, by name: whether each is a shadow cube
 * array (whose texture() takes its reference third) */
typedef struct samplers
{
   char name[MAX_SAMPLERS][SAMPLER_NAME];
   unsigned char cube_array_shadow[MAX_SAMPLERS];
   unsigned count;
} samplers;

static const char s_prelude[] =
   "#version 460\n"
   "#define VULKAN 100\n"
   "#define gl_VertexIndex gl_VertexID\n"
   "#define gl_InstanceIndex gl_InstanceID\n";

typedef struct out_buf
{
   char *p;
   size_t len, cap;
   int full;
} out_buf;

static void put(out_buf *o, const char *s, size_t n)
{
   if (o->full || o->len + n + 1 > o->cap)
   {
      o->full = 1;
      return;
   }
   memcpy(o->p + o->len, s, n);
   o->len += n;
}

static int is_ident(char c)
{
   return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_';
}

static const char *skip_space(const char *s, const char *end)
{
   while (s < end && (*s == ' ' || *s == '\t'))
      s++;
   return s;
}

/* whether [s, end) starts with the word @w, not followed by more of a name */
static int word_at(const char *s, const char *end, const char *w)
{
   size_t n = strlen(w);
   if ((size_t)(end - s) < n || memcmp(s, w, n) != 0)
      return 0;
   return s + n == end || !is_ident(s[n]);
}

/* The span of the first "layout(" of a line and its closing bracket (the
 * one just past it), NULL where it has none */
static const char *find_layout(const char *s, const char *end, const char **close)
{
   const char *p = s;
   while (p + 7 <= end)
   {
      if (memcmp(p, "layout", 6) == 0 && (p == s || !is_ident(p[-1])))
      {
         const char *q = skip_space(p + 6, end);
         if (q < end && *q == '(')
         {
            const char *c = q + 1;
            int depth = 1;
            while (c < end && depth)
            {
               if (*c == '(')
                  depth++;
               else if (*c == ')')
                  depth--;
               c++;
            }
            if (depth)
               return NULL;
            *close = c;
            return q + 1;
         }
      }
      p++;
   }
   return NULL;
}

/* Whether the layout closing at @close declares a storage buffer: "buffer"
 * after it, past any memory qualifiers */
static int is_storage(const char *close, const char *end)
{
   static const char *const quals[] = { "readonly", "writeonly", "coherent", "restrict", "volatile" };
   const char *p = skip_space(close, end);
   for (;;)
   {
      unsigned i;
      int any = 0;
      for (i = 0; i < sizeof(quals) / sizeof(quals[0]); i++)
         if (word_at(p, end, quals[i]))
         {
            p = skip_space(p + strlen(quals[i]), end);
            any = 1;
         }
      if (!any)
         break;
   }
   return word_at(p, end, "buffer");
}

/* The binding number a layout's qualifiers [s, end) name: -1 for none */
static long binding_of(const char *s, const char *end, const char **num, const char **num_end)
{
   const char *p = s;
   while (p < end)
   {
      if ((p == s || !is_ident(p[-1])) && word_at(p, end, "binding"))
      {
         const char *q = skip_space(p + 7, end);
         long v = 0;
         if (q >= end || *q != '=')
            return -1;
         q = skip_space(q + 1, end);
         if (q >= end || *q < '0' || *q > '9')
            return -1;
         *num = q;
         while (q < end && *q >= '0' && *q <= '9')
            v = v * 10 + (*q++ - '0');
         *num_end = q;
         return v;
      }
      p++;
   }
   return -1;
}

static int starts_with(const char *s, const char *end, const char *w)
{
   size_t n = strlen(w);
   return (size_t)(end - s) >= n && memcmp(s, w, n) == 0;
}

/* A "uniform <sampler type> <name>;" on the line noted in @sm */
static void note_sampler(samplers *sm, const char *s, const char *end)
{
   const char *p = s, *type, *type_end, *name, *name_end;
   while (p < end && !((p == s || !is_ident(p[-1])) && word_at(p, end, "uniform")))
      p++;
   if (p >= end || sm->count >= MAX_SAMPLERS)
      return;
   type = skip_space(p + 7, end);
   type_end = type;
   while (type_end < end && is_ident(*type_end))
      type_end++;
   if (!(starts_with(type, type_end, "sampler") || starts_with(type, type_end, "isampler")
         || starts_with(type, type_end, "usampler")))
      return;
   name = skip_space(type_end, end);
   name_end = name;
   while (name_end < end && is_ident(*name_end))
      name_end++;
   if (name_end == name || (size_t)(name_end - name) >= SAMPLER_NAME)
      return;
   memcpy(sm->name[sm->count], name, (size_t)(name_end - name));
   sm->name[sm->count][name_end - name] = '\0';
   sm->cube_array_shadow[sm->count] = (type_end - type) >= 15
      && memcmp(type_end - 15, "CubeArrayShadow", 15) == 0;
   sm->count++;
}

static int sampler_is_cube_array_shadow(const samplers *sm, const char *name, size_t n)
{
   unsigned i;
   for (i = 0; i < sm->count; i++)
      if (strlen(sm->name[i]) == n && memcmp(sm->name[i], name, n) == 0)
         return sm->cube_array_shadow[i];
   return 0;
}

/* The call whose "(" is at @open: its closing bracket (NULL where it does
 * not close on the line), its arguments at the top level and the commas
 * between the first four */
static const char *call_end(const char *open, const char *end, unsigned *args, const char *commas[3])
{
   const char *c = open + 1;
   int depth = 1;
   *args = 1;
   while (c < end)
   {
      if (*c == '(' || *c == '[')
         depth++;
      else if (*c == ')' || *c == ']')
      {
         if (--depth == 0)
            return c;
      }
      else if (*c == ',' && depth == 1)
      {
         if (*args <= 3)
            commas[*args - 1] = c;
         (*args)++;
      }
      c++;
   }
   return NULL;
}

static void put_lookups(out_buf *o, const samplers *sm, const char *s, const char *end);

/* A line of a vertex or geometry stage, its lookups with a bias at the
 * bias's level and its level queries at level 0: texture's bias third,
 * textureOffset's fourth (textureLodOffset takes the level third); its
 * derivatives zero */
static void put_lookups(out_buf *o, const samplers *sm, const char *s, const char *end)
{
   const char *p = s, *copied = s;
   while (p < end)
   {
      const int plain = word_at(p, end, "texture");
      const int offset = !plain && word_at(p, end, "textureOffset");
      const int query = !plain && !offset && word_at(p, end, "textureQueryLod");
      /* no derivatives where there are no neighbours: zero, of the type */
      const unsigned deriv = plain || offset || query ? 0 : word_at(p, end, "dFdx") || word_at(p, end, "dFdy") ? 4
         : word_at(p, end, "fwidth") ? 6 : 0;
      if ((p == s || !is_ident(p[-1])) && (plain || offset || query || deriv))
      {
         const char *open = skip_space(p + (plain ? 7 : offset ? 13 : query ? 15 : deriv), end);
         const char *commas[3] = { NULL, NULL, NULL };
         unsigned args = 0;
         const char *close = open < end && *open == '(' ? call_end(open, end, &args, commas) : NULL;
         const char *name = skip_space(open + 1, end), *name_end = name;
         while (close && name_end < close && is_ident(*name_end))
            name_end++;
         if (close && deriv)
         {
            put(o, copied, (size_t)(p - copied));
            put(o, "(0.0 * (", 8);
            put_lookups(o, sm, open + 1, close);
            put(o, "))", 2);
            p = copied = close + 1;
            continue;
         }
         if (close && query)
         {
            put(o, copied, (size_t)(p - copied));
            put(o, "vec2(0.0)", 9);
            p = copied = close + 1;
            continue;
         }
         if (close && plain && args == 3 && !sampler_is_cube_array_shadow(sm, name, (size_t)(name_end - name)))
         {
            put(o, copied, (size_t)(p - copied));
            put(o, "textureLod(", 11);
            put_lookups(o, sm, open + 1, close);
            put(o, ")", 1);
            p = copied = close + 1;
            continue;
         }
         if (close && offset && args == 4)
         {
            put(o, copied, (size_t)(p - copied));
            put(o, "textureLodOffset(", 17);
            put_lookups(o, sm, open + 1, commas[1]);
            put(o, ",", 1);
            put_lookups(o, sm, commas[2] + 1, close);
            put(o, ",", 1);
            put_lookups(o, sm, commas[1] + 1, commas[2]);
            put(o, ")", 1);
            p = copied = close + 1;
            continue;
         }
      }
      p++;
   }
   put(o, copied, (size_t)(end - copied));
}

unsigned dk_glsl_storage_slot(const int32_t *bindings, unsigned count, int32_t binding)
{
   unsigned i, n = 0;
   for (i = 0; i < count; i++)
      if (bindings[i] >= 0 && bindings[i] < binding)
         n++;
   return n;
}

/* A layout's qualifiers [s, end) written without "set = <name>," and with
 * the storage binding @slot (-1: kept) */
static void put_qualifiers(out_buf *o, const char *s, const char *end, long slot)
{
   const char *p = s, *copied = s;
   while (p < end)
   {
      if ((p == s || !is_ident(p[-1])) && word_at(p, end, "set"))
      {
         const char *q = skip_space(p + 3, end);
         if (q < end && *q == '=')
         {
            q = skip_space(q + 1, end);
            while (q < end && is_ident(*q))
               q++;
            q = skip_space(q, end);
            if (q < end && *q == ',')
               q = skip_space(q + 1, end);
            put(o, copied, (size_t)(p - copied));
            p = copied = q;
            continue;
         }
      }
      if (slot >= 0 && (p == s || !is_ident(p[-1])) && word_at(p, end, "binding"))
      {
         const char *num, *num_end;
         if (binding_of(p, end, &num, &num_end) >= 0)
         {
            char digits[24];
            int n = sprintf(digits, "%ld", slot);
            put(o, copied, (size_t)(num - copied));
            put(o, digits, (size_t)n);
            p = copied = num_end;
            continue;
         }
      }
      p++;
   }
   put(o, copied, (size_t)(end - copied));
}

size_t dk_glsl_rewrite(const char *src, size_t len, enum dk_glsl_stage stage,
      char *out, size_t cap, char *err, size_t err_cap)
{
   const char *end = src + len;
   const char *ls;
   int32_t storage[MAX_STORAGE];
   unsigned storage_count = 0;
   unsigned line = 0;
   int version_done = 0;
   samplers sm;
   out_buf o;

   if (err && err_cap)
      err[0] = '\0';
   sm.count = 0;
   /* the storage buffers' bindings, for their slots, and the samplers */
   for (ls = src; ls < end; )
   {
      const char *le = memchr(ls, '\n', (size_t)(end - ls));
      const char *close, *q;
      if (!le)
         le = end;
      if (stage != DK_GLSL_FRAGMENT)
         note_sampler(&sm, ls, le);
      q = find_layout(ls, le, &close);
      if (q && is_storage(close, le))
      {
         const char *num, *num_end;
         long b = binding_of(q, close - 1, &num, &num_end);
         if (b >= 0)
         {
            if (storage_count >= MAX_STORAGE)
            {
               if (err && err_cap)
                  sprintf(err, "%.*s", (int)(err_cap - 1), "more storage buffers than the rewrite counts");
               return 0;
            }
            storage[storage_count++] = (int32_t)b;
         }
      }
      ls = le + 1;
   }
   if (storage_count > DK_GLSL_STORAGE_SLOTS)
   {
      if (err && err_cap > 64)
         sprintf(err, "%u storage buffers, deko3d binds %u a stage", storage_count, (unsigned)DK_GLSL_STORAGE_SLOTS);
      return 0;
   }

   o.p = out;
   o.len = 0;
   o.cap = cap;
   o.full = 0;
   for (ls = src; ls < end; )
   {
      const char *le = memchr(ls, '\n', (size_t)(end - ls));
      const char *t, *close, *q;
      int has_nl = 1;
      if (!le)
      {
         le = end;
         has_nl = 0;
      }
      line++;
      t = skip_space(ls, le);
      if (!version_done && starts_with(t, le, "#version"))
      {
         char directive[32];
         int n = sprintf(directive, "#line %u\n", line + 1);
         put(&o, s_prelude, sizeof(s_prelude) - 1);
         put(&o, directive, (size_t)n);
         version_done = 1;
         has_nl = 0;
      }
      else if (starts_with(t, le, "#extension GL_EXT_spirv_intrinsics")
            || starts_with(t, le, "spirv_execution_mode("))
      {
         /* the line left empty */
      }
      else if ((q = find_layout(ls, le, &close)) != NULL)
      {
         long slot = -1;
         if (is_storage(close, le))
         {
            const char *num, *num_end;
            long b = binding_of(q, close - 1, &num, &num_end);
            if (b >= 0)
               slot = (long)dk_glsl_storage_slot(storage, storage_count, (int32_t)b);
         }
         put(&o, ls, (size_t)(q - ls));
         put_qualifiers(&o, q, close - 1, slot);
         put(&o, close - 1, (size_t)(le - (close - 1)));
      }
      else if (stage != DK_GLSL_FRAGMENT)
         put_lookups(&o, &sm, ls, le);
      else
         put(&o, ls, (size_t)(le - ls));
      if (has_nl)
         put(&o, "\n", 1);
      ls = le + 1;
   }
   if (!version_done)
   {
      /* none to replace: the prelude goes first, the source after it */
      size_t body = o.len;
      size_t pre = sizeof(s_prelude) - 1 + 8;
      if (!o.full && body + pre + 1 <= cap)
      {
         memmove(out + pre, out, body);
         memcpy(out, s_prelude, sizeof(s_prelude) - 1);
         memcpy(out + sizeof(s_prelude) - 1, "#line 1\n", 8);
         o.len = body + pre;
      }
      else
         o.full = 1;
   }
   if (o.full)
   {
      if (err && err_cap)
         sprintf(err, "%.*s", (int)(err_cap - 1), "no room for the rewritten source");
      return 0;
   }
   out[o.len] = '\0';
   return o.len;
}
