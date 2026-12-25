/* The deko3d renderer's device layer (dk_device.h). C89. */

#include <stdlib.h>
#include <string.h>

#include "dk_device.h"

#define RING_CMD 0
#define RING_DATA 1
#define RINGS 2
#define RELEASES 4096
/* Full barriers in a list: each takes two entries of deko3d's control memory,
 * of which it loses for good what a list has past its first kilobyte */
#define LIST_BARRIERS 24

enum release_kind
{
   RELEASE_IMAGE_MEMORY = 0,
   RELEASE_IMAGE_DESCRIPTOR
};

/* A memory block and the storage it is on, from malloc(): deko3d ends the
 * process where it cannot allocate any itself */
struct block
{
   struct block *next;
   DkMemBlock block;
   void *storage;
};
static struct block *s_blocks;

/* A ring handed out a piece at a time, positions counted up: what is free
 * is the size less what lies between the tail (what the GPU is done with)
 * and the head */
struct ring
{
   uint64_t head, tail;
   uint32_t size;
   DkMemBlock block;
   unsigned char *cpu;
   DkGpuAddr gpu;
};

struct mark
{
   DkFence fence;
   uint64_t value;
   uint64_t heads[RINGS];
};

struct release
{
   uint32_t kind, index;
   uint64_t value;
};

struct sampler_entry
{
   DkSampler key;
   uint32_t used;
};

struct dk_device
{
   DkDevice device;
   DkQueue queue;
   DkCmdBuf cmd;
   bool recording;
   uint32_t epoch;
   uint64_t submitted, completed;
   uint64_t list_start;              /* the command ring's head at the list's start */
   struct ring rings[RINGS];
   struct mark marks[DK_DEVICE_MARKS];
   unsigned first, count;
   /* image memory */
   DkMemBlock image_block;
   granule_heap image_heap;
   /* the descriptor sets */
   DkMemBlock desc_block;
   unsigned char *image_desc;
   DkGpuAddr image_desc_gpu;
   uint32_t images;
   uint32_t *image_free;
   uint32_t image_free_count;
   unsigned char *sampler_desc;
   DkGpuAddr sampler_desc_gpu;
   uint32_t samplers;
   struct sampler_entry *sampler_table;
   uint32_t sampler_count;
   bool desc_dirty;
   bool drawn;
   uint32_t work;                    /* enum dk_work, since the last full barrier */
   uint32_t barriers;                /* full ones, in this list */
   /* releases waiting for the GPU */
   struct release released[RELEASES];
   unsigned rel_first, rel_count;
   /* the code arena: the head counted up by the compile threads */
   DkMemBlock code_block;
   uint32_t code_size;
   retro_atomic_int_t code_head;
   retro_atomic_int_t code_loads;
   int code_flushed;
};

static uint32_t align_up(uint32_t v, uint32_t a)
{
   return (v + a - 1) & ~(a - 1);
}

DkMemBlock dk_device_block(dk_device *d, uint32_t size, uint32_t flags)
{
   const size_t page = DK_MEMBLOCK_ALIGNMENT;
   struct block *b = (struct block *)malloc(sizeof(*b));
   DkMemBlockMaker m;
   if (!b)
      return NULL;
   size = align_up(size, DK_MEMBLOCK_ALIGNMENT);
   if (!(b->storage = malloc((size_t)size + page - 1)))
   {
      free(b);
      return NULL;
   }
   dkMemBlockMakerDefaults(&m, d->device, size);
   m.flags = flags;
   m.storage = (void *)(((size_t)b->storage + page - 1) & ~(page - 1));
   if (!(b->block = dkMemBlockCreate(&m)))
   {
      free(b->storage);
      free(b);
      return NULL;
   }
   b->next = s_blocks;
   s_blocks = b;
   return b->block;
}

void dk_device_block_free(DkMemBlock block)
{
   struct block **at = &s_blocks, *b;
   while (*at && (*at)->block != block)
      at = &(*at)->next;
   if (!block || !(b = *at))
      return;
   *at = b->next;
   dkMemBlockDestroy(block);
   free(b->storage);
   free(b);
}

