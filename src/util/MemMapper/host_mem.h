#ifndef UTIL_MEMMAPPER_HOST_MEM_H
#define UTIL_MEMMAPPER_HOST_MEM_H

/* Address space reserved, and pages in it committed with a protection:
 * VirtualAlloc on Windows, mmap and mprotect elsewhere. C89. */

#include <stddef.h>

#include <boolean.h>
#include <retro_common_api.h>

RETRO_BEGIN_DECLS

#define HOST_MEM_READ  0x01
#define HOST_MEM_WRITE 0x02
#define HOST_MEM_EXEC  0x04

size_t host_mem_page_size(void);

/* size octets of address space at base (a hint; NULL for anywhere), no
 * page usable yet; NULL when there is not that much */
void *host_mem_reserve(void *base, size_t size, unsigned prot);
void host_mem_release(void *base, size_t size);

/* Pages usable with prot: inside a reservation, the pages holding
 * [base, base + size); otherwise new ones at base (a hint). base, or the
 * new pages; NULL when they cannot be had. */
void *host_mem_commit(void *base, size_t size, unsigned prot, bool from_reservation);
/* back to reserved (inside a reservation) or given back. Windows gives a
 * decommitted page's memory back and zeroes it; elsewhere it keeps what
 * it held. */
void host_mem_decommit(void *base, size_t size, bool from_reservation);

RETRO_END_DECLS

#endif
