/* A vertex shader's motion variant from its GLSL (glsl_motion.h). C89. */

#include <stdio.h>
#include <string.h>

#include "glsl_motion.h"

static const char s_block[] =
   "layout(binding = 1, std140) uniform MotionPush\n"
   "{\n"
   "   uint motion_first;\n"
   "   int motion_prev;\n"
   "   int motion_base_vertex;\n"
   "   int motion_base_instance;\n"
   "   uint motion_per_instance;\n"
   "   uint motion_pad;\n"
   "   float motion_width;\n"
   "   float motion_height;\n"
   "};\n";

static const char s_history[] =
   "layout(binding = 7, std430) buffer MotionHistory\n"
   "{\n"
   "   vec4 motion_history[];\n"
   "};\n";

static const char s_main[] =
   "void main()\n"
   "{\n"
   "   motion_main();\n"
   "   uint motion_at = uint(gl_VertexIndex - motion_base_vertex)\n"
   "      + uint(gl_InstanceIndex - motion_base_instance) * motion_per_instance;\n"
   "   motion_cur = gl_Position;\n"
   "   motion_was = motion_prev < 0 ? gl_Position : motion_history[uint(motion_prev) + motion_at];\n"
   "   motion_history[motion_first + motion_at] = gl_Position;\n"
   "}\n";

static const char s_pixel[] =
   "void main()\n"
   "{\n"
   "   vec2 c = motion_cur.xy / motion_cur.w;\n"
   "   vec2 w = motion_was.xy / motion_was.w;\n"
   "   motion_vector = (w - c) * vec2(0.5 * motion_width, -0.5 * motion_height);\n"
   "}\n";

/* The highest location the source declares an output at, -1 for none:
 * "layout(location = N)" with "out" after it before the line ends */
static int max_out_location(const char *src, size_t len)
{
   static const char key[] = "layout(location = ";
   const size_t k = sizeof(key) - 1;
   int best = -1;
   size_t i = 0;
   while (i + k < len)
   {
      const char *at = (const char *)memchr(src + i, 'l', len - i);
      size_t j;
      int n = 0;
      if (!at)
         break;
      i = (size_t)(at - src);
      if (i + k >= len || memcmp(src + i, key, k))
      {
         i++;
         continue;
      }
      j = i + k;
      if (j >= len || src[j] < '0' || src[j] > '9')
      {
         i = j;
         continue;
      }
      while (j < len && src[j] >= '0' && src[j] <= '9')
         n = n * 10 + (src[j++] - '0');
      /* an output: " out " or a qualifier then " out " before the line's end */
      {
         size_t e = j;
         while (e < len && src[e] != '\n' && src[e] != ';')
            e++;
         for (; j + 4 <= e; j++)
            if (!memcmp(src + j, " out ", 5) || !memcmp(src + j, " out\t", 5))
            {
               if (n > best)
                  best = n;
               break;
            }
         i = e;
      }
   }
   return best;
}

/* The first "void main()" at the start of a line */
static const char *find_main(const char *src, size_t len)
{
   static const char key[] = "void main()";
   const size_t k = sizeof(key) - 1;
   size_t i;
   for (i = 0; i + k <= len; i++)
      if ((i == 0 || src[i - 1] == '\n') && !memcmp(src + i, key, k))
         return src + i;
   return NULL;
}

size_t glsl_motion_variant(const char *src, size_t len, char *out, size_t cap, unsigned *location)
{
   const char *main_at = find_main(src, len);
   char outs[160];
   size_t head, n, need;
   unsigned loc;
   if (!main_at)
      return 0;
   loc = (unsigned)(max_out_location(src, len) + 1);
   if (loc + 2 > GLSL_MOTION_LOCATIONS)
      return 0;
   sprintf(outs, "layout(location = %u) out vec4 motion_cur;\nlayout(location = %u) out vec4 motion_was;\n", loc, loc + 1);
   head = (size_t)(main_at - src);
   need = head + (sizeof(s_block) - 1) + (sizeof(s_history) - 1) + strlen(outs) + (len - head)
      + 2 /* "motion_" over "main" */ + 1 + (sizeof(s_main) - 1) + 1;
   if (need > cap)
      return 0;
   n = 0;
   memcpy(out + n, src, head);
   n += head;
   memcpy(out + n, s_block, sizeof(s_block) - 1);
   n += sizeof(s_block) - 1;
   memcpy(out + n, s_history, sizeof(s_history) - 1);
   n += sizeof(s_history) - 1;
   memcpy(out + n, outs, strlen(outs));
   n += strlen(outs);
   /* the shader's main, renamed */
   memcpy(out + n, "void motion_main()", 18);
   n += 18;
   memcpy(out + n, main_at + 11, len - head - 11);
   n += len - head - 11;
   out[n++] = '\n';
   memcpy(out + n, s_main, sizeof(s_main) - 1);
   n += sizeof(s_main) - 1;
   out[n] = '\0';
   if (location)
      *location = loc;
   return n;
}

size_t glsl_motion_pixel(unsigned location, char *out, size_t cap)
{
   char ins[192];
   size_t n = 0, a;
   if (location + 2 > GLSL_MOTION_LOCATIONS)
      return 0;
   sprintf(ins, "layout(location = %u) in vec4 motion_cur;\nlayout(location = %u) in vec4 motion_was;\n"
         "layout(location = 0) out vec2 motion_vector;\n", location, location + 1);
   a = 13 + (sizeof(s_block) - 1) + strlen(ins) + (sizeof(s_pixel) - 1) + 1;
   if (a > cap)
      return 0;
   memcpy(out + n, "#version 450\n", 13);
   n += 13;
   memcpy(out + n, s_block, sizeof(s_block) - 1);
   n += sizeof(s_block) - 1;
   memcpy(out + n, ins, strlen(ins));
   n += strlen(ins);
   memcpy(out + n, s_pixel, sizeof(s_pixel) - 1);
   n += sizeof(s_pixel) - 1;
   out[n] = '\0';
   return n;
}