static bool ring_make(dk_device *d, struct ring *r, uint32_t size)
{
   r->size = align_up(size, DK_MEMBLOCK_ALIGNMENT);
   r->block = dk_device_block(d, r->size, DkMemBlockFlags_CpuUncached | DkMemBlockFlags_GpuCached);
   if (!r->block)
      return false;
   r->cpu = (unsigned char *)dkMemBlockGetCpuAddr(r->block);
   r->gpu = dkMemBlockGetGpuAddr(r->block);
   return true;
}

/* @size octets at @align of the ring: their offset, ~0 where there is no
 * room before what the GPU is still reading. A piece never wraps: the end
 * of the ring is skipped where it does not fit there. */
static uint32_t ring_take(struct ring *r, uint32_t size, uint32_t align)
{
   uint64_t at = (r->head + align - 1) & ~(uint64_t)(align - 1);
   uint32_t offset = (uint32_t)(at % r->size);
   if (size > r->size)
      return ~0u;
   if (offset + size > r->size)
   {
      at += r->size - offset;
      offset = 0;
   }
   if (at + size - r->tail > r->size)
      return ~0u;
   r->head = at + size;
   return offset;
}

/* the oldest mark waited for: false where there is none */
static bool wait_oldest(dk_device *d)
{
   if (!d->count)
      return false;
   dk_device_wait(d, d->marks[d->first].value);
   return true;
}

/* The command buffer's memory, a chunk at a time from the command ring */
static void add_cmd_memory(void *user, DkCmdBuf cmdbuf, size_t min_size)
{
   dk_device *d = (dk_device *)user;
   struct ring *r = &d->rings[RING_CMD];
   uint32_t size = min_size > DK_DEVICE_CMD_CHUNK ? align_up((uint32_t)min_size, DK_CMDMEM_ALIGNMENT) : DK_DEVICE_CMD_CHUNK;
   uint32_t offset;
   dk_device_completed(d);
   while ((offset = ring_take(r, size, DK_CMDMEM_ALIGNMENT)) == ~0u)
   {
      /* the list being recorded cannot be submitted from here: the oldest
       * submits' memory, which the GPU finishes with first */
      if (!wait_oldest(d))
         return;
   }
   dkCmdBufAddMemory(cmdbuf, r->block, offset, size);
}

bool dk_library_present(void)
{
#define DK_HAVE(name) && name
   return true DK_LIBRARY_FUNCTIONS(DK_HAVE);
#undef DK_HAVE
}

