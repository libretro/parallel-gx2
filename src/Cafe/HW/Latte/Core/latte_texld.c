/* The texture loader's surface walk in C89 (latte_texld.h) */

#include <string.h>
#include <retro_inline.h>

#include "latte_texld.h"

uint8_t *texld_get_input(texld_t *ld, int32_t x, int32_t y)
{
   uint32_t tx = (uint32_t)(x / ld->stepX);
   uint32_t ty = (uint32_t)(y / ld->stepY);
   uint32_t tm = (uint32_t)ld->tileMode;
   uint32_t offset;
   if (tm == ADDR_TM_LINEAR_GENERAL || tm == ADDR_TM_LINEAR_ALIGNED)
      offset = addrlib_addr_linear(tx, ty, ld->sliceIndex, 0, ld->bpp,
            (uint32_t)ld->pitch, ld->surfaceInfoHeight, ld->surfaceInfoDepth);
   else if (tm == ADDR_TM_1D_TILED_THIN1 || tm == ADDR_TM_1D_TILED_THICK)
      offset = addrlib_addr_micro(tx, ty, ld->sliceIndex, ld->bpp,
            (uint32_t)ld->pitch, ld->surfaceInfoHeight, tm, 0);
   else
      offset = addrlib_addr_macro_cached(tx, ty, &ld->computeAddrInfo);
   return ld->inputData + offset;
}

uint8_t *texld_get_input_linear(texld_t *ld, int32_t x, int32_t y)
{
   return ld->inputData + addrlib_addr_linear((uint32_t)(x / ld->stepX),
         (uint32_t)(y / ld->stepY), ld->sliceIndex, 0, ld->bpp,
         (uint32_t)ld->pitch, ld->surfaceInfoHeight, ld->surfaceInfoDepth);
}

/* one texel between the surface (s) and the image (d) */
#define MOVE(d, s, n, encode) \
   do { if (encode) memcpy((s), (d), (n)); else memcpy((d), (s), (n)); } \
   while (0)

/* A 2D thin1 level's whole 8x8 tiles, a pixel index table a tile: each
 * texel at its place in the tile, past 256 bytes in tile groups of 8 */
#define TILES_8X8(N, E) \
static void tiles_##N##_##E(texld_t *ld, uint8_t *data, int32_t cx, \
      int32_t cy) \
{ \
   const uint16_t *table = ld->computeAddrInfo.microTilePixelIndexTable \
      + ((ld->computeAddrInfo.slice & 7) << 6); \
   uint32_t off[64]; \
   int32_t xt, yt, ry, rx; \
   for (rx = 0; rx < 64; rx++) \
   { \
      uint32_t e = (uint32_t)table[rx] * (N); \
      if ((N) * 64 > 256) \
         e = (e & 0xFF) | ((e & ~0xFFu) << 3); \
      off[rx] = e; \
   } \
   for (yt = 0; yt < cy; yt += 8) \
      for (xt = 0; xt < cx; xt += 8) \
      { \
         const uint8_t *in = ld->inputData \
            + addrlib_addr_macro_cached_tm04((uint32_t)xt, (uint32_t)yt, \
                  &ld->computeAddrInfo); \
         for (ry = 0; ry < 8; ry++) \
         { \
            uint8_t *out = data + ((yt + ry) * ld->decodedTexelCountX + xt) \
               * (N); \
            const uint32_t *o = off + (ry << 3); \
            for (rx = 0; rx < 8; rx++) \
               MOVE(out + rx * (N), (uint8_t *)in + o[rx], (N), E); \
         } \
      } \
}

TILES_8X8(1, 0)
TILES_8X8(1, 1)
TILES_8X8(2, 0)
TILES_8X8(2, 1)
TILES_8X8(4, 0)
TILES_8X8(4, 1)
TILES_8X8(8, 0)
TILES_8X8(8, 1)
TILES_8X8(16, 0)
TILES_8X8(16, 1)

/* The same for microtile type 0, a tile's row at once: its first texel's
 * place, then the rest in runs (8 bytes: pairs 4 texels apart; 4 bytes:
 * fours 8 apart; 1 byte: all 8) */
#define ROWS_8X8(N, RUN, GAP, E) \
static void rows_##N##_##E(texld_t *ld, uint8_t *data, int32_t cx, \
      int32_t cy) \
{ \
   const uint16_t *table = ld->computeAddrInfo.microTilePixelIndexTable \
      + ((ld->computeAddrInfo.slice & 7) << 6); \
   int32_t xt, yt, ry; \
   for (yt = 0; yt < cy; yt += 8) \
      for (xt = 0; xt < cx; xt += 8) \
      { \
         uint32_t base = addrlib_addr_macro_cached_tm04((uint32_t)xt, \
               (uint32_t)yt, &ld->computeAddrInfo); \
         for (ry = 0; ry < 8; ry++) \
         { \
            uint8_t *out = data + ((yt + ry) * ld->decodedTexelCountX + xt) \
               * (N); \
            uint32_t e = (uint32_t)table[ry << 3] * (N); \
            uint8_t *in; \
            int k; \
            if ((N) * 64 > 256) \
               e = (e & 0xFF) | ((e & ~0xFFu) << 3); \
            in = ld->inputData + base + e; \
            for (k = 0; k < 8 / (RUN); k++) \
               MOVE(out + k * (RUN) * (N), in + k * (GAP) * (N), \
                     (RUN) * (N), E); \
         } \
      } \
}

