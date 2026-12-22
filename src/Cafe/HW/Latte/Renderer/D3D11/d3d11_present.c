/* The Direct3D 11 renderer and the frontend (d3d11_present.h). C89. */

#include <stdlib.h>
#include <string.h>

#include "d3d11_present.h"

#define D3D11_PRESENT_INDICES 32

struct d3d11_present
{
   const struct retro_hw_render_interface_d3d11 *iface;
   d3d11_device *d;
   unsigned held;
   /* one texture per sync index, and the one the next frame goes into */
   d3d11_texture textures[D3D11_PRESENT_INDICES];
   int current;
};

bool d3d11_present_negotiate(retro_environment_t environ_cb,
      struct retro_hw_render_context_negotiation_interface_d3d11 *negotiation)
{
   struct retro_hw_render_context_negotiation_interface probe;
   probe.interface_type = RETRO_HW_RENDER_CONTEXT_NEGOTIATION_INTERFACE_D3D11;
   probe.interface_version = 0;
   if (!environ_cb(RETRO_ENVIRONMENT_GET_HW_RENDER_CONTEXT_NEGOTIATION_INTERFACE_SUPPORT, &probe)
         || probe.interface_version < 1)
      return false;
   negotiation->interface_type = RETRO_HW_RENDER_CONTEXT_NEGOTIATION_INTERFACE_D3D11;
   negotiation->interface_version = RETRO_HW_RENDER_CONTEXT_NEGOTIATION_INTERFACE_D3D11_VERSION;
   negotiation->max_render_interface_version = RETRO_HW_RENDER_INTERFACE_D3D11_VERSION_2;
   return environ_cb(RETRO_ENVIRONMENT_SET_HW_RENDER_CONTEXT_NEGOTIATION_INTERFACE, negotiation);
}

const struct retro_hw_render_interface_d3d11 *d3d11_present_interface(retro_environment_t environ_cb)
{
   const struct retro_hw_render_interface *iface = NULL;
   const struct retro_hw_render_interface_d3d11 *d;
   if (!environ_cb(RETRO_ENVIRONMENT_GET_HW_RENDER_INTERFACE, (void *)&iface) || !iface
         || iface->interface_type != RETRO_HW_RENDER_INTERFACE_D3D11)
      return NULL;
   d = (const struct retro_hw_render_interface_d3d11 *)iface;
   if (d->interface_version < RETRO_HW_RENDER_INTERFACE_D3D11_VERSION_2 || !d->device || !d->context
         || !d->lock_context || !d->unlock_context || !d->set_texture || !d->get_sync_index
         || !d->get_sync_index_mask || !d->wait_sync_index)
      return NULL;
   return d;
}

d3d11_present *d3d11_present_new(const struct retro_hw_render_interface_d3d11 *iface, d3d11_device *d)
{
   d3d11_present *p;
   if (!iface || !d)
      return NULL;
   p = (d3d11_present *)calloc(1, sizeof(*p));
   if (!p)
      return NULL;
   p->iface = iface;
   p->d = d;
   p->current = -1;
   return p;
}

void d3d11_present_free(d3d11_present *p)
{
   unsigned i;
   if (!p)
      return;
   /* nothing of the frontend's left pointing at them */
   if (p->held == 0 && p->iface)
   {
      p->iface->lock_context(p->iface->handle);
      p->iface->set_texture(p->iface->handle, NULL);
      p->iface->unlock_context(p->iface->handle);
   }
   for (i = 0; i < D3D11_PRESENT_INDICES; i++)
      d3d11_texture_free(&p->textures[i]);
   free(p);
}

bool d3d11_present_set_interface(d3d11_present *p, const struct retro_hw_render_interface_d3d11 *iface)
{
   if (!iface || iface->device != d3d11_device_get(p->d))
      return false;
   p->iface = iface;
   return true;
}

bool d3d11_present_lock(d3d11_present *p)
{
   const bool frontend_had_it = p->iface->lock_context(p->iface->handle);
   p->held++;
   if (frontend_had_it)
      d3d11_device_forget_bindings(p->d);
   return frontend_had_it;
}

void d3d11_present_unlock(d3d11_present *p)
{
   if (!p->held)
      return;
   p->held--;
   p->iface->unlock_context(p->iface->handle);
}

unsigned d3d11_present_held(const d3d11_present *p)
{
   return p->held;
}

d3d11_texture *d3d11_present_target(d3d11_present *p, uint32_t width, uint32_t height, DXGI_FORMAT format)
{
   const unsigned mask = p->iface->get_sync_index_mask(p->iface->handle);
   const unsigned index = p->iface->get_sync_index(p->iface->handle);
   d3d11_texture *t;
   /* waiting with the lock held would wait for the frontend's thread,
    * which waits for the lock */
   if (p->held || index >= D3D11_PRESENT_INDICES || !(mask & (1u << index)))
      return NULL;
   p->iface->wait_sync_index(p->iface->handle);
   t = &p->textures[index];
   if (!t->resource || t->width != width || t->height != height || t->format != format)
   {
      d3d11_texture_free(t);
      if (!d3d11_texture_make_typed(p->d, t, D3D11_DIM_2D, format, width, height, 1, 1, 1))
         return NULL;
   }
   p->current = (int)index;
   return t;
}

bool d3d11_present_hand_over(d3d11_present *p)
{
   if (!p->held || p->current < 0)
      return false;
   p->iface->set_texture(p->iface->handle, (ID3D11Texture2D *)p->textures[p->current].resource);
   p->current = -1;
   return true;
}
