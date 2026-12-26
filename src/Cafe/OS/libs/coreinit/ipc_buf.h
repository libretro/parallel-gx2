#ifndef COREINIT_IPC_BUF_H
#define COREINIT_IPC_BUF_H

/* The guest's IPC buffer pool, in the console's layout in guest memory
 * (base is where guest address 0 sits; addresses are guest addresses, 0 is
 * none): a 0x6C-byte header (its mutex at 0x3C is the caller's, made after
 * the create and held around the rest), the pointer array of its fifo,
 * then the entries. C89. */

#include <stdint.h>
#include <retro_common_api.h>

RETRO_BEGIN_DECLS

#define IPCBUF_HEADER_SIZE 0x6C
#define IPCBUF_MUTEX 0x3C
#define IPCBUF_MAGIC 0x0BADF00Du

/* the pool (0: refused, *count 0), its entries in *count */
uint32_t ipcbuf_create(uint8_t *base, uint32_t area, uint32_t size, uint32_t entry_size,
      uint32_t ukn, uint32_t *count);
/* an entry, or 0 when none is left or the size is past an entry's */
uint32_t ipcbuf_alloc(uint8_t *base, uint32_t pool, uint32_t size);
/* 0; -4 for a pool or entry not the pool's, -8 when every entry is back */
int32_t ipcbuf_free(uint8_t *base, uint32_t pool, uint32_t entry);

RETRO_END_DECLS

#endif
