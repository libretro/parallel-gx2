/* Calls into the old C++ (oracle_wrap.cpp) for gx2_scan_test.cpp */
#ifndef GX2_SCAN_ORACLE_H
#define GX2_SCAN_ORACLE_H
#include <stdint.h>

/* the guest memory the oracle reads and writes */
uint8_t* oracle_memory(void);
uint32_t oracle_phys(uint32_t virt);
/* the old GX2CalcTVSize / GX2CalcDRCSize, the scan buffer's size and
 * alignment given; the width and height it asked for in *w, *h */
uint32_t oracle_tv_size(uint32_t mode, uint32_t image_size, uint32_t alignment,
	uint32_t buffering, uint32_t* w, uint32_t* h);
uint32_t oracle_drc_size(int32_t mode, uint32_t image_size, uint32_t alignment,
	uint32_t buffering, uint32_t* w, uint32_t* h);
/* the words the old calls wrote */
uint32_t oracle_copy(uint32_t addr, uint32_t target, uint32_t* words);
uint32_t oracle_semaphore(uint32_t addr, int32_t mode, uint32_t* words);
uint32_t oracle_fence(uint32_t addr, uint32_t mask, uint32_t op, uint32_t value,
	uint32_t* words);
uint32_t oracle_stamp(uint32_t addr, uint64_t value, uint32_t type,
	uint32_t interrupt, uint32_t* words);
#endif