dk_device *dk_device_new(DkDevice device, const dk_device_config *cfg)
{
   DkQueueMaker qm;
   DkCmdBufMaker cm;
   DkSamplerDescriptor point;
   DkSampler s;
   dk_device *d;
   uint32_t i, desc_bytes;

   if (!device || !cfg)
      return NULL;
   d = (dk_device *)calloc(1, sizeof(*d));
   if (!d)
      return NULL;
   d->device = device;
   retro_atomic_int_init(&d->code_head, 0);
   retro_atomic_int_init(&d->code_loads, 0);
   dkQueueMakerDefaults(&qm, device);
   qm.flags = DkQueueFlags_Graphics | DkQueueFlags_MediumPrio;
   qm.commandMemorySize = 4u * DK_QUEUE_MIN_CMDMEM_SIZE;
   qm.perWarpScratchMemorySize = DK_DEVICE_WARP_SCRATCH;
   if (!(d->queue = dkQueueCreate(&qm)))
      goto fail;
   if (!ring_make(d, &d->rings[RING_CMD], cfg->cmd_bytes) || !ring_make(d, &d->rings[RING_DATA], cfg->data_bytes))
      goto fail;
   dkCmdBufMakerDefaults(&cm, device);
   cm.userData = d;
   cm.cbAddMem = add_cmd_memory;
   if (!(d->cmd = dkCmdBufCreate(&cm)))
      goto fail;
   /* image memory */
   d->image_block = dk_device_block(d, cfg->image_bytes, DkMemBlockFlags_GpuCached | DkMemBlockFlags_Image);
   if (!d->image_block || !granule_heap_init(&d->image_heap, align_up(cfg->image_bytes, DK_DEVICE_IMAGE_GRANULE) / DK_DEVICE_IMAGE_GRANULE))
      goto fail;
   /* the descriptor sets, images first, in one block */
   d->images = cfg->images;
   d->samplers = cfg->samplers;
   desc_bytes = align_up(d->images * DK_IMAGE_DESCRIPTOR_ALIGNMENT, DK_IMAGE_DESCRIPTOR_ALIGNMENT)
      + d->samplers * DK_SAMPLER_DESCRIPTOR_ALIGNMENT;
   d->desc_block = dk_device_block(d, desc_bytes, DkMemBlockFlags_CpuUncached | DkMemBlockFlags_GpuCached);
   d->image_free = (uint32_t *)malloc(d->images * sizeof(uint32_t));
   d->sampler_table = (struct sampler_entry *)calloc(d->samplers, sizeof(struct sampler_entry));
   if (!d->desc_block || !d->image_free || !d->sampler_table || !d->samplers)
      goto fail;
   d->image_desc = (unsigned char *)dkMemBlockGetCpuAddr(d->desc_block);
   d->image_desc_gpu = dkMemBlockGetGpuAddr(d->desc_block);
   d->sampler_desc = d->image_desc + d->images * DK_IMAGE_DESCRIPTOR_ALIGNMENT;
   d->sampler_desc_gpu = d->image_desc_gpu + d->images * DK_IMAGE_DESCRIPTOR_ALIGNMENT;
   /* the lowest first */
   for (i = d->images; i > 0; i--)
      d->image_free[d->image_free_count++] = i - 1;
   /* sampler 0: a point sampler, for a table full */
   dkSamplerDefaults(&s);
   dkSamplerDescriptorInitialize(&point, &s);
   memcpy(d->sampler_desc, &point, sizeof(point));
   d->sampler_count = 1;
   d->desc_dirty = true;
   /* the code arena */
   d->code_size = align_up(cfg->code_bytes, DK_MEMBLOCK_ALIGNMENT);
   d->code_block = dk_device_block(d, d->code_size, DkMemBlockFlags_CpuUncached | DkMemBlockFlags_GpuCached | DkMemBlockFlags_Code);
   if (!d->code_block)
      goto fail;
   return d;
fail:
   dk_device_free(d);
   return NULL;
}

void dk_device_free(dk_device *d)
{
   unsigned i;
   if (!d)
      return;
   if (d->queue)
   {
      if (d->recording)
         dk_device_submit(d);
      dkQueueWaitIdle(d->queue);
   }
   if (d->cmd)
      dkCmdBufDestroy(d->cmd);
   if (d->queue)
      dkQueueDestroy(d->queue);
   for (i = 0; i < RINGS; i++)
      dk_device_block_free(d->rings[i].block);
   dk_device_block_free(d->image_block);
   granule_heap_free(&d->image_heap);
   dk_device_block_free(d->desc_block);
   dk_device_block_free(d->code_block);
   free(d->image_free);
   free(d->sampler_table);
   free(d);
}

DkDevice dk_device_get(const dk_device *d)
{
   return d->device;
}

DkQueue dk_device_queue(const dk_device *d)
{
   return d->queue;
}

DkCmdBuf dk_device_cmd(dk_device *d)
{
   if (!d->recording)
   {
      d->recording = true;
      d->barriers = 0;
      d->list_start = d->rings[RING_CMD].head;
      /* memory of its own from the start: cleared, the buffer goes on in the
       * chunk it was given last, which the GPU may still be reading */
      add_cmd_memory(d, d->cmd, 0);
      dkCmdBufBindImageDescriptorSet(d->cmd, d->image_desc_gpu, d->images);
      dkCmdBufBindSamplerDescriptorSet(d->cmd, d->sampler_desc_gpu, d->samplers);
   }
   return d->cmd;
}

