/* The ring of the guest's OSMessageQueue (msg_queue.h) */

#include <string.h>
#include <retro_endianness.h>

#include "msg_queue.h"

#define Q_MAGIC 0x00
#define Q_USER  0x04
#define Q_UKN08 0x08
#define Q_ARRAY 0x2C
#define Q_COUNT 0x30
#define Q_FIRST 0x34
#define Q_USED  0x38

static uint32_t rd32(const uint8_t *p)
{
   return retro_get_unaligned_32be((void*)p);
}

static void wr32(uint8_t *p, uint32_t v)
{
   retro_set_unaligned_32be(p, v);
}

static uint8_t *slot(uint8_t *b, const uint8_t *q, uint32_t index)
{
   return b + (uint32_t)(rd32(q + Q_ARRAY) + index * MSGQ_MESSAGE);
}

void msgq_init(uint8_t *q, uint32_t array, uint32_t count, uint32_t user)
{
   wr32(q + Q_MAGIC, MSGQ_MAGIC);
   wr32(q + Q_USER, user);
   wr32(q + Q_ARRAY, array);
   wr32(q + Q_COUNT, count);
   wr32(q + Q_FIRST, 0);
   wr32(q + Q_USED, 0);
   wr32(q + Q_UKN08, 0);
}

bool msgq_empty(const uint8_t *q)
{
   return rd32(q + Q_USED) == 0;
}

bool msgq_full(const uint8_t *q)
{
   return rd32(q + Q_USED) >= rd32(q + Q_COUNT);
}

bool msgq_take(uint8_t *b, uint8_t *q, uint8_t *msg)
{
   const uint32_t count = rd32(q + Q_COUNT);
   const uint32_t first = rd32(q + Q_FIRST);
   if (msgq_empty(q) || count == 0)
      return false;
   memcpy(msg, slot(b, q, first), MSGQ_MESSAGE);
   wr32(q + Q_FIRST, (first + 1) % count);
   wr32(q + Q_USED, rd32(q + Q_USED) - 1);
   return true;
}

bool msgq_peek(uint8_t *b, const uint8_t *q, uint8_t *msg)
{
   if (msgq_empty(q))
      return false;
   if (msg)
      memcpy(msg, slot(b, q, rd32(q + Q_FIRST)), MSGQ_MESSAGE);
   return true;
}

bool msgq_put(uint8_t *b, uint8_t *q, const uint8_t *msg, bool high)
{
   const uint32_t count = rd32(q + Q_COUNT);
   const uint32_t first = rd32(q + Q_FIRST);
   const uint32_t used = rd32(q + Q_USED);
   uint32_t at;
   if (msgq_full(q))
      return false;
   if (high)
   {
      at = (uint32_t)(((uint64_t)first + count - 1) % count);
      wr32(q + Q_FIRST, at);
   }
   else
      at = (uint32_t)(((uint64_t)first + used) % count);
   wr32(q + Q_USED, used + 1);
   memcpy(slot(b, q, at), msg, MSGQ_MESSAGE);
   return true;
}
