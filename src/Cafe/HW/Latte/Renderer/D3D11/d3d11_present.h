/* The Direct3D 11 renderer and the frontend: version 2 of libretro's
 * Direct3D 11 interface (libretro_d3d11.h). C89.
 *
 * The frontend's device has one immediate context, which Cemu's GPU thread
 * and a frontend presenting from a thread of its own take turns at: the
 * renderer holds the lock only while it uses the context, and when the
 * frontend has had it in between, the renderer's bindings are forgotten
 * (d3d11_device_forget_bindings). A frame goes into one present texture
 * per sync index, which the frontend reads where it is, when its thread
 * gets to it: the renderer draws into a texture only once the frontend has
 * said it is done with it, waiting for that without the lock. Version 1
 * cannot share the context across threads, so it is refused: the renderer
 * needs version 2.
 *
 * The frame is handed over with the lock held; video_refresh, which moves
 * the sync index on, is the frontend thread's (retro_run). */

#ifndef CEMU_D3D11_PRESENT_H
#define CEMU_D3D11_PRESENT_H

#include <libretro.h>
#include <libretro_d3d11.h>

#include "d3d11_device.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct d3d11_present d3d11_present;

/* Asks the frontend for version 2, before the context is made (in
 * retro_load_game, after SET_HW_RENDER): @negotiation is filled and must
 * live until retro_deinit. False where the frontend does not know the
 * negotiation (it then hands out version 1, which is refused). */
bool d3d11_present_negotiate(retro_environment_t environ_cb,
      struct retro_hw_render_context_negotiation_interface_d3d11 *negotiation);

/* The frontend's interface (GET_HW_RENDER_INTERFACE), or NULL where it is
 * not Direct3D 11's version 2 with everything a version 2 interface has */
const struct retro_hw_render_interface_d3d11 *d3d11_present_interface(retro_environment_t environ_cb);

d3d11_present *d3d11_present_new(const struct retro_hw_render_interface_d3d11 *iface, d3d11_device *d);
void d3d11_present_free(d3d11_present *p);
/* The interface asked for again (the frontend may make it anew): false
 * where it is no longer for the device the renderer has */
bool d3d11_present_set_interface(d3d11_present *p, const struct retro_hw_render_interface_d3d11 *iface);

/* The context taken, for work on it; true where the frontend had it since
 * (the renderer's bindings are then forgotten). Recursive, as the
 * frontend's lock is. */
bool d3d11_present_lock(d3d11_present *p);
void d3d11_present_unlock(d3d11_present *p);
/* How many times the context is held */
unsigned d3d11_present_held(const d3d11_present *p);

/* The texture the next frame goes into, @width x @height of @format
 * (made, or made again where those changed), once the frontend is done
 * with it. Waits for that, so never with the lock held: NULL then, and on
 * failure. */
d3d11_texture *d3d11_present_target(d3d11_present *p, uint32_t width, uint32_t height, DXGI_FORMAT format);
/* The frame in it handed to the frontend, with the lock held: false
 * without the lock, or before a target was asked for */
bool d3d11_present_hand_over(d3d11_present *p);

#ifdef __cplusplus
}
#endif

#endif