bool dk_device_should_submit(const dk_device *d)
{
   return d->recording && (d->barriers >= LIST_BARRIERS || d->rings[RING_CMD].head - d->list_start > d->rings[RING_CMD].size / 4
      || d->rings[RING_DATA].head - d->rings[RING_DATA].tail > d->rings[RING_DATA].size / 2);
}

static void full_barrier(dk_device *d, uint32_t flags)
{
   dkCmdBufBarrier(dk_device_cmd(d), DkBarrier_Full, flags);
   d->barriers++;
   d->work = 0;
   d->drawn = false;
}

uint64_t dk_device_submit(dk_device *d)
{
   struct mark *m;
   unsigned i;
   if (!d->recording)
      return d->submitted;
   /* a mark for the submit: the oldest waited for where all are in use */
   if (d->count == DK_DEVICE_MARKS)
      wait_oldest(d);
   /* the fence is the 3D engine's to signal: what was copied or blitted is
    * done before it, for the CPU or the frontend to read */
   if (d->work & (DK_WORK_COPY | DK_WORK_BLIT))
      full_barrier(d, DkInvalidateFlags_Image | DkInvalidateFlags_Shader | DkInvalidateFlags_L2Cache);
   dkQueueSubmitCommands(d->queue, dkCmdBufFinishList(d->cmd));
   m = &d->marks[(d->first + d->count) % DK_DEVICE_MARKS];
   m->value = ++d->submitted;
   for (i = 0; i < RINGS; i++)
      m->heads[i] = d->rings[i].head;
   dkQueueSignalFence(d->queue, &m->fence, true);
   dkQueueFlush(d->queue);
   d->count++;
   d->recording = false;
   d->epoch++;
   /* the command memory of the list just submitted is the ring's; the
    * buffer is handed a new chunk for the next (dk_device_cmd) */
   dkCmdBufClear(d->cmd);
   return d->submitted;
}

uint32_t dk_device_epoch(const dk_device *d)
{
   return d->epoch;
}

static void reclaim(dk_device *d)
{
   while (d->rel_count && d->released[d->rel_first].value <= d->completed)
   {
      const struct release *r = &d->released[d->rel_first];
      if (r->kind == RELEASE_IMAGE_MEMORY)
         granule_heap_release(&d->image_heap, r->index);
      else if (d->image_free_count < d->images)
         d->image_free[d->image_free_count++] = r->index;
      d->rel_first = (d->rel_first + 1) % RELEASES;
      d->rel_count--;
   }
}

uint64_t dk_device_completed(dk_device *d)
{
   while (d->count)
   {
      struct mark *m = &d->marks[d->first];
      unsigned i;
      if (dkFenceWait(&m->fence, 0) != DkResult_Success)
         break;
      d->completed = m->value;
      for (i = 0; i < RINGS; i++)
         d->rings[i].tail = m->heads[i];
      d->first = (d->first + 1) % DK_DEVICE_MARKS;
      d->count--;
   }
   reclaim(d);
   return d->completed;
}

uint64_t dk_device_retire(const dk_device *d)
{
   return d->recording ? d->submitted + 1 : d->submitted;
}

void dk_device_wait(dk_device *d, uint64_t value)
{
   if (value > d->submitted)
      value = d->submitted;
   while (d->count && d->completed < value)
   {
      struct mark *m = &d->marks[d->first];
      unsigned i;
      dkFenceWait(&m->fence, -1);
      d->completed = m->value;
      for (i = 0; i < RINGS; i++)
         d->rings[i].tail = m->heads[i];
      d->first = (d->first + 1) % DK_DEVICE_MARKS;
      d->count--;
   }
   reclaim(d);
}

void dk_device_forget_bindings(dk_device *d)
{
   d->epoch++;
}

