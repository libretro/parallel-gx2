#ifndef COREINIT_GHS_RT_H
#define COREINIT_GHS_RT_H

/* What coreinit keeps for the GHS C runtime a title is linked with, in guest
 * memory (base is where guest address 0 sits; addresses are guest
 * addresses, 0 is none): the stdin/stdout/stderr entries of its stream
 * table, each stream's lock slot, and a thread's table of TLS blocks. C89. */

#include <stdint.h>
#include <boolean.h>
#include <retro_common_api.h>

RETRO_BEGIN_DECLS

#define GHS_IOB_SIZE 0x10
#define GHS_FOPEN_MAX 100

/* the flags of the first three streams: in, out, out, on channels 0-2 */
void ghs_iob_init(uint8_t *base, uint32_t iob_table);
/* a stream's lock slot: as many 4-byte slots into the lock table as the
 * stream is 16-byte entries into the stream table */
uint32_t ghs_flock_slot(uint32_t iob_table, uint32_t lock_table, uint32_t iob);

/* The thread's TLS: its count of blocks (a big-endian halfword) and its
 * table (a big-endian word) at host addresses in the thread; a block is 8
 * bytes, its data's address first. alloc gives guest memory (0 if none);
 * section gives a module's TLS data, false if it has none. */
typedef struct
{
   uint32_t (*alloc)(void *user, uint32_t size, uint32_t align);
   bool (*section)(void *user, uint32_t module, const uint8_t **data, uint32_t *size);
   void *user;
   uint32_t max_module; /* the highest module index loaded */
} ghs_tls_env_t;

/* the address of offset into the module's TLS data for the thread, made on
 * its first use; 0 for module 0, one past those loaded, or one with no TLS
 * data, or when no memory is left */
uint32_t ghs_tls_get_addr(uint8_t *base, uint8_t *count, uint8_t *table, uint32_t module,
      uint32_t offset, const ghs_tls_env_t *env);

RETRO_END_DECLS

#endif
