#ifndef COREINIT_GUEST_QUEUE_H
#define COREINIT_GUEST_QUEUE_H

/* coreinit's intrusive queues in guest memory (base is where guest address
 * 0 sits; addresses are guest addresses, 0 is none) - a thread queue, a
 * core's run queue, the active threads: the queue's head and tail at +0
 * and +4, each item's link at its own offset, next then prev. An item is
 * in a queue when it has a prev or is the head; one being added may have a
 * stale link, which is not read. Under the caller's scheduler lock. C89. */

#include <stdint.h>
#include <boolean.h>
#include <retro_common_api.h>

RETRO_BEGIN_DECLS

#define GQ_THREAD_PRIORITY 0x32C

/* at the tail; false (nothing changed) for an item at either end of it */
bool gq_add(uint8_t *base, uint32_t q, uint32_t item, uint32_t link);

/* after the last of no lower priority (a lower 32-bit signed value at prio
 * is a higher one); false for an item at either end of it */
bool gq_add_by_priority(uint8_t *base, uint32_t q, uint32_t item,
      uint32_t link, uint32_t prio);

/* false (nothing changed) for an item not in it */
bool gq_remove(uint8_t *base, uint32_t q, uint32_t item, uint32_t link);

/* the head taken off, 0 for none */
uint32_t gq_take_first(uint8_t *base, uint32_t q, uint32_t link);

bool gq_holds(uint8_t *base, uint32_t q, uint32_t item, uint32_t link);

RETRO_END_DECLS

#endif
