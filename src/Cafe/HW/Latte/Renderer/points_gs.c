/* The point emulation geometry stage (points_gs.h). C89. */

#include <stdio.h>
#include <string.h>

#include "points_gs.h"

/* @text appended at @n, false past @cap */
static int put(char *out, size_t cap, size_t *n, const char *text)
{
   const size_t len = strlen(text);
   if (*n + len + 1 > cap)
      return 0;
   memcpy(out + *n, text, len + 1);
   *n += len;
   return 1;
}

static const char s_head[] =
   "#version 450\n"
   "layout(points) in;\n"
   "layout(triangle_strip, max_vertices = 4) out;\n"
   "layout(location = %d) in float _pointSizeIn[];\n"
   "layout(location = %d) out vec2 _pointCoord;\n";

/* a corner: x, y in clip space's directions (y up), its coordinate */
static const char s_corner[] =
   "   gl_Position = vec4(p.x + %s * h.x, p.y + %s * h.y, p.z, p.w);\n"
   "   _pointCoord = vec2(%s, %s);\n";

size_t points_gs_source(char *out, size_t cap, const struct points_gs_varying *v, unsigned n, float width, float height)
{
   static const char *const corner[4][4] = {
      { "-1.0", "1.0", "0.0", "0.0" }, { "1.0", "1.0", "1.0", "0.0" },
      { "-1.0", "-1.0", "0.0", "1.0" }, { "1.0", "-1.0", "1.0", "1.0" } };
   char line[256];
   size_t len = 0;
   unsigned i, c;
   if (!cap || width <= 0.0f || height <= 0.0f)
      return 0;
   sprintf(line, s_head, POINTS_GS_LOCATION, POINTS_GS_LOCATION);
   if (!put(out, cap, &len, line))
      return 0;
   for (i = 0; i < n; i++)
   {
      const char *q = v[i].flat ? "flat " : v[i].noperspective ? "noperspective " : "";
      sprintf(line, "layout(location = %d) %sin vec4 passParameterSem%uIn[];\n"
            "layout(location = %d) %sout vec4 passParameterSem%uOut;\n",
            v[i].location, q, v[i].semantic, v[i].location, q, v[i].semantic);
      if (!put(out, cap, &len, line))
         return 0;
   }
   /* half the point's side in clip space: its size in pixels, w kept */
   sprintf(line, "void main()\n{\n   vec4 p = gl_in[0].gl_Position;\n"
         "   vec2 h = vec2(%.9g, %.9g) * _pointSizeIn[0] * p.w;\n", 1.0 / width, 1.0 / height);
   if (!put(out, cap, &len, line))
      return 0;
   for (c = 0; c < 4; c++)
   {
      for (i = 0; i < n; i++)
      {
         sprintf(line, "   passParameterSem%uOut = passParameterSem%uIn[0];\n", v[i].semantic, v[i].semantic);
         if (!put(out, cap, &len, line))
            return 0;
      }
      sprintf(line, s_corner, corner[c][0], corner[c][1], corner[c][2], corner[c][3]);
      if (!put(out, cap, &len, line) || !put(out, cap, &len, "   EmitVertex();\n"))
         return 0;
   }
   if (!put(out, cap, &len, "   EndPrimitive();\n}\n"))
      return 0;
   return len;
}
