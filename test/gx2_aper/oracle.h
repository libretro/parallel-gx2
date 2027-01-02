/* Calls into the old C++ (oracle_wrap.cpp) for gx2_aper_test.cpp */
#ifndef GX2_APER_ORACLE_H
#define GX2_APER_ORACLE_H
#include <stdint.h>

/* the host pointer of a guest address, the aperture area included */
uint8_t* oracle_ptr(uint32_t addr);
/* the old GX2AllocateTilingApertureEx: the aperture's address and handle */
void oracle_alloc(uint32_t surface, uint32_t mip, uint32_t slice, uint32_t* addr, uint32_t* handle);
void oracle_free(uint32_t handle);
/* the size the old gave the last aperture it made */
uint32_t oracle_last_size(void);
/* the old area placement with the apertures given (address, size pairs) */
uint32_t oracle_place(const uint32_t* ranges, uint32_t count, uint32_t size);
/* the texture loader's fast loops as the new wrapper runs them */
void loader_fast(uint32_t slice, uint32_t image, uint32_t mip, uint32_t format, uint32_t dim,
	uint32_t width, uint32_t height, uint32_t depth, uint32_t levels, uint32_t pitch,
	uint32_t tile_mode, uint32_t swizzle, uint8_t* aperture, int write);
#endif
