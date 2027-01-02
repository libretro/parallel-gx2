#ifndef GX2_APER_H
#define GX2_APER_H

/* GX2's tiling apertures: a linear window onto a tiled surface's mip and
 * slice, in a 32 MB area of its own. Their table, where a new one goes in
 * the area, its size, and the copy of its pixels between the window and
 * the surface (C89). */

#include <stdint.h>
#include <retro_common_api.h>

#include "Cafe/HW/Latte/LatteAddrLib/latte_addrlib.h"

RETRO_BEGIN_DECLS

#define GX2AP_MAX       32
#define GX2AP_AREA_ADDR 0xE8000000u
#define GX2AP_AREA_SIZE 0x02000000u

typedef struct
{
   uint32_t addr;
   uint32_t size;
   uint32_t handle;
   uint32_t endian;
   uint8_t  surface[0x74]; /* the guest's GX2Surface, as it was */
   uint32_t slice;
   uint32_t mip;
} gx2ap_t;

typedef struct
{
   gx2ap_t ap[GX2AP_MAX];
   int32_t count;
} gx2ap_table_t;

/* the copy of an aperture's pixels, worked out from its surface */
typedef struct
{
   addrlib_cached_t cached;
   uint32_t out_addr;   /* the mip's guest address */
   uint32_t format;
   uint32_t dim;
   uint32_t levels;
   uint32_t swizzle;
   uint32_t image_addr;
   uint32_t mip_addr;
   uint32_t pitch;
   uint32_t height;     /* the address layout's */
   uint32_t depth;      /* at least 1 */
   uint32_t bpp;
   uint32_t tile_mode;  /* the hardware's */
   int32_t  width_px;
   int32_t  height_px;
   int32_t  width;      /* in blocks */
   int32_t  rows;
   int      compressed;
   int      fast;       /* the base image at 2D thin1, 32 bits, not
                         * compressed: the texture loader's own loops */
} gx2ap_copy_t;

/* the aperture size of a surface's mip: its level 0 pitch by the mip's
 * rows, rounded to 4; 0 for a mip past the surface's levels or the 13 mip
 * offsets, where there is none */
uint32_t gx2ap_size(const uint8_t *surface, uint32_t mip);
/* where an aperture of size bytes goes in the area: the first 4 KB
 * aligned range past the others; 0 for none left */
uint32_t gx2ap_place(const gx2ap_table_t *table, uint32_t size);
/* an aperture into the table; 0 where it is full */
int gx2ap_add(gx2ap_table_t *table, uint32_t addr, uint32_t size,
      uint32_t handle, uint32_t endian, const uint8_t *surface,
      uint32_t slice, uint32_t mip);
/* the index of the aperture of a handle; -1 for none */
int32_t gx2ap_find(const gx2ap_table_t *table, uint32_t handle);
/* an aperture out of the table, the last put in its place */
void gx2ap_remove(gx2ap_table_t *table, int32_t index);

/* the copy of an aperture; 0 for a bit depth or tile mode not copied */
int gx2ap_plan(gx2ap_copy_t *copy, const gx2ap_t *ap);
/* the pixels between the window (aperture) and the mip (surface): to the
 * surface for write, else from it; not for a fast copy */
void gx2ap_copy(const gx2ap_copy_t *copy, uint8_t *aperture,
      uint8_t *surface, int write);

RETRO_END_DECLS

#endif