ROWS_8X8(8, 2, 4, 0)
ROWS_8X8(8, 2, 4, 1)
ROWS_8X8(4, 4, 8, 0)
ROWS_8X8(4, 4, 8, 1)
ROWS_8X8(1, 8, 8, 0)
ROWS_8X8(1, 8, 8, 1)

/* the texels past the whole tiles: the right border of the tiles' rows,
 * then the rows below them */
#define BORDERS(N, E) \
static void borders_##N##_##E(texld_t *ld, uint8_t *data, int32_t cx, \
      int32_t cy, int32_t fx, int32_t fy) \
{ \
   int32_t x, y; \
   for (y = 0; y < cy; y++) \
   { \
      int32_t from = y < fy ? fx : 0; \
      uint8_t *out = data + (y * ld->decodedTexelCountX + from) * (N); \
      for (x = from; x < cx; x++, out += (N)) \
         MOVE(out, ld->inputData + addrlib_addr_macro_cached_tm04( \
                  (uint32_t)x, (uint32_t)y, &ld->computeAddrInfo), (N), \
               E); \
   } \
}

/* any other tile mode, texel by texel, the address function by the tile
 * mode */
#define TEXELS(N, E) \
static void texels_##N##_##E(texld_t *ld, uint8_t *data) \
{ \
   uint32_t tm = (uint32_t)ld->tileMode; \
   int32_t x, y; \
   for (y = 0; y < ld->height; y += ld->stepY) \
   { \
      uint8_t *out = data + (y / ld->stepY) * ld->decodedTexelCountX * (N); \
      uint32_t ty  = (uint32_t)(y / ld->stepY); \
      if (tm == ADDR_TM_LINEAR_GENERAL || tm == ADDR_TM_LINEAR_ALIGNED) \
         for (x = 0; x < ld->width; x += ld->stepX, out += (N)) \
            MOVE(out, ld->inputData + addrlib_addr_linear( \
                     (uint32_t)(x / ld->stepX), ty, ld->sliceIndex, 0, \
                     ld->bpp, (uint32_t)ld->pitch, ld->surfaceInfoHeight, \
                     ld->surfaceInfoDepth), (N), E); \
      else if (tm == ADDR_TM_1D_TILED_THIN1 || tm == ADDR_TM_1D_TILED_THICK) \
         for (x = 0; x < ld->width; x += ld->stepX, out += (N)) \
            MOVE(out, ld->inputData + addrlib_addr_micro( \
                     (uint32_t)(x / ld->stepX), ty, ld->sliceIndex, ld->bpp, \
                     (uint32_t)ld->pitch, ld->surfaceInfoHeight, tm, 0), \
                  (N), E); \
      else \
         for (x = 0; x < ld->width; x += ld->stepX, out += (N)) \
            MOVE(out, ld->inputData + addrlib_addr_macro_cached( \
                     (uint32_t)(x / ld->stepX), ty, &ld->computeAddrInfo), \
                  (N), E); \
   } \
}

BORDERS(1, 0)
BORDERS(1, 1)
BORDERS(2, 0)
BORDERS(2, 1)
BORDERS(4, 0)
BORDERS(4, 1)
BORDERS(8, 0)
BORDERS(8, 1)
BORDERS(16, 0)
BORDERS(16, 1)
TEXELS(1, 0)
TEXELS(1, 1)
TEXELS(2, 0)
TEXELS(2, 1)
TEXELS(4, 0)
TEXELS(4, 1)
TEXELS(8, 0)
TEXELS(8, 1)
TEXELS(16, 0)
TEXELS(16, 1)

#define ALL(F, E) \
   switch (n) \
   { \
      case 1:  F(1, E); break; \
      case 2:  F(2, E); break; \
      case 4:  F(4, E); break; \
      case 8:  F(8, E); break; \
      case 16: F(16, E); break; \
   }
#define THIN1(N, E) \
   do { \
      if (((N) == 1 || (N) == 4 || (N) == 8) && rows) \
         ROWS_OF(N, E); \
      else \
         tiles_##N##_##E(ld, data, fx, fy); \
      borders_##N##_##E(ld, data, cx, cy, fx, fy); \
   } while (0)
#define ROWS_OF(N, E) rows_of_##N(ld, data, fx, fy, E)
#define TEXELS_OF(N, E) texels_##N##_##E(ld, data)

