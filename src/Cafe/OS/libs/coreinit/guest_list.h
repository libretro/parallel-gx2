#ifndef COREINIT_GUEST_LIST_H
#define COREINIT_GUEST_LIST_H

/* The guest's MEMList, and its heaps' lists and table, over guest memory
 * (base is where guest address 0 sits). A list record - head, tail, count,
 * and the offset of each object's link (prev, next) - is big-endian, at a
 * host address: a guest's own or the core's. Objects are guest addresses (0
 * is none). The caller holds what lock the list has. C89. */

#include <stdint.h>
#include <boolean.h>
#include <retro_common_api.h>

RETRO_BEGIN_DECLS

#define MEM_LIST_SIZE 0xC
/* where a heap keeps its link and the list of heaps within it */
#define MEM_HEAP_LINK 0x04
#define MEM_HEAP_CHILDREN 0x0C

void mem_list_init(uint8_t *list, uint32_t offset);
void mem_list_append(uint8_t *base, uint8_t *list, uint32_t obj);
void mem_list_prepend(uint8_t *base, uint8_t *list, uint32_t obj);
void mem_list_remove(uint8_t *base, uint8_t *list, uint32_t obj);
/* after obj, or the first for 0 */
uint32_t mem_list_next(uint8_t *base, const uint8_t *list, uint32_t obj);
/* before obj, or the last for 0 */
uint32_t mem_list_prev(uint8_t *base, const uint8_t *list, uint32_t obj);
/* 0 past the last */
uint32_t mem_list_nth(uint8_t *base, const uint8_t *list, uint32_t index);
bool mem_list_contains(uint8_t *base, const uint8_t *list, uint32_t obj);

/* the innermost heap of list, or of the heaps within it, whose [start, end)
 * holds addr; 0 if none */
uint32_t mem_heap_containing(uint8_t *base, const uint8_t *list, uint32_t addr);

/* the heaps made and not yet destroyed, at most MEM_HEAP_TABLE_MAX */
#define MEM_HEAP_TABLE_MAX 0x20
typedef struct
{
   uint32_t heaps[MEM_HEAP_TABLE_MAX];
   uint32_t count;
} mem_heap_table_t;

bool mem_heap_table_add(mem_heap_table_t *table, uint32_t heap);
bool mem_heap_table_remove(mem_heap_table_t *table, uint32_t heap);

RETRO_END_DECLS

#endif
