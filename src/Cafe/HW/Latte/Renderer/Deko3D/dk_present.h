/* The deko3d renderer and the frontend: libretro's deko3d interface
 * (libretro_deko3d.h, RETRO_HW_CONTEXT_DEKO3D). C89.
 *
 * The frontend reads the image it is given where it is, until the wait for
 * the sync index it was given under has returned, and only on the thread
 * that calls retro_run. So a frame goes into one of DK_PRESENT_SLOTS images
 * of the renderer's: the GPU thread takes a free one (never waiting: a frame
 * with none free is not handed over), copies the picture in, signals a
 * fence after it on its queue and publishes it; retro_run hands the latest
 * published one to the frontend with that fence, and frees those the
 * frontend is done with - one given under the current sync index, which the
 * frontend waited before retro_run, that is no longer the one it shows. A
 * published frame that a newer one replaces before retro_run took it is
 * freed by whichever thread took it out. Each slot's state is atomic: no
 * lock, no wait, on either thread.
 *
 * The picture's first row is its top: the frontend is told so
 * (bottom_left_origin false at SET_HW_RENDER). */

#ifndef CEMU_DK_PRESENT_H
#define CEMU_DK_PRESENT_H

/* deko3d's header first, as a C89 build takes it (dk_include.h) */
#include "dk_texture.h"
#include <libretro.h>
#include <libretro_deko3d.h>

#ifdef __cplusplus
extern "C" {
#endif

/* the most frames the frontend keeps (three), one it shows, one published
 * and one being written */
#define DK_PRESENT_SLOTS 6

typedef struct dk_present dk_present;

/* The frontend's interface (GET_HW_RENDER_INTERFACE), or NULL where it is
 * not deko3d's, of this version, with everything it has */
const struct retro_hw_render_interface_deko3d *dk_present_interface(retro_environment_t environ_cb);

dk_present *dk_present_new(const struct retro_hw_render_interface_deko3d *iface, dk_device *d);
/* The images freed (their memory once the renderer's GPU work is done):
 * after dk_present_withdraw */
void dk_present_free(dk_present *p);

/* ---- the GPU thread ---- */

/* The image the next frame goes into, @width x @height (made, or made
 * again where the size changed): NULL where none is free, or on failure */
dk_texture *dk_present_target(dk_present *p, uint32_t width, uint32_t height);
/* What was recorded submitted, a fence signalled after it, and the frame
 * published: false before a target was asked for */
bool dk_present_hand_over(dk_present *p);

/* ---- the frontend's thread (retro_run) ---- */

/* The interface asked for again (the frontend may make it anew): false
 * where it is no longer for the device the renderer has */
bool dk_present_set_interface(dk_present *p, const struct retro_hw_render_interface_deko3d *iface);
/* The latest published frame handed to the frontend, those it is done
 * with freed: false while no frame was ever published (nothing to show) */
bool dk_present_show(dk_present *p);
/* The frontend given no image, and its reads under the current index
 * waited for: before teardown */
void dk_present_withdraw(dk_present *p);

#ifdef __cplusplus
}
#endif

#endif
