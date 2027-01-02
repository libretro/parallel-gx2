#pragma once
#include "Cafe/HW/Latte/Core/latte_texld.h"

// a level's texels of texelBaseTypeCount texelBaseTypes between the surface
// and a linear image (texld_copy)
template<typename texelBaseType, int texelBaseTypeCount, bool isEncodeDirection, bool isCompressed>
inline void optimizedDecodeLoops(texld_t* textureLoader, uint8* outputData)
{
	texld_copy(textureLoader, outputData, (uint32)(sizeof(texelBaseType) * texelBaseTypeCount), isCompressed ? 1 : 0, isEncodeDirection ? 1 : 0);
}
