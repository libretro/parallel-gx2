#ifndef COREINIT_FG_BUCKET_H
#define COREINIT_FG_BUCKET_H

/* The foreground bucket's areas (64 MiB of guest memory split by the
 * console's layout) and the two coreinit keeps: the save area's header and
 * the copy area - the data passed from one title to the next, a 32-bit
 * big-endian count of bytes then the bytes, kept to the area however the
 * count reads. C89. */

#include <stdint.h>
#include <boolean.h>
#include <retro_common_api.h>

RETRO_BEGIN_DECLS

#define FG_AREA_FREE             0
#define FG_AREA_AUDIO_TRANSITION 1
#define FG_AREA_SAVE             6
#define FG_AREA_COPY             7
#define FG_AREA_COUNT            8

#define FG_FREE_SIZE 0x2800000
#define FG_SAVE_SIZE 0x1000
#define FG_COPY_SIZE 0x400000
/* the copy area's bytes after its count */
#define FG_COPY_MAX  (FG_COPY_SIZE - 4)

/* an area's offset in the bucket and its size; false for an id not one */
bool fg_area(uint32_t id, uint32_t *offset, uint32_t *size);

/* the save area, set up (and the copy area cleared) unless it already is */
void fg_save_init(uint8_t *save, uint8_t *copy);

void fg_copy_clear(uint8_t *copy);
/* the count, at most FG_COPY_MAX */
uint32_t fg_copy_size(const uint8_t *copy);
/* the bytes after those there; false (nothing written) past the area */
bool fg_copy_append(uint8_t *copy, const uint8_t *data, int32_t len);
/* cut to len bytes; false for len not below the count */
bool fg_copy_resize(uint8_t *copy, int32_t len);

RETRO_END_DECLS

#endif
