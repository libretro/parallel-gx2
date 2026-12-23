/* The Direct3D 12 renderer and the frontend (d3d12_present.h). C89. */

#include <stdlib.h>
#include <string.h>

#include <retro_atomic.h>

#include "d3d12_present.h"

struct d3d12_present
{
   const struct retro_hw_render_interface_d3d12 *iface;
   D3D12_RESOURCE_STATES required;
   d3d12_device *d;
   d3d12_texture textures[D3D12_PRESENT_FRAMES];
   uint64_t fence_values[D3D12_PRESENT_FRAMES];   /* written before published */
   unsigned next;
   int current;
   /* the frames published, times D3D12_PRESENT_FRAMES, plus the last one's
    * texture: the GPU thread's to write, the frontend's to read */
   retro_atomic_size_t published;
   size_t shown;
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
         || !d->set_texture_fenced)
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
   p->required = iface->required_state;
   p->d = d;
   p->current = -1;
   retro_atomic_size_init(&p->published, 0);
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
   for (i = 0; i < D3D12_PRESENT_FRAMES; i++)
      d3d12_texture_free(p->d, &p->textures[i]);
   free(p);
}

d3d12_texture *d3d12_present_target(d3d12_present *p, uint32_t width, uint32_t height, DXGI_FORMAT format)
{
   d3d12_texture *t = &p->textures[p->next];
   if (!t->resource || t->width != width || t->height != height || t->format != format)
   {
      d3d12_texture_free(p->d, t);
      if (!d3d12_texture_make(p->d, t, D3D12_DIM_2D, format, width, height, 1, 1,
            D3D12_TEXTURE_TARGET | D3D12_TEXTURE_TYPED))
         return NULL;
   }
   p->current = (int)p->next;
   return t;
}

bool d3d12_present_hand_over(d3d12_present *p)
{
   const size_t count = retro_atomic_load_relaxed_size(&p->published) / D3D12_PRESENT_FRAMES;
   d3d12_texture *t;
   if (p->current < 0)
      return false;
   t = &p->textures[p->current];
   d3d12_texture_transition(p->d, t, 0, 0, 0, 0, p->required);
   p->fence_values[p->current] = d3d12_device_submit(p->d);
   retro_atomic_store_release_size(&p->published, (count + 1) * D3D12_PRESENT_FRAMES + (size_t)p->current);
   p->next = (p->next + 1) % D3D12_PRESENT_FRAMES;
   p->current = -1;
   return true;
}

bool d3d12_present_set_interface(d3d12_present *p, const struct retro_hw_render_interface_d3d12 *iface)
{
   if (!iface || iface->device != d3d12_device_get(p->d))
      return false;
   p->iface = iface;
   return true;
}

bool d3d12_present_show(d3d12_present *p)
{
   const size_t now = retro_atomic_load_acquire_size(&p->published);
   const unsigned i = (unsigned)(now % D3D12_PRESENT_FRAMES);
   if (!now)
      return false;
   if (now != p->shown)
   {
      p->iface->set_texture_fenced(p->iface->handle, p->textures[i].resource, p->textures[i].format,
            d3d12_device_fence(p->d), p->fence_values[i]);
      p->shown = now;
   }
   return true;
}
