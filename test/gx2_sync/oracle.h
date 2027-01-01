/* Calls into the old C++ (oracle_wrap.cpp) for gx2_sync_test.cpp */
#ifndef GX2_SYNC_ORACLE_H
#define GX2_SYNC_ORACLE_H
#include <stdint.h>

/* the guest memory the oracle reads and writes */
uint8_t* oracle_memory(void);
/* the old GX2Init argument parse of the list at guest address addr */
void oracle_init_args(uint32_t addr, uint32_t* base, uint32_t* size);
/* the words the old GX2Invalidate wrote; their count, the CPU flush's
 * address and size in *flush (0xFFFFFFFF in flush[0] for none) */
uint32_t oracle_invalidate(uint32_t flags, uint32_t addr, uint32_t size,
	uint32_t* words, uint32_t* flush);
/* the words the old context restore wrote for a context state at guest
 * address addr */
uint32_t oracle_restore(uint32_t addr, uint32_t* words);
/* the byte offsets of the old hardware context state's areas and its size */
void oracle_areas(uint32_t* offsets, uint32_t* size);
#endif
