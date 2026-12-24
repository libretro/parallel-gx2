/* The deko3d renderer and the frontend (dk_present.h). C89. */

#include <stdlib.h>
#include <string.h>

#include <retro_atomic.h>

#include "dk_present.h"

enum slot_state
{
   SLOT_FREE = 0,
   SLOT_WRITING,   /* the GPU thread's */
   SLOT_READY,     /* published, not yet handed over */
   SLOT_SHOWN      /* handed to the frontend under shown_index */
};

struct dk_present
{
   const struct retro_hw_render_interface_deko3d *iface;
   dk_device *d;
   dk_texture images[DK_PRESENT_SLOTS];       /* the GPU thread's to make */
   DkFence fences[DK_PRESENT_SLOTS];          /* written before published */
   uint32_t widths[DK_PRESENT_SLOTS], heights[DK_PRESENT_SLOTS];
   retro_atomic_int_t state[DK_PRESENT_SLOTS];
   /* the published frame not yet taken: its slot + 1, 0 none */
   retro_atomic_int_t pending;
   int writing;                               /* the GPU thread's slot, -1 none */
   /* the frontend's thread's */
   uint32_t shown_index[DK_PRESENT_SLOTS];
   int latest;                                /* the slot the frontend shows, -1 none */
};

const struct retro_hw_render_interface_deko3d *dk_present_interface(retro_environment_t environ_cb)
{
   const struct retro_hw_render_interface *iface = NULL;
   const struct retro_hw_render_interface_deko3d *dk;
   if (!environ_cb(RETRO_ENVIRONMENT_GET_HW_RENDER_INTERFACE, (void *)&iface) || !iface
         || iface->interface_type != RETRO_HW_RENDER_INTERFACE_DEKO3D)
      return NULL;
   dk = (const struct retro_hw_render_interface_deko3d *)iface;
   if (dk->interface_version < RETRO_HW_RENDER_INTERFACE_DEKO3D_VERSION || !dk->device || !dk->set_image
         || !dk->get_sync_index || !dk->get_sync_index_mask || !dk->wait_sync_index)
      return NULL;
   return dk;
}

dk_present *dk_present_new(const struct retro_hw_render_interface_deko3d *iface, dk_device *d)
{
   dk_present *p;
   unsigned i;
   if (!iface || !d)
      return NULL;
   p = (dk_present *)calloc(1, sizeof(*p));
   if (!p)
      return NULL;
   p->iface = iface;
   p->d = d;
   p->writing = -1;
   p->latest = -1;
   for (i = 0; i < DK_PRESENT_SLOTS; i++)
   {
      retro_atomic_int_init(&p->state[i], SLOT_FREE);
      p->images[i].granule = ~0u;
   }
   retro_atomic_int_init(&p->pending, 0);
   return p;
}

void dk_present_free(dk_present *p)
{
   unsigned i;
   if (!p)
      return;
   for (i = 0; i < DK_PRESENT_SLOTS; i++)
      dk_texture_free(p->d, &p->images[i]);
   free(p);
}

dk_texture *dk_present_target(dk_present *p, uint32_t width, uint32_t height)
{
   unsigned i;
   if (p->writing >= 0)
      return &p->images[p->writing];
   for (i = 0; i < DK_PRESENT_SLOTS; i++)
   {
      dk_texture *t = &p->images[i];
      if (!retro_atomic_cas_int(&p->state[i], SLOT_FREE, SLOT_WRITING))
         continue;
      if (!t->made || p->widths[i] != width || p->heights[i] != height)
      {
         dk_texture_free(p->d, t);
         p->widths[i] = p->heights[i] = 0;
         if (!dk_texture_make(p->d, t, DK_DIM_2D, DkImageFormat_RGBA8_Unorm, width, height, 1, 1))
         {
            retro_atomic_store_release_int(&p->state[i], SLOT_FREE);
            return NULL;
         }
         p->widths[i] = width;
         p->heights[i] = height;
      }
      p->writing = (int)i;
      return t;
   }
   return NULL;
}

bool dk_present_hand_over(dk_present *p)
{
   int slot = p->writing, old;
   if (slot < 0)
      return false;
   dk_device_submit(p->d);
   dkQueueSignalFence(dk_device_queue(p->d), &p->fences[slot], true);
   dkQueueFlush(dk_device_queue(p->d));
   retro_atomic_store_release_int(&p->state[slot], SLOT_READY);
   old = retro_atomic_exchange_int(&p->pending, slot + 1);
   /* the frame it replaces, never handed over: free again */
   if (old > 0)
      retro_atomic_store_release_int(&p->state[old - 1], SLOT_FREE);
   p->writing = -1;
   return true;
}

bool dk_present_set_interface(dk_present *p, const struct retro_hw_render_interface_deko3d *iface)
{
   if (!iface || iface->device != dk_device_get(p->d))
      return false;
   p->iface = iface;
   return true;
}

bool dk_present_show(dk_present *p)
{
   const uint32_t index = p->iface->get_sync_index(p->iface->handle);
   unsigned i;
   int taken;
   /* waited by the frontend before retro_run: what it was given under this
    * index and shows no longer */
   for (i = 0; i < DK_PRESENT_SLOTS; i++)
      if ((int)i != p->latest && p->shown_index[i] == index
            && retro_atomic_load_acquire_int(&p->state[i]) == SLOT_SHOWN)
         retro_atomic_store_release_int(&p->state[i], SLOT_FREE);
   taken = retro_atomic_exchange_int(&p->pending, 0);
   if (taken > 0)
   {
      const int slot = taken - 1;
      struct retro_deko3d_image image;
      image.image = &p->images[slot].image;
      image.x = 0;
      image.y = 0;
      image.width = p->widths[slot];
      image.height = p->heights[slot];
      image.image_width = p->widths[slot];
      image.image_height = p->heights[slot];
      p->iface->set_image(p->iface->handle, &image, &p->fences[slot]);
      p->shown_index[slot] = index;
      retro_atomic_store_release_int(&p->state[slot], SLOT_SHOWN);
      p->latest = slot;
   }
   return p->latest >= 0;
}

void dk_present_withdraw(dk_present *p)
{
   if (!p || !p->iface)
      return;
   p->iface->set_image(p->iface->handle, NULL, NULL);
   p->iface->wait_sync_index(p->iface->handle);
   p->latest = -1;
}
