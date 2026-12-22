#ifndef UTIL_VIRTUALHEAP_VIRTUALHEAP_H
#define UTIL_VIRTUALHEAP_VIRTUALHEAP_H

/* Ranges of a buffer handed out lowest offset first (the OpenGL renderer's
 * index cache), with every entry taken from a pool made with the heap:
 * nothing allocated per range. C89 (virtual_heap.c). */

#include <stdint.h>

#include <retro_common_api.h>

RETRO_BEGIN_DECLS

typedef struct VirtualBufferHeapEntry_t
{
   uint32_t startOffset;
   uint32_t endOffset;
   struct VirtualBufferHeapEntry_t *next;
   struct VirtualBufferHeapEntry_t *previous;
} VirtualBufferHeapEntry_t;

typedef struct VirtualBufferHeap_t
{
   uint32_t virtualSize;
   VirtualBufferHeapEntry_t *firstEntry;     /* by offset */
   VirtualBufferHeapEntry_t *firstUnusedEntry;
   struct
   {
      uint32_t numActiveAllocs;
      uint32_t allocatedMemory;
   } stats;
} VirtualBufferHeap_t;

#define VIRTUAL_HEAP_ENTRIES (1024 * 16)

/* NULL for no memory */
VirtualBufferHeap_t *virtualBufferHeap_create(uint32_t virtualHeapSize);
/* the heap and every entry; NULL is nothing */
void virtualBufferHeap_destroy(VirtualBufferHeap_t *bufferHeap);
/* size rounded up to 256 octets (none is a range of none); NULL when no
 * range is free, or every entry is in use */
VirtualBufferHeapEntry_t *virtualBufferHeap_allocate(VirtualBufferHeap_t *bufferHeap, uint32_t size);
void virtualBufferHeap_free(VirtualBufferHeap_t *bufferHeap, VirtualBufferHeapEntry_t *entry);

RETRO_END_DECLS

#endif
