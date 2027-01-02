#pragma once
#include <type_traits>
#include "Cafe/HW/Latte/Core/latte_texld.h"

// a level's texels of texelBaseTypeCount texelBaseTypes between the surface
// and a linear image (texld_copy)
template<typename texelBaseType, int texelBaseTypeCount, bool isEncodeDirection, bool isCompressed>
inline void optimizedDecodeLoops(texld_t* textureLoader, uint8* outputData)
{
	// the texels move as bytes: a type that converts as it is assigned is
	// converted after the copy, not here
	static_assert(std::is_trivially_copy_assignable_v<texelBaseType>);
	texld_copy(textureLoader, outputData, (uint32)(sizeof(texelBaseType) * texelBaseTypeCount), isCompressed ? 1 : 0, isEncodeDirection ? 1 : 0);
}
