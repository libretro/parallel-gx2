/* The foreground bucket's areas (fg_bucket.h). C89. */

#include <string.h>

#include <retro_endianness.h>

#include "fg_bucket.h"

static const uint32_t fg_areas[FG_AREA_COUNT][3] =
{
   /* id, offset, size */
   { 0, 0x0000000, FG_FREE_SIZE },
   { 7, 0x2800000, FG_COPY_SIZE },
   { 1, 0x2C00000, 0x900000 },
   { 2, 0x3500000, 0x3C0000 },
   { 3, 0x38C0000, 0x1C0000 },
   { 4, 0x3A80000, 0x3C0000 },
   { 5, 0x3E40000, 0x1BF000 },
   { 6, 0x3FFF000, FG_SAVE_SIZE }
};

/* 'Save' */
#define FG_SAVE_MAGIC 0x53617665u

bool fg_area(uint32_t id, uint32_t *offset, uint32_t *size)
{
   int i;
   for (i = 0; i < FG_AREA_COUNT; i++)
   {
      if (fg_areas[i][0] == id)
      {
         if (offset)
            *offset = fg_areas[i][1];
         if (size)
            *size = fg_areas[i][2];
         return true;
      }
   }
   return false;
}

void fg_save_init(uint8_t *save, uint8_t *copy)
{
   if (retro_get_unaligned_32be(save) == FG_SAVE_MAGIC)
      return;
   memset(save, 0, FG_SAVE_SIZE);
   memset(copy, 0, FG_COPY_SIZE);
   retro_set_unaligned_32be(save, FG_SAVE_MAGIC);
   retro_set_unaligned_32be(save + 8, 0x300);
}

void fg_copy_clear(uint8_t *copy)
{
   retro_set_unaligned_32be(copy, 0);
}

uint32_t fg_copy_size(const uint8_t *copy)
{
   uint32_t n = retro_get_unaligned_32be((void*)copy);
   return n > FG_COPY_MAX ? FG_COPY_MAX : n;
}

bool fg_copy_append(uint8_t *copy, const uint8_t *data, int32_t len)
{
   uint32_t cur = retro_get_unaligned_32be(copy);
   if (len < 0 || (uint64_t)cur + (uint32_t)len > FG_COPY_MAX)
      return false;
   memcpy(copy + 4 + cur, data, (size_t)len);
   retro_set_unaligned_32be(copy, cur + (uint32_t)len);
   return true;
}

bool fg_copy_resize(uint8_t *copy, int32_t len)
{
   int32_t cur = (int32_t)retro_get_unaligned_32be(copy);
   if (len < 0 || len >= cur)
      return false;
   retro_set_unaligned_32be(copy, (uint32_t)len);
   return true;
}
