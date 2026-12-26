/* The guest's MEMList, and its heaps' lists and table (guest_list.h) */

#include <string.h>
#include <retro_endianness.h>

#include "guest_list.h"

#define L_HEAD   0x0
#define L_TAIL   0x4
#define L_COUNT  0x8
#define L_OFFSET 0xA

#define HB_START 0x18
#define HB_END   0x1C

static uint32_t rd32(const uint8_t *p)
{
   return retro_get_unaligned_32be((void*)p);
}

static void wr32(uint8_t *p, uint32_t v)
{
   retro_set_unaligned_32be(p, v);
}

static uint16_t rd16(const uint8_t *p)
{
   return retro_get_unaligned_16be((void*)p);
}

static void wr16(uint8_t *p, uint16_t v)
{
   retro_set_unaligned_16be(p, v);
}

/* the object's link: prev, next */
static uint8_t *link_of(uint8_t *b, const uint8_t *list, uint32_t obj)
{
   return b + (uint32_t)(obj + rd16(list + L_OFFSET));
}

void mem_list_init(uint8_t *list, uint32_t offset)
{
   memset(list, 0, MEM_LIST_SIZE);
   wr16(list + L_OFFSET, (uint16_t)offset);
}

static void set_single(uint8_t *b, uint8_t *list, uint32_t obj)
{
   uint8_t *l = link_of(b, list, obj);
   wr32(l, 0);
   wr32(l + 4, 0);
   wr16(list + L_COUNT, (uint16_t)(rd16(list + L_COUNT) + 1));
   wr32(list + L_HEAD, obj);
   wr32(list + L_TAIL, obj);
}

void mem_list_append(uint8_t *b, uint8_t *list, uint32_t obj)
{
   const uint32_t tail = rd32(list + L_TAIL);
   uint8_t *l;
   if (!rd32(list + L_HEAD))
   {
      set_single(b, list, obj);
      return;
   }
   wr16(list + L_COUNT, (uint16_t)(rd16(list + L_COUNT) + 1));
   l = link_of(b, list, obj);
   wr32(l, tail);
   wr32(l + 4, 0);
   wr32(link_of(b, list, tail) + 4, obj);
   wr32(list + L_TAIL, obj);
}

void mem_list_prepend(uint8_t *b, uint8_t *list, uint32_t obj)
{
   const uint32_t head = rd32(list + L_HEAD);
   uint8_t *l;
   if (!head)
   {
      set_single(b, list, obj);
      return;
   }
   wr16(list + L_COUNT, (uint16_t)(rd16(list + L_COUNT) + 1));
   l = link_of(b, list, obj);
   wr32(l, 0);
   wr32(l + 4, head);
   wr32(link_of(b, list, head), obj);
   wr32(list + L_HEAD, obj);
}

void mem_list_remove(uint8_t *b, uint8_t *list, uint32_t obj)
{
   uint8_t *l = link_of(b, list, obj);
   const uint32_t prev = rd32(l);
   const uint32_t next = rd32(l + 4);
   if (prev)
      wr32(link_of(b, list, prev) + 4, next);
   else
      wr32(list + L_HEAD, next);
   if (next)
      wr32(link_of(b, list, next), prev);
   else
      wr32(list + L_TAIL, prev);
   wr32(l, 0);
   wr32(l + 4, 0);
   wr16(list + L_COUNT, (uint16_t)(rd16(list + L_COUNT) - 1));
}

uint32_t mem_list_next(uint8_t *b, const uint8_t *list, uint32_t obj)
{
   return obj ? rd32(link_of(b, list, obj) + 4) : rd32(list + L_HEAD);
}

uint32_t mem_list_prev(uint8_t *b, const uint8_t *list, uint32_t obj)
{
   return obj ? rd32(link_of(b, list, obj)) : rd32(list + L_TAIL);
}

uint32_t mem_list_nth(uint8_t *b, const uint8_t *list, uint32_t index)
{
   uint32_t obj = rd32(list + L_HEAD);
   while (obj && index--)
      obj = rd32(link_of(b, list, obj) + 4);
   return obj;
}

bool mem_list_contains(uint8_t *b, const uint8_t *list, uint32_t obj)
{
   uint32_t o;
   for (o = rd32(list + L_HEAD); o; o = rd32(link_of(b, list, o) + 4))
      if (o == obj)
         return true;
   return false;
}

uint32_t mem_heap_containing(uint8_t *b, const uint8_t *list, uint32_t addr)
{
   uint32_t found = 0;
   for (;;)
   {
      uint32_t h;
      for (h = rd32(list + L_HEAD); h; h = rd32(link_of(b, list, h) + 4))
         if (rd32(b + h + HB_START) <= addr && addr < rd32(b + h + HB_END))
            break;
      if (!h)
         return found;
      found = h;
      list = b + h + MEM_HEAP_CHILDREN;
   }
}

bool mem_heap_table_add(mem_heap_table_t *table, uint32_t heap)
{
   if (table->count >= MEM_HEAP_TABLE_MAX)
      return false;
   table->heaps[table->count++] = heap;
   return true;
}

bool mem_heap_table_remove(mem_heap_table_t *table, uint32_t heap)
{
   uint32_t i;
   for (i = 0; i < table->count; i++)
      if (table->heaps[i] == heap)
      {
         table->count--;
         for (; i < table->count; i++)
            table->heaps[i] = table->heaps[i + 1];
         table->heaps[table->count] = 0;
         return true;
      }
   return false;
}
