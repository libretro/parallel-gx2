#ifndef COREINIT_GUEST_HEAP_H
#define COREINIT_GUEST_HEAP_H

/* The guest's expanded, frame, unit and block heaps, in the console's layout in
 * guest memory: addresses are guest addresses (0 is none), base is where
 * guest address 0 sits. The heap base (magic, start, end, flags at 0x00 to
 * 0x33) is the caller's, written by it before or after a create here; so is
 * the heap's lock. Fills are the heap's fill values (the low byte is used),
 * only read when the heap was made with that option. C89. */

#include <stdint.h>
#include <boolean.h>
#include <retro_common_api.h>

RETRO_BEGIN_DECLS

#define GUEST_HEAP_OPT_CLEAR 1
#define GUEST_HEAP_OPT_FILL  2

/* expanded heap: header 0x54 */
#define EXPH_HEADER_SIZE 0x54
#define EXPH_MODE_NEAR   1
#define EXPH_ALIGN_MARGIN 2

/* the header's address (0: refused) and the heap's end; the base's start is
 * header + EXPH_HEADER_SIZE */
uint32_t exph_create(uint8_t *base, uint32_t start, uint32_t size, uint32_t *end);
/* positive alignment from the head, negative from the tail; 0 refused */
uint32_t exph_alloc(uint8_t *base, uint32_t heap, uint32_t size, int32_t alignment, uint32_t fill_alloc);
void exph_free(uint8_t *base, uint32_t heap, uint32_t mem, uint32_t fill_free);
uint32_t exph_resize(uint8_t *base, uint32_t heap, uint32_t mem, uint32_t size,
      uint32_t fill_alloc, uint32_t fill_free);
uint32_t exph_adjust(uint8_t *base, uint32_t heap);
uint32_t exph_total_free(uint8_t *base, uint32_t heap);
uint32_t exph_allocatable(uint8_t *base, uint32_t heap, int32_t alignment);
uint16_t exph_set_mode(uint8_t *base, uint32_t heap, uint16_t mode);
uint16_t exph_get_mode(uint8_t *base, uint32_t heap);
uint16_t exph_set_group(uint8_t *base, uint32_t heap, uint16_t group);
uint16_t exph_get_group(uint8_t *base, uint32_t heap);
/* the used blocks in order, by their memory */
uint32_t exph_first_used(uint8_t *base, uint32_t heap);
uint32_t exph_next_used(uint8_t *base, uint32_t mem);
uint32_t exph_block_size(uint8_t *base, uint32_t mem);
uint16_t exph_block_group(uint8_t *base, uint32_t mem);
uint16_t exph_block_dir(uint8_t *base, uint32_t mem);

/* frame heap: header 0x4C, state records 0x10 */
#define FRMH_HEADER_SIZE 0x4C
#define FRMH_FREE_HEAD 1
#define FRMH_FREE_TAIL 2

uint32_t frmh_create(uint8_t *base, uint32_t start, uint32_t size, uint32_t *end);
uint32_t frmh_allocatable(uint8_t *base, uint32_t heap, int32_t alignment);
uint32_t frmh_alloc(uint8_t *base, uint32_t heap, uint32_t size, int32_t alignment);
void frmh_free(uint8_t *base, uint32_t heap, uint32_t mode);
bool frmh_record(uint8_t *base, uint32_t heap, uint32_t id);
bool frmh_free_by_state(uint8_t *base, uint32_t heap, uint32_t id);
uint32_t frmh_free_start(uint8_t *base, uint32_t heap);
uint32_t frmh_free_end(uint8_t *base, uint32_t heap);

/* unit heap: header 0x48; the blocks from *start to *end */
#define UNITH_HEADER_SIZE 0x48

uint32_t unith_create(uint8_t *base, uint32_t start, uint32_t heap_size, uint32_t block_size,
      uint32_t alignment, uint32_t *start_out, uint32_t *end);
uint32_t unith_calc_size(uint32_t block_size, uint32_t count, uint32_t alignment);
uint32_t unith_count_free(uint8_t *base, uint32_t heap);
uint32_t unith_alloc(uint8_t *base, uint32_t heap, uint32_t fill_alloc);
void unith_free(uint8_t *base, uint32_t heap, uint32_t mem, uint32_t fill_free);

/* block heap: header 0x80 (its first track within it), tracks 0x14 in
 * groups the title gives; the region from start to end apart from the
 * header */
#define BLKH_HEADER_SIZE 0x80

void blkh_init(uint8_t *base, uint32_t heap, uint32_t start, uint32_t end);
/* 0, or -4 for memory too small for a track */
int32_t blkh_add_tracking(uint8_t *base, uint32_t heap, uint32_t mem, uint32_t size);
uint32_t blkh_tracking_left(uint8_t *base, uint32_t heap);
/* positive alignment from the head, negative from the tail, 0 as 4 */
uint32_t blkh_alloc(uint8_t *base, uint32_t heap, uint32_t size, int32_t alignment);
void blkh_free(uint8_t *base, uint32_t heap, uint32_t mem);
uint32_t blkh_total_free(uint8_t *base, uint32_t heap);
uint32_t blkh_allocatable(uint8_t *base, uint32_t heap, int32_t alignment);

RETRO_END_DECLS

#endif
