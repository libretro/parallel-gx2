#ifndef COREINIT_MSG_QUEUE_H
#define COREINIT_MSG_QUEUE_H

/* The ring of the guest's OSMessageQueue: the record (0x3C bytes, at a host
 * address) and its messages (16 bytes each, in guest memory; base is where
 * guest address 0 sits). Its two thread queues, at 0x0C and 0x1C, and the
 * waits on them are the caller's, under the scheduler's lock it holds
 * around these. C89. */

#include <stdint.h>
#include <boolean.h>
#include <retro_common_api.h>

RETRO_BEGIN_DECLS

#define MSGQ_SIZE 0x3C
#define MSGQ_MESSAGE 16
#define MSGQ_MAGIC 0x6D536751u /* 'mSgQ' */

void msgq_init(uint8_t *q, uint32_t array, uint32_t count, uint32_t user);
bool msgq_empty(const uint8_t *q);
bool msgq_full(const uint8_t *q);
/* the first message into msg, taken off; false if there is none */
bool msgq_take(uint8_t *base, uint8_t *q, uint8_t *msg);
/* the first message into msg (NULL: only whether there is one) */
bool msgq_peek(uint8_t *base, const uint8_t *q, uint8_t *msg);
/* msg added last, or first when high; false when full */
bool msgq_put(uint8_t *base, uint8_t *q, const uint8_t *msg, bool high);

RETRO_END_DECLS

#endif
