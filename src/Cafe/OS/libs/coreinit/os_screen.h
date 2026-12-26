#ifndef COREINIT_OS_SCREEN_H
#define COREINIT_OS_SCREEN_H

/* The guest's OSScreen: its two screens' sizes, and drawing into the
 * screen's buffer being drawn (big-endian 32-bit pixels at a host address,
 * NULL if none is set), everything outside it left alone. C89. */

#include <stdint.h>
#include <boolean.h>
#include <retro_common_api.h>

RETRO_BEGIN_DECLS

#define OS_SCREEN_COUNT 2
#define OS_SCREEN_FONT_FIRST '!'
#define OS_SCREEN_FONT_CHARS 94
#define OS_SCREEN_FONT_BYTES 50

typedef struct
{
   uint8_t *base;
   int32_t width;
   int32_t height;
   int32_t pitch; /* in pixels */
} os_screen_t;

extern const uint8_t os_screen_font[OS_SCREEN_FONT_CHARS * OS_SCREEN_FONT_BYTES];

/* the screen's size; false for one past the two */
bool os_screen_size(uint32_t screen, int32_t *width, int32_t *height, int32_t *pitch);
/* both its buffers, in bytes; 0 for one past the two */
uint32_t os_screen_buffer_size(uint32_t screen);
void os_screen_clear(const os_screen_t *s, uint32_t color);
void os_screen_put_pixel(const os_screen_t *s, int32_t x, int32_t y, uint32_t color);
/* text at character cell (x, y), 16 by 24 pixels each, a newline back to x
 * a cell lower; characters past the font advance a cell */
void os_screen_put_font(const os_screen_t *s, int32_t x, int32_t y, const char *str);

RETRO_END_DECLS

#endif
