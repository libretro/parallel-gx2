/* The Direct3D 12 renderer and the frontend: version 2 of libretro's
 * Direct3D 12 interface. A texture of the core's for each sync index the
 * frontend has; the next frame drawn into the one for the index it says,
 * once it has finished with that texture's last frame; the frame handed
 * over with the fence value the core's last submit signals, so the
 * frontend reads it once the GPU has drawn it and the core never waits
 * for that. C89. */

#ifndef CEMU_D3D12_PRESENT_H
#define CEMU_D3D12_PRESENT_H

#include <libretro.h>
#include <libretro_d3d12.h>

#include "d3d12_texture.h"

#ifdef __cplusplus
extern "C" {
#endif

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
void d3d12_present_free(d3d12_present *p);
/* The interface asked for again (the frontend may make it anew): false
 * where it is another device's */
bool d3d12_present_set_interface(d3d12_present *p, const struct retro_hw_render_interface_d3d12 *iface);

/* The texture the next frame goes into, @width x @height of @format (a
 * render target), once the frontend has finished with what it held for
 * this sync index: NULL where the frontend's index is not one it said it
 * has, or the texture cannot be made */
d3d12_texture *d3d12_present_target(d3d12_present *p, uint32_t width, uint32_t height, DXGI_FORMAT format);
/* The frame in it moved to the state the frontend wants, what was recorded
 * submitted, and the texture handed over with the fence value that submit
 * signals: false without a target */
bool d3d12_present_hand_over(d3d12_present *p);

#ifdef __cplusplus
}
#endif

#endif
