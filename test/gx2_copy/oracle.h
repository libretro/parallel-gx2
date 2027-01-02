/* Calls into the old C++ (oracle_wrap.cpp) for gx2_copy_test.cpp */
#ifndef GX2_COPY_ORACLE_H
#define GX2_COPY_ORACLE_H
#include <stdint.h>

/* the copies an old call made: words of the HLE commands it wrote, and for
 * each CPU copy the 9 words of its source, 9 of its destination and its
 * width and height */
typedef struct
{
	uint32_t words[2048];
	uint32_t nwords;
	uint32_t cpu[64][20];
	uint32_t ncpu;
} oracle_out_t;

uint8_t* oracle_memory(void);
void oracle_copy(uint32_t src, uint32_t src_mip, uint32_t src_slice, uint32_t dst,
	uint32_t dst_mip, uint32_t dst_slice, oracle_out_t* out);
void oracle_copy_ex(uint32_t src, uint32_t src_mip, uint32_t src_slice, uint32_t dst,
	uint32_t dst_mip, uint32_t dst_slice, uint32_t rect_count, uint32_t rects, oracle_out_t* out);
void oracle_resolve(uint32_t cb, uint32_t dst, uint32_t dst_mip, uint32_t dst_slice, oracle_out_t* out);
void oracle_depth(uint32_t db, uint32_t dst, uint32_t dst_mip, uint32_t dst_slice, oracle_out_t* out);
/* the old CPU copy (gx2SurfaceCopySoftware), depth 1 as the renderer
 * passes it */
void oracle_software(uint8_t* in, uint32_t src_height, uint32_t src_pitch, uint32_t src_slice, uint32_t src_swizzle, uint32_t src_tm,
	uint8_t* out, uint32_t dst_height, uint32_t dst_pitch, uint32_t dst_slice, uint32_t dst_swizzle, uint32_t dst_tm,
	uint32_t width, uint32_t height, uint32_t bpp);
#endif