/* the rows variants there are, by encode */
static void rows_of_1(texld_t *ld, uint8_t *d, int32_t fx, int32_t fy, int e)
{
   if (e) rows_1_1(ld, d, fx, fy); else rows_1_0(ld, d, fx, fy);
}
static void rows_of_4(texld_t *ld, uint8_t *d, int32_t fx, int32_t fy, int e)
{
   if (e) rows_4_1(ld, d, fx, fy); else rows_4_0(ld, d, fx, fy);
}
static void rows_of_8(texld_t *ld, uint8_t *d, int32_t fx, int32_t fy, int e)
{
   if (e) rows_8_1(ld, d, fx, fy); else rows_8_0(ld, d, fx, fy);
}
/* no row variants for 2 and 16 bytes */
#define rows_of_2(ld, d, fx, fy, e) ((void)0)
#define rows_of_16(ld, d, fx, fy, e) ((void)0)

void texld_copy(texld_t *ld, uint8_t *data, uint32_t n, int compressed,
      int encode)
{
   int32_t cx = compressed ? (ld->width + 3) / 4 : ld->width;
   int32_t cy = compressed ? (ld->height + 3) / 4 : ld->height;
   uint32_t tm = (uint32_t)ld->tileMode;
   int32_t y;

   if (n != 1 && n != 2 && n != 4 && n != 8 && n != 16)
      return;
   if (tm == ADDR_TM_2D_TILED_THIN1 && ld->computeAddrInfo.numSamples == 1)
   {
      /* whole tiles (microtile type 0 a tile row at once, at 1, 4 and 8
       * bytes), then the right border and the bottom one */
      int32_t fx = cx & ~7;
      int32_t fy = cy & ~7;
      int rows = ld->computeAddrInfo.microTileType == 0;
      if (encode)
      {
         ALL(THIN1, 1)
      }
      else
      {
         ALL(THIN1, 0)
      }
      return;
   }
   if (tm == ADDR_TM_LINEAR_ALIGNED)
   {
      /* the rows lie side by side: the level's height of them a slice */
      uint32_t slice = ld->sliceIndex * (uint32_t)ld->height
         * (uint32_t)ld->pitch;
      for (y = 0; y < cy; y++)
      {
         uint8_t *out = data + y * ld->decodedTexelCountX * (int32_t)n;
         uint8_t *in  = ld->inputData
            + ((uint32_t)ld->pitch * (uint32_t)y + slice) * n;
         MOVE(out, in, (size_t)cx * n, encode);
      }
      return;
   }
   if (encode)
   {
      ALL(TEXELS_OF, 1)
   }
   else
   {
      ALL(TEXELS_OF, 0)
   }
}

void texld_convert_5551(texld_t *ld, uint8_t *data, int kind)
{
   int32_t x, y;
   for (y = 0; y < ld->height; y++)
   {
      uint8_t *row = data + (size_t)y * ld->decodedTexelCountX * 2;
      for (x = 0; x < ld->width; x++)
      {
         uint16_t v, r;
         memcpy(&v, row + x * 2, 2);
         if (kind == TEXLD_5551_SWAP_RB)
            r = (uint16_t)(((v >> 10) & 0x1F) | ((v << 10) & (0x1F << 10))
                  | (v & ((0x1F << 5) | 0x8000)));
         else
            r = (uint16_t)(((v & 0x1F) << 11) | (((v >> 5) & 0x1F) << 6)
                  | (((v >> 10) & 0x1F) << 1) | ((v >> 15) & 1));
         memcpy(row + x * 2, &r, 2);
      }
   }
}

void texld_write_linear_rows(texld_t *ld, const uint8_t *in, uint32_t pitch,
      uint32_t n)
{
   uint32_t slice = ld->sliceIndex * ld->surfaceInfoHeight
      * (uint32_t)ld->pitch;
   int32_t y;
   for (y = 0; y < ld->height; y++)
      memcpy(ld->inputData + ((uint32_t)ld->pitch * (uint32_t)y + slice) * n,
            in + (size_t)y * pitch, (size_t)ld->width * n);
}

void texld_write_linear_texels(texld_t *ld, const uint8_t *in,
      uint32_t pitch, uint32_t n)
{
   int32_t x, y;
   for (y = 0; y < ld->height; y += ld->stepY)
   {
      const uint8_t *row = in + (size_t)y * pitch;
      for (x = 0; x < ld->width; x += ld->stepX, row += n)
         memcpy(texld_get_input_linear(ld, x, y), row, n);
   }
}

void texld_write_texels(texld_t *ld, const uint8_t *in, uint32_t pitch,
      uint32_t n)
{
   int32_t x, y;
   for (y = 0; y < ld->height; y++)
   {
      const uint8_t *row = in + (size_t)y * pitch;
      for (x = 0; x < ld->width; x++, row += n)
         memcpy(texld_get_input(ld, x, y), row, n);
   }
}
