/* Calls into the old C++ (oracle_wrap.cpp) for gx2_cmdbuf_test.cpp */
#ifndef GX2_CMDBUF_ORACLE_H
#define GX2_CMDBUF_ORACLE_H
#include <stdint.h>

uint8_t* oracle_memory(void);
uint32_t oracle_phys(uint32_t virt);
/* the old pool take: a pool of pool words at guest address base, the
 * current buffer ending at write (none for 0), the GPU at read; 0 for no
 * room, else the buffer's size and its word index in *start */
uint32_t oracle_take(uint32_t base, uint32_t pool, uint32_t read, uint32_t write,
	uint32_t need, uint32_t* start);
/* the old read ahead step after written words of a buffer of size */
uint32_t oracle_read_ahead(uint32_t written, uint32_t size);
/* the filler words the old padding wrote after written words */
uint32_t oracle_pad(uint32_t written);
/* the ring words the old submission wrote, buffer and completion pointer at
 * guest addresses (completion 0 for none) */
uint32_t oracle_submit(uint32_t buffer, uint32_t words, uint32_t completion, int marker,
	uint32_t* out, uint32_t* flags);
uint32_t oracle_call(uint32_t addr, uint32_t size, uint32_t* out);
/* the word the old GX2PatchDisplayList put in a display list at guest
 * address dl; 0xFFFFFFFF where it put none */
uint32_t oracle_patch(uint32_t dl, uint32_t type, uint32_t offset, uint32_t shader);
#endif
