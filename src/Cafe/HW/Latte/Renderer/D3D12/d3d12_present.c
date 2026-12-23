/* The Direct3D 12 renderer and the frontend (d3d12_present.h). C89. */

#include <stdlib.h>
#include <string.h>

#include "d3d12_present.h"

#define D3D12_PRESENT_INDICES 32

struct d3d12_present
{
   const struct retro_hw_render_interface_d3d12 *iface;
   d3d12_device *d;
   /* one texture per sync index, and the one the next frame goes into */
   d3d12_texture textures[D3D12_PRESENT_INDICES];
   int current;
};

bool d3d12_present_negotiate(retro_environment_t environ_cb,
      struct retro_hw_render_context_negotiation_interface_d3d12 *negotiation)
{
   struct retro_hw_render_context_negotiation_interface probe;
   probe.interface_type = RETRO_HW_RENDER_CONTEXT_NEGOTIATION_INTERFACE_D3D12;
   probe.interface_version = 0;
   if (!environ_cb(RETRO_ENVIRONMENT_GET_HW_RENDER_CONTEXT_NEGOTIATION_INTERFACE_SUPPORT, &probe)
         || probe.interface_version < 1)
      return false;
   negotiation->interface_type = RETRO_HW_RENDER_CONTEXT_NEGOTIATION_INTERFACE_D3D12;
   negotiation->interface_version = RETRO_HW_RENDER_CONTEXT_NEGOTIATION_INTERFACE_D3D12_VERSION;
   negotiation->max_render_interface_version = RETRO_HW_RENDER_INTERFACE_D3D12_VERSION_2;
   return environ_cb(RETRO_ENVIRONMENT_SET_HW_RENDER_CONTEXT_NEGOTIATION_INTERFACE, negotiation);
}

const struct retro_hw_render_interface_d3d12 *d3d12_present_interface(retro_environment_t environ_cb)
{
   const struct retro_hw_render_interface *iface = NULL;
   const struct retro_hw_render_interface_d3d12 *d;
   if (!environ_cb(RETRO_ENVIRONMENT_GET_HW_RENDER_INTERFACE, (void *)&iface) || !iface
         || iface->interface_type != RETRO_HW_RENDER_INTERFACE_D3D12)
      return NULL;
   d = (const struct retro_hw_render_interface_d3d12 *)iface;
   if (d->interface_version < RETRO_HW_RENDER_INTERFACE_D3D12_VERSION_2 || !d->device || !d->queue
         || !d->get_sync_index || !d->get_sync_index_mask || !d->wait_sync_index || !d->set_texture_fenced)
      return NULL;
   return d;
}

d3d12_present *d3d12_present_new(const struct retro_hw_render_interface_d3d12 *iface, d3d12_device *d)
{
   d3d12_present *p;
   if (!iface || !d)
      return NULL;
   p = (d3d12_present *)calloc(1, sizeof(*p));
   if (!p)
      return NULL;
   p->iface = iface;
   p->d = d;
   p->current = -1;
   return p;
}

void d3d12_present_free(d3d12_present *p)
{
   unsigned i;
   if (!p)
      return;
   /* nothing of the frontend's left pointing at them */
   if (p->iface)
      p->iface->set_texture_fenced(p->iface->handle, NULL, DXGI_FORMAT_UNKNOWN, NULL, 0);
   for (i = 0; i < D3D12_PRESENT_INDICES; i++)
      d3d12_texture_free(p->d, &p->textures[i]);
   free(p);
}

bool d3d12_present_set_interface(d3d12_present *p, const struct retro_hw_render_interface_d3d12 *iface)
{
   if (!iface || iface->device != d3d12_device_get(p->d))
      return false;
   p->iface = iface;
   return true;
}

d3d12_texture *d3d12_present_target(d3d12_present *p, uint32_t width, uint32_t height, DXGI_FORMAT format)
{
   const unsigned mask = p->iface->get_sync_index_mask(p->iface->handle);
   const unsigned index = p->iface->get_sync_index(p->iface->handle);
   d3d12_texture *t;
   if (index >= D3D12_PRESENT_INDICES || !(mask & (1u << index)))
      return NULL;
   p->iface->wait_sync_index(p->iface->handle);
   t = &p->textures[index];
   if (!t->resource || t->width != width || t->height != height || t->format != format)
   {
      d3d12_texture_free(p->d, t);
      if (!d3d12_texture_make(p->d, t, D3D12_DIM_2D, format, width, height, 1, 1,
            D3D12_TEXTURE_TARGET | D3D12_TEXTURE_TYPED))
         return NULL;
   }
   p->current = (int)index;
   return t;
}

bool d3d12_present_hand_over(d3d12_present *p)
{
   d3d12_texture *t;
   uint64_t value;
   if (p->current < 0)
      return false;
   t = &p->textures[p->current];
   d3d12_texture_transition(p->d, t, 0, 0, 0, 0, p->iface->required_state);
   value = d3d12_device_submit(p->d);
   p->iface->set_texture_fenced(p->iface->handle, t->resource, t->format, d3d12_device_fence(p->d), value);
   p->current = -1;
   return true;
}
