/* The Direct3D 12 renderer and the frontend: version 2 of libretro's
 * Direct3D 12 interface. C89.
 *
 * The GPU thread draws each frame into the next of D3D12_PRESENT_FRAMES
 * textures of the core's, moves it to the state the frontend wants,
 * submits, and publishes it with the fence value that submit signals; the
 * frontend's thread takes the latest published in retro_run and hands it
 * over (set_texture_fenced), so the frontend reads it once the GPU has
 * drawn it. Neither thread waits for the other, and the frontend's
 * interface is only ever called on its own thread. A texture is drawn into
 * again D3D12_PRESENT_FRAMES frames later, after the frontend's reads of it
 * on the same queue: the core runs at most a frame ahead of retro_run. */

#ifndef CEMU_D3D12_PRESENT_H
#define CEMU_D3D12_PRESENT_H

#include <libretro.h>
#include <libretro_d3d12.h>

#include "d3d12_texture.h"

#ifdef __cplusplus
extern "C" {
#endif

#define D3D12_PRESENT_FRAMES 3

typedef struct d3d12_present d3d12_present;

/* Asks the frontend for version 2, before the context is made (in
 * retro_load_game, after SET_HW_RENDER): false where it cannot negotiate.
 * @negotiation must outlive the context. */
bool d3d12_present_negotiate(retro_environment_t environ_cb,
      struct retro_hw_render_context_negotiation_interface_d3d12 *negotiation);

/* The frontend's interface (GET_HW_RENDER_INTERFACE), or NULL where it is
 * not version 2 or lacks what the renderer calls */
const struct retro_hw_render_interface_d3d12 *d3d12_present_interface(retro_environment_t environ_cb);

d3d12_present *d3d12_present_new(const struct retro_hw_render_interface_d3d12 *iface, d3d12_device *d);
/* (the frontend's thread, the GPU thread stopped) */
void d3d12_present_free(d3d12_present *p);

/* ---- the GPU thread ---- */

/* The texture the next frame goes into, @width x @height of @format (a
 * render target): NULL where it cannot be made */
d3d12_texture *d3d12_present_target(d3d12_present *p, uint32_t width, uint32_t height, DXGI_FORMAT format);
/* The frame in it moved to the state the frontend wants, what was recorded
 * submitted, and the frame published: false without a target */
bool d3d12_present_hand_over(d3d12_present *p);

/* ---- the frontend's thread ---- */

/* The interface asked for again (the frontend may make it anew): false
 * where it is another device's */
bool d3d12_present_set_interface(d3d12_present *p, const struct retro_hw_render_interface_d3d12 *iface);
/* The latest frame published handed to the frontend where it is new:
 * whether there is a frame at all */
bool d3d12_present_show(d3d12_present *p);

#ifdef __cplusplus
}
#endif

#endif
