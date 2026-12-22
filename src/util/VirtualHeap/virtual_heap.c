/* Ranges of a buffer, lowest offset first (VirtualHeap.h) */

#include <stdlib.h>
#include <string.h>

#include "VirtualHeap.h"

/* the heap and its pool of entries in one allocation */
typedef struct virtual_heap_block
{
   VirtualBufferHeap_t heap;
   VirtualBufferHeapEntry_t entries[VIRTUAL_HEAP_ENTRIES];
} virtual_heap_block_t;

VirtualBufferHeap_t *virtualBufferHeap_create(uint32_t virtualHeapSize)
{
   virtual_heap_block_t *b = (virtual_heap_block_t*)calloc(1, sizeof(*b));
   int i;
   if (!b)
      return NULL;
   b->heap.virtualSize = (virtualHeapSize + 31) & ~(uint32_t)31;
   for (i = 0; i < VIRTUAL_HEAP_ENTRIES - 1; i++)
      b->entries[i].next = &b->entries[i + 1];
   b->heap.firstUnusedEntry = &b->entries[0];
   return &b->heap;
}

void virtualBufferHeap_destroy(VirtualBufferHeap_t *bufferHeap)
{
   /* the heap is the block's first member */
   free(bufferHeap);
}

static VirtualBufferHeapEntry_t *virtual_heap_take(VirtualBufferHeap_t *h,
      uint32_t start, uint32_t size)
{
   VirtualBufferHeapEntry_t *e = h->firstUnusedEntry;
   if (!e)
      return NULL;
   h->firstUnusedEntry = e->next;
   e->startOffset      = start;
   e->endOffset        = start + size;
   e->next             = NULL;
   e->previous         = NULL;
   h->stats.allocatedMemory += size;
   h->stats.numActiveAllocs++;
   return e;
}

VirtualBufferHeapEntry_t *virtualBufferHeap_allocate(VirtualBufferHeap_t *bufferHeap, uint32_t size)
{
   VirtualBufferHeapEntry_t *it   = bufferHeap->firstEntry;
   VirtualBufferHeapEntry_t *prev = NULL;
   VirtualBufferHeapEntry_t *e;
   uint32_t at = 0;
   /* rounded in 64 bits: a size near 4 GiB does not wrap to none */
   const uint64_t rounded = ((uint64_t)size + 255) & ~(uint64_t)255;
   if (rounded > bufferHeap->virtualSize)
      return NULL;
   size = (uint32_t)rounded;
   /* the first gap it fits in, between the ranges in use */
   while (it && at + size > it->startOffset)
   {
      at   = (it->endOffset + 255) & ~(uint32_t)255;
      prev = it;
      it   = it->next;
   }
   if (at > bufferHeap->virtualSize - size)
      return NULL;
   if (!(e = virtual_heap_take(bufferHeap, at, size)))
      return NULL;
   e->previous = prev;
   e->next     = it;
   if (prev)
      prev->next = e;
   else
      bufferHeap->firstEntry = e;
   if (it)
      it->previous = e;
   return e;
}

void virtualBufferHeap_free(VirtualBufferHeap_t *bufferHeap, VirtualBufferHeapEntry_t *entry)
{
   if (entry->previous)
      entry->previous->next = entry->next;
   else
      bufferHeap->firstEntry = entry->next;
   if (entry->next)
      entry->next->previous = entry->previous;
   bufferHeap->stats.allocatedMemory -= entry->endOffset - entry->startOffset;
   bufferHeap->stats.numActiveAllocs--;
   entry->next = bufferHeap->firstUnusedEntry;
   bufferHeap->firstUnusedEntry = entry;
}
