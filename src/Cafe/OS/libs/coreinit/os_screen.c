/* The guest's OSScreen (os_screen.h) */

#include <retro_endianness.h>

#include "os_screen.h"

static const int32_t s_size[OS_SCREEN_COUNT][3] =
{
   { 1280, 720, 1280 }, /* TV */
   { 896, 480, 896 }    /* DRC (values might be incorrect) */
};

bool os_screen_size(uint32_t screen, int32_t *width, int32_t *height, int32_t *pitch)
{
   if (screen >= OS_SCREEN_COUNT)
      return false;
   *width = s_size[screen][0];
   *height = s_size[screen][1];
   *pitch = s_size[screen][2];
   return true;
}

uint32_t os_screen_buffer_size(uint32_t screen)
{
   if (screen >= OS_SCREEN_COUNT)
      return 0;
   return (uint32_t)(s_size[screen][2] * s_size[screen][1]) * 4 * 2;
}

void os_screen_clear(const os_screen_t *s, uint32_t color)
{
   const uint32_t be = retro_cpu_to_be32(color);
   uint32_t *out = (uint32_t*)s->base;
   int32_t i;
   if (!s->base)
      return;
   for (i = 0; i < s->pitch * s->height; i++)
      out[i] = be;
}

static void plot(const os_screen_t *s, int64_t x, int64_t y, uint32_t be)
{
   if (x >= 0 && x < s->width && y >= 0 && y < s->height)
      ((uint32_t*)s->base)[(int32_t)y * s->pitch + (int32_t)x] = be;
}

void os_screen_put_pixel(const os_screen_t *s, int32_t x, int32_t y, uint32_t color)
{
   if (s->base)
      plot(s, x, y, retro_cpu_to_be32(color));
}

void os_screen_put_font(const os_screen_t *s, int32_t x, int32_t y, const char *str)
{
   /* cells of 16 by 24, a glyph of 14 by 25 */
   const int64_t left = (int64_t)x * 16;
   int64_t px = left;
   int64_t py = (int64_t)y * 24;
   if (!s->base || y < 0)
      return;
   for (; *str; str++)
   {
      const unsigned c = (unsigned char)*str;
      if (c == '\n')
      {
         px = left;
         py += 24;
         continue;
      }
      if (c >= OS_SCREEN_FONT_FIRST && c < OS_SCREEN_FONT_FIRST + OS_SCREEN_FONT_CHARS
            && px < s->width && py < s->height && px + 14 > 0)
      {
         const uint8_t *g = os_screen_font + (c - OS_SCREEN_FONT_FIRST) * OS_SCREEN_FONT_BYTES;
         int fy, fx;
         for (fy = 0; fy < 25; fy++)
            for (fx = 0; fx < 14; fx++)
               if ((g[fx / 8 + fy * 2] >> (7 - (fx & 7))) & 1)
                  plot(s, px + fx, py + fy, 0xFFFFFFFFu);
      }
      px += 16;
   }
}
