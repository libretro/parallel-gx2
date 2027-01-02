/* the texture loader's walk as LatteTextureLoader.cpp and AddrLibFastDecode.h
 * had it (oracle_wrap.cpp), over the test's guest memory */
#pragma once
#include <stdint.h>
#include "Cafe/HW/Latte/Core/latte_texld.h"

void oracle_setup(uint8_t* memory);
void oracle_begin(texld_t* ld, uint32_t slice, uint32_t mip, uint32_t image, uint32_t mipAddr, uint32_t format, uint32_t dim,
	uint32_t width, uint32_t height, uint32_t depth, uint32_t levels, uint32_t pitch, uint32_t tileMode, uint32_t swizzle);
uint8_t* oracle_get_input(texld_t* ld, int32_t x, int32_t y);
void oracle_copy(texld_t* ld, uint8_t* data, uint32_t bytes, int compressed, int encode);
// the 5551 decoders' copies of the texels through their converting types
void oracle_copy_5551(texld_t* ld, uint8_t* data, int kind);
void oracle_readback(texld_t* ld, uint32_t format, uint32_t tileMode, uint8_t* linear, uint32_t pitch);
