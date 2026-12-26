/* The guest's IPC buffer pool (ipc_buf.h) */

#include <string.h>
#include <retro_endianness.h>

#include "ipc_buf.h"

#define P_MAGIC     0x00
#define P_AREA      0x04
#define P_AREA_SIZE 0x08
#define P_UKN       0x0C
#define P_UKN10     0x10
#define P_SIZE1     0x14
#define P_SIZE2     0x18
#define P_COUNT     0x1C
#define P_START     0x20
#define P_COUNT4    0x24
#define P_FIFO      0x28

#define F_WRITE 0x00
#define F_READ  0x04
#define F_AVAIL 0x08
#define F_COUNT 0x0C
#define F_ARRAY 0x10

static uint32_t rd32(uint8_t *b, uint32_t a)
{
   return retro_get_unaligned_32be(b + a);
}

static void wr32(uint8_t *b, uint32_t a, uint32_t v)
{
   retro_set_unaligned_32be(b + a, v);
}

static int32_t fifo_push(uint8_t *b, uint32_t f, uint32_t entry)
{
   const uint32_t w = rd32(b, f + F_WRITE);
   const uint32_t n = rd32(b, f + F_COUNT);
   if (rd32(b, f + F_READ) == w || n == 0)
      return -8;
   wr32(b, rd32(b, f + F_ARRAY) + w * 4, entry);
   if ((int32_t)rd32(b, f + F_READ) < 0)
      wr32(b, f + F_READ, w);
   wr32(b, f + F_AVAIL, rd32(b, f + F_AVAIL) + 1);
   wr32(b, f + F_WRITE, (w + 1) % n);
   return 0;
}

static uint32_t fifo_pop(uint8_t *b, uint32_t f)
{
   const uint32_t r = rd32(b, f + F_READ);
   const uint32_t n = rd32(b, f + F_COUNT);
   uint32_t entry, avail;
   if ((int32_t)r < 0 || n == 0)
      return 0;
   avail = rd32(b, f + F_AVAIL) - 1;
   wr32(b, f + F_AVAIL, avail);
   entry = rd32(b, rd32(b, f + F_ARRAY) + r * 4);
   wr32(b, f + F_READ, avail == 0 ? 0xFFFFFFFFu : (r + 1) % n);
   return entry;
}

uint32_t ipcbuf_create(uint8_t *b, uint32_t area, uint32_t size, uint32_t entry_size,
      uint32_t ukn, uint32_t *count_out)
{
   const uint64_t pool = ((uint64_t)area + 3) & ~(uint64_t)3;
   const uint64_t data = pool + IPCBUF_HEADER_SIZE;
   const uint64_t end = (uint64_t)area + size;
   const uint32_t padded = (entry_size + 0x3F) & ~0x3Fu;
   uint32_t n, reserved, i, f, p;
   *count_out = 0;
   if (!area || end > 0x100000000ULL)
      return 0;
   memset(b + area, 0, size);
   if (data > end || padded == 0)
      return 0;
   n = (uint32_t)((end - data) / padded);
   /* the fifo's pointers take whole entries from the front */
   reserved = (uint32_t)(((uint64_t)n * 4 + padded - 1) / padded);
   if (reserved >= n)
      return 0;
   p = (uint32_t)pool;
   wr32(b, p + P_AREA, area);
   wr32(b, p + P_AREA_SIZE, size);
   wr32(b, p + P_UKN, ukn);
   wr32(b, p + P_UKN10, 0);
   wr32(b, p + P_MAGIC, IPCBUF_MAGIC);
   wr32(b, p + P_SIZE1, padded);
   wr32(b, p + P_SIZE2, padded);
   wr32(b, p + P_COUNT4, n * 4);
   wr32(b, p + P_COUNT, n - reserved);
   wr32(b, p + P_START, (uint32_t)data + n * 4);
   f = p + P_FIFO;
   wr32(b, f + F_COUNT, n - reserved);
   wr32(b, f + F_ARRAY, (uint32_t)data);
   wr32(b, f + F_WRITE, 0);
   wr32(b, f + F_READ, 0xFFFFFFFFu);
   wr32(b, f + F_AVAIL, 0);
   for (i = 0; i < n - reserved; i++)
      fifo_push(b, f, (uint32_t)data + n * 4 + i * padded);
   *count_out = n - reserved;
   return p;
}

uint32_t ipcbuf_alloc(uint8_t *b, uint32_t pool, uint32_t size)
{
   if (rd32(b, pool + P_MAGIC) != IPCBUF_MAGIC || size > rd32(b, pool + P_SIZE1))
      return 0;
   return fifo_pop(b, pool + P_FIFO);
}

int32_t ipcbuf_free(uint8_t *b, uint32_t pool, uint32_t entry)
{
   const uint32_t esize = rd32(b, pool + P_SIZE2);
   uint32_t offset;
   if (rd32(b, pool + P_MAGIC) != IPCBUF_MAGIC || esize == 0)
      return -4;
   offset = entry - rd32(b, pool + P_START);
   if (offset % esize != 0 || offset / esize >= rd32(b, pool + P_COUNT))
      return -4;
   return fifo_push(b, pool + P_FIFO, entry);
}
