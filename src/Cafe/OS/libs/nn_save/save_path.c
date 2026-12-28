/* nn_save's paths (save_path.h). C89. */

#include <string.h>

#include "save_path.h"

typedef struct
{
   char *out;
   uint32_t size;
   uint32_t len;
   bool over;
} path_t;

static void put(path_t *p, const char *s)
{
   size_t n = strlen(s);
   /* within size - 2 characters */
   if (p->over || (uint64_t)p->len + n + 2 > p->size)
   {
      p->over = true;
      return;
   }
   memcpy(p->out + p->len, s, n);
   p->len += (uint32_t)n;
   p->out[p->len] = '\0';
}

static void put_hex(path_t *p, uint32_t v)
{
   static const char digits[] = "0123456789abcdef";
   char s[10];
   int i;
   for (i = 0; i < 8; i++)
      s[i] = digits[(v >> (28 - 4 * i)) & 0xF];
   s[8] = '/';
   s[9] = '\0';
   put(p, s);
}

static void begin(path_t *p, char *out, uint32_t size)
{
   p->out  = out;
   p->size = size;
   p->len  = 0;
   p->over = size < 2;
   if (size)
      out[0] = '\0';
}

static bool end(path_t *p)
{
   if (p->over && p->size)
      p->out[0] = '\0';
   return !p->over;
}

bool save_path_own(char *out, uint32_t size, uint32_t persistent_id,
      const char *sub)
{
   path_t p;
   begin(&p, out, size);
   put(&p, "/vol/save/");
   if (persistent_id)
      put_hex(&p, persistent_id);
   else
      put(&p, "common/");
   if (sub)
      put(&p, sub);
   return end(&p);
}

bool save_path_other(char *out, uint32_t size, uint64_t title_id,
      uint32_t persistent_id, const char *sub)
{
   path_t p;
   begin(&p, out, size);
   put(&p, "/vol/storage_mlc01/usr/save/");
   put_hex(&p, (uint32_t)(title_id >> 32));
   put_hex(&p, (uint32_t)title_id);
   put(&p, "user/");
   if (persistent_id)
      put_hex(&p, persistent_id);
   else
      put(&p, "common/");
   if (sub)
      put(&p, sub);
   return end(&p);
}

bool save_path_title_dir(char *out, uint32_t size, uint32_t high,
      uint32_t low, int depth)
{
   path_t p;
   begin(&p, out, size);
   put(&p, "/vol/storage_mlc01/usr/save/");
   put_hex(&p, high);
   if (depth >= 1)
      put_hex(&p, low);
   if (depth >= 2)
      put(&p, "meta/");
   return end(&p);
}