void dk_device_order(dk_device *d, enum dk_work work)
{
   const uint32_t others = d->work & ~(uint32_t)work;
   if (others)
      full_barrier(d, others & (DK_WORK_COPY | DK_WORK_BLIT) ? DkInvalidateFlags_Image | DkInvalidateFlags_Shader
         | DkInvalidateFlags_L2Cache : 0);
   d->work |= (uint32_t)work;
   if (work == DK_WORK_DRAW)
      d->drawn = true;
}

void dk_device_drawn(dk_device *d)
{
   d->drawn = true;
}

void dk_device_order_draw(dk_device *d)
{
   const int loads = retro_atomic_load_acquire_int(&d->code_loads);
   const bool transfer = (d->work & (DK_WORK_COPY | DK_WORK_BLIT)) != 0;
   uint32_t flags = 0;
   if (transfer)
      flags |= DkInvalidateFlags_Image | DkInvalidateFlags_Shader | DkInvalidateFlags_L2Cache;
   else if (d->drawn && d->work)
      flags |= DkInvalidateFlags_Image;
   if (d->desc_dirty)
      flags |= DkInvalidateFlags_Descriptors;
   if (loads != d->code_flushed)
      flags |= DkInvalidateFlags_Shader;
   if (transfer)
      full_barrier(d, flags);
   else if (flags)
      dkCmdBufBarrier(dk_device_cmd(d), flags & DkInvalidateFlags_Image ? DkBarrier_Primitives : DkBarrier_None, flags);
   d->work |= DK_WORK_DRAW;
   d->drawn = false;
   d->desc_dirty = false;
   d->code_flushed = loads;
}

bool dk_data_alloc(dk_device *d, uint32_t size, uint32_t align, dk_alloc *out)
{
   struct ring *r = &d->rings[RING_DATA];
   uint32_t offset;
   if (align < 4)
      align = 4;
   dk_device_completed(d);
   while ((offset = ring_take(r, size, align)) == ~0u)
      if (!wait_oldest(d))
         return false;
   out->cpu = r->cpu + offset;
   out->gpu = r->gpu + offset;
   return true;
}

void dk_device_reserve(dk_device *d, uint32_t size)
{
   struct ring *r = &d->rings[RING_DATA];
   if (size > r->size)
      return;
   dk_device_completed(d);
   /* what the list recorded so far holds, with what was submitted before,
    * leaves no room: submitted, and the oldest submits waited for */
   while (r->head + size + 256 - r->tail > r->size)
   {
      if (d->recording)
         dk_device_submit(d);
      if (!wait_oldest(d))
         break;
   }
}

uint32_t dk_data_capacity(const dk_device *d)
{
   return d->rings[RING_DATA].size;
}

static void defer(dk_device *d, uint32_t kind, uint32_t index)
{
   struct release *r;
   if (d->rel_count == RELEASES)
   {
      /* full: the oldest waited for */
      dk_device_wait(d, d->released[d->rel_first].value);
      if (d->rel_count == RELEASES)
      {
         dk_device_submit(d);
         dk_device_wait(d, d->submitted);
      }
   }
   r = &d->released[(d->rel_first + d->rel_count) % RELEASES];
   r->kind = kind;
   r->index = index;
   r->value = dk_device_retire(d);
   d->rel_count++;
}

uint32_t dk_image_memory(dk_device *d, uint32_t size, uint32_t align, DkMemBlock *block, uint32_t *offset)
{
   /* an alignment past the granule's: room for it at the run's start */
   const uint32_t extra = align > DK_DEVICE_IMAGE_GRANULE ? align / DK_DEVICE_IMAGE_GRANULE - 1 : 0;
   const uint32_t n = align_up(size, DK_DEVICE_IMAGE_GRANULE) / DK_DEVICE_IMAGE_GRANULE + extra;
   uint32_t g = granule_heap_reserve(&d->image_heap, n);
   if (g == ~0u)
   {
      /* what was let go of, once the GPU is done with it */
      dk_device_completed(d);
      g = granule_heap_reserve(&d->image_heap, n);
   }
   if (g == ~0u)
      return ~0u;
   *block = d->image_block;
   *offset = align_up(g * DK_DEVICE_IMAGE_GRANULE, align > DK_DEVICE_IMAGE_GRANULE ? align : DK_DEVICE_IMAGE_GRANULE);
   return g;
}

