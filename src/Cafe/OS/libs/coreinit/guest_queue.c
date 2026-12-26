/* coreinit's intrusive queues in guest memory (guest_queue.h). C89. */

#include <retro_endianness.h>

#include "guest_queue.h"

#define RD(a)    retro_get_unaligned_32be(base + (a))
#define WR(a, v) retro_set_unaligned_32be(base + (a), (v))

#define HEAD(q)       RD(q)
#define TAIL(q)       RD((q) + 4)
#define NEXT(i, l)    RD((i) + (l))
#define PREV(i, l)    RD((i) + (l) + 4)

bool gq_holds(uint8_t *base, uint32_t q, uint32_t item, uint32_t link)
{
   return PREV(item, link) != 0 || HEAD(q) == item;
}

/* an item at either end is refused: a link being added may be stale
 * (coreinit sets the links as it adds without reading them) */

bool gq_add(uint8_t *base, uint32_t q, uint32_t item, uint32_t link)
{
   uint32_t tail = TAIL(q);
   if (tail == item || (tail && HEAD(q) == item))
      return false;
   WR(item + link, 0);
   WR(item + link + 4, tail);
   if (tail)
      WR(tail + link, item);
   else
      WR(q, item);
   WR(q + 4, item);
   return true;
}

bool gq_add_by_priority(uint8_t *base, uint32_t q, uint32_t item,
      uint32_t link, uint32_t prio)
{
   uint32_t at = TAIL(q);
   uint32_t head;
   uint32_t after;
   int32_t p;
   if (!at)
   {
      WR(item + link, 0);
      WR(item + link + 4, 0);
      WR(q, item);
      WR(q + 4, item);
      return true;
   }
   head = HEAD(q);
   if (at == item || head == item)
      return false;
   p = (int32_t)RD(item + prio);
   while (at && (int32_t)RD(at + prio) > p)
      at = PREV(at, link);
   if (!at)
   {
      /* in front */
      WR(item + link, head);
      WR(item + link + 4, 0);
      WR(head + link + 4, item);
      WR(q, item);
      return true;
   }
   after = NEXT(at, link);
   WR(item + link + 4, at);
   WR(item + link, after);
   if (after)
      WR(after + link + 4, item);
   else
      WR(q + 4, item);
   WR(at + link, item);
   return true;
}

bool gq_remove(uint8_t *base, uint32_t q, uint32_t item, uint32_t link)
{
   uint32_t next = NEXT(item, link);
   uint32_t prev = PREV(item, link);
   if (!prev && HEAD(q) != item)
      return false;
   if (prev)
      WR(prev + link, next);
   else
      WR(q, next);
   if (next)
      WR(next + link + 4, prev);
   else
      WR(q + 4, prev);
   WR(item + link, 0);
   WR(item + link + 4, 0);
   return true;
}

uint32_t gq_take_first(uint8_t *base, uint32_t q, uint32_t link)
{
   uint32_t item = HEAD(q);
   uint32_t next;
   if (!item)
      return 0;
   next = NEXT(item, link);
   WR(q, next);
   if (next)
      WR(next + link + 4, 0);
   else
      WR(q + 4, 0);
   WR(item + link, 0);
   WR(item + link + 4, 0);
   return item;
}
