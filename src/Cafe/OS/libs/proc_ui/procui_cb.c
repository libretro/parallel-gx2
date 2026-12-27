/* proc_ui's callback entries and lists (procui_cb.h). C89. */

#include <retro_endianness.h>

#include "procui_cb.h"

#define PRIO(e) ((int32_t)retro_get_unaligned_32be(base + (e) + PROCUI_CB_PRIORITY))
#define NEXT(e) retro_get_unaligned_32be(base + (e) + PROCUI_CB_NEXT)
#define SET_NEXT(e, v) retro_set_unaligned_32be(base + (e) + PROCUI_CB_NEXT, (v))

void procui_cb_fill(uint8_t *base, uint32_t entry, uint32_t func,
      uint32_t param, uint64_t delay, int32_t priority)
{
   retro_set_unaligned_64be(base + entry + PROCUI_CB_DELAY, delay);
   retro_set_unaligned_32be(base + entry + PROCUI_CB_FUNC, func);
   retro_set_unaligned_32be(base + entry + PROCUI_CB_PARAM, param);
   retro_set_unaligned_32be(base + entry + PROCUI_CB_PRIORITY, (uint32_t)priority);
}

uint32_t procui_cb_insert(uint8_t *base, uint32_t head, uint32_t entry)
{
   int32_t p = PRIO(entry);
   uint32_t cur;
   if (!head || PRIO(head) > p)
   {
      SET_NEXT(entry, head);
      return entry;
   }
   cur = head;
   while (NEXT(cur) && PRIO(NEXT(cur)) < p)
      cur = NEXT(cur);
   SET_NEXT(entry, NEXT(cur));
   SET_NEXT(cur, entry);
   return head;
}

uint32_t procui_memory_size(uint32_t stack_size, uint32_t callbacks)
{
   uint64_t n = (uint64_t)4 * stack_size + (uint64_t)0x8C0 * callbacks + 100;
   return n > 0xFFFFFFFFu ? 0xFFFFFFFFu : (uint32_t)n;
}