void dk_image_memory_release(dk_device *d, uint32_t granule)
{
   if (granule != ~0u)
      defer(d, RELEASE_IMAGE_MEMORY, granule);
}

uint32_t dk_image_descriptor(dk_device *d, const DkImageView *view)
{
   DkImageDescriptor desc;
   uint32_t slot;
   if (!d->image_free_count)
      dk_device_completed(d);
   if (!d->image_free_count)
      return ~0u;
   slot = d->image_free[--d->image_free_count];
   dkImageDescriptorInitialize(&desc, view, false, false);
   memcpy(d->image_desc + slot * DK_IMAGE_DESCRIPTOR_ALIGNMENT, &desc, sizeof(desc));
   d->desc_dirty = true;
   return slot;
}

void dk_image_descriptor_release(dk_device *d, uint32_t slot)
{
   if (slot < d->images)
      defer(d, RELEASE_IMAGE_DESCRIPTOR, slot);
}

static uint32_t sampler_hash(const DkSampler *s)
{
   const unsigned char *p = (const unsigned char *)s;
   uint32_t h = 2166136261u;
   size_t i;
   for (i = 0; i < sizeof(*s); i++)
      h = (h ^ p[i]) * 16777619u;
   return h;
}

uint32_t dk_sampler_descriptor(dk_device *d, const DkSampler *sampler)
{
   /* slots 1 up, found by an open table of as many entries; the key
    * compared whole, padding zeroed by the caller (dk_state_sampler fills
    * it from dkSamplerDefaults) */
   uint32_t i, at = sampler_hash(sampler) % d->samplers;
   for (i = 0; i < d->samplers; i++)
   {
      struct sampler_entry *e = &d->sampler_table[(at + i) % d->samplers];
      if (e->used && memcmp(&e->key, sampler, sizeof(*sampler)) == 0)
         return e->used;
      if (!e->used)
      {
         DkSamplerDescriptor desc;
         if (d->sampler_count >= d->samplers)
            return 0;
         e->key = *sampler;
         e->used = d->sampler_count++;
         dkSamplerDescriptorInitialize(&desc, sampler);
         memcpy(d->sampler_desc + e->used * DK_SAMPLER_DESCRIPTOR_ALIGNMENT, &desc, sizeof(desc));
         d->desc_dirty = true;
         return e->used;
      }
   }
   return 0;
}

bool dk_shader_load(dk_device *d, DkShader *shader, const dk_dksh *module)
{
   DkShaderMaker m;
   const int size = (int)align_up(module->code_size, DK_SHADER_CODE_ALIGNMENT);
   int at;
   unsigned char *code;
   /* one that needs more would write over other threads' */
   if (module->scratch > DK_DEVICE_WARP_SCRATCH)
      return false;
   at = retro_atomic_fetch_add_int(&d->code_head, size);
   /* the arena's last DK_SHADER_CODE_UNUSABLE_SIZE octets are not run from */
   if (at < 0 || (uint32_t)at + (uint32_t)size + DK_SHADER_CODE_UNUSABLE_SIZE > d->code_size)
      return false;
   code = (unsigned char *)dkMemBlockGetCpuAddr(d->code_block) + at;
   memcpy(code, module->code, module->code_size);
   dkShaderMakerDefaults(&m, d->code_block, (uint32_t)at);
   m.control = module->control;
   dkShaderInitialize(shader, &m);
   retro_atomic_fetch_add_int(&d->code_loads, 1);
   return dkShaderIsValid(shader);
}

void dk_device_code_reset(dk_device *d)
{
   retro_atomic_store_release_int(&d->code_head, 0);
   d->code_flushed = -1;
}
