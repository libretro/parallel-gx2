void LatteTextureLoader_begin(LatteTextureLoaderCtx* textureLoader, uint32 sliceIndex, uint32 mipIndex, MPTR physImagePtr, MPTR physMipPtr, Latte::E_GX2SURFFMT format, Latte::E_DIM dim, uint32 width, uint32 height, uint32 depth, uint32 mipLevels, uint32 pitch, Latte::E_HWTILEMODE tileMode, uint32 swizzle)
{
	textureLoader->physAddress = physImagePtr;
	textureLoader->physMipAddress = physMipPtr;
	textureLoader->sliceIndex = sliceIndex;
	cemu_assert_debug(mipLevels != 0);
	textureLoader->mipLevels = std::max<uint32>(1, mipLevels);
	textureLoader->tileMode = tileMode;
	textureLoader->bpp = Latte::GetFormatBits(format);
	textureLoader->stepX = 1;
	textureLoader->stepY = 1;
	if (Latte::IsCompressedFormat(format))
	{
		textureLoader->stepX = 4;
		textureLoader->stepY = 4;
	}

	textureLoader->pipeSwizzle = (swizzle >> 8) & 1;
	textureLoader->bankSwizzle = ((swizzle >> 9) & 3);

	uint32 surfaceAA = 0; // todo

	if (mipIndex > 0 && Latte::TM_IsMacroTiled(tileMode))
	{
		// separate swizzle from mip pointer if mip chain is not macro-tiled (and thus not swizzled)
		LatteAddrLib::AddrSurfaceInfo_OUT surfaceInfo;
		LatteAddrLib::GX2CalculateSurfaceInfo(format, width, height, depth, dim, Latte::MakeGX2TileMode(tileMode), surfaceAA, 1, &surfaceInfo);
		if (Latte::TM_IsMacroTiled(surfaceInfo.hwTileMode))
		{
			uint32 mipSwizzle = physMipPtr&0x700;
			physMipPtr &= ~0x700;
			textureLoader->physMipAddress = physMipPtr;
			textureLoader->pipeSwizzle = (mipSwizzle >> 8) & 1;
			textureLoader->bankSwizzle = ((mipSwizzle >> 9) & 3);
		}
	}

	// calculate surface info
	uint32 level = mipIndex;
	LatteAddrLib::AddrSurfaceInfo_OUT surfaceInfo;
	LatteAddrLib::GX2CalculateSurfaceInfo(format, width, height, depth, dim, Latte::MakeGX2TileMode(tileMode), surfaceAA, level, &surfaceInfo);
	textureLoader->levelOffset = LatteAddrLib::CalculateMipOffset(format, width, height, depth, dim, (Latte::E_HWTILEMODE)tileMode, swizzle, surfaceAA, level);
	textureLoader->tileMode = surfaceInfo.hwTileMode;

	textureLoader->minOffsetOutdated = 0;
	textureLoader->maxOffsetOutdated = (sint32)surfaceInfo.surfSize;

	textureLoader->surfaceInfoHeight = surfaceInfo.height;
	textureLoader->surfaceInfoDepth = surfaceInfo.depth;

	// correct handling for LINEAR_ALIGNED pitch alignment is still not fully understood:
	//seems like sometimes there is a conditional pitch alignment to 0x40 OR there is no pitch alignment at all and we have a bug somewhere else

	uint64 titleId = CafeSystem::GetForegroundTitleId();
	titleId &= ~0x300ULL;

	if (tileMode == Latte::E_HWTILEMODE::TM_LINEAR_ALIGNED && titleId == (0x000500301001200aULL))
	{
		// examples of titles that use linear textures:
		// Minecraft - Uses sprite atlases with mips and linear tilemode. Expects padding of pitch for smaller mips to be 0x40
		// Browser - Linear pitch must be used as-is, padding/alignment will break textures (uses a weird way to calculate pitch by using GX2CalcSurface on a texture with tileMode 0/4)
		// BotW - uses linear textures as render targets. With the smallest resolution being 3x3 with no pitch alignment expected at all (pitch = 3)? -> Not possible because both textures and rendertargets require a minimum alignment of 8 for pitch?
		surfaceInfo.pitch = std::max<uint32>(1, pitch >> mipIndex);
	}


	textureLoader->width = width >> (mipIndex);
	textureLoader->width = std::max(textureLoader->width, 1);
	textureLoader->height = height >> (mipIndex);
	textureLoader->height = std::max(textureLoader->height, 1);

	textureLoader->pitch = surfaceInfo.pitch;
	// calculate start address
	if (level == 0)
		textureLoader->inputData = (uint8*)memory_getPointerFromPhysicalOffset(physImagePtr);
	else
		textureLoader->inputData = (uint8*)memory_getPointerFromPhysicalOffset(physMipPtr) + textureLoader->levelOffset;

	LatteAddrLib::SetupCachedSurfaceAddrInfo(&textureLoader->computeAddrInfo, textureLoader->sliceIndex, 0, textureLoader->bpp, textureLoader->pitch, surfaceInfo.height, depth, 1 * 1, textureLoader->tileMode, false, textureLoader->pipeSwizzle, textureLoader->bankSwizzle);
}

uint8* LatteTextureLoader_GetInput(LatteTextureLoaderCtx* textureLoader, sint32 x, sint32 y)
{
	// calculate address of input tile
	uint32 offset = 0;
	if (textureLoader->tileMode == Latte::E_HWTILEMODE::TM_LINEAR_GENERAL || textureLoader->tileMode == Latte::E_HWTILEMODE::TM_LINEAR_ALIGNED)
		offset = LatteAddrLib::ComputeSurfaceAddrFromCoordLinear(x / textureLoader->stepX, y / textureLoader->stepY, textureLoader->sliceIndex, 0, textureLoader->bpp, textureLoader->pitch, textureLoader->surfaceInfoHeight, textureLoader->surfaceInfoDepth);
	else if (textureLoader->tileMode == Latte::E_HWTILEMODE::TM_1D_TILED_THIN1 || textureLoader->tileMode == Latte::E_HWTILEMODE::TM_1D_TILED_THICK)
		offset = LatteAddrLib::ComputeSurfaceAddrFromCoordMicroTiled(x / textureLoader->stepX, y / textureLoader->stepY, textureLoader->sliceIndex, textureLoader->bpp, textureLoader->pitch, textureLoader->surfaceInfoHeight, (Latte::E_HWTILEMODE)textureLoader->tileMode, false);
	else
		offset = LatteAddrLib::ComputeSurfaceAddrFromCoordMacroTiledCached(x / textureLoader->stepX, y / textureLoader->stepY, &textureLoader->computeAddrInfo);
	uint8* blockData = textureLoader->inputData + offset;
	return blockData;
}

/*
 * Optimized version which assumes tileMode == 1
 * Also does not do any min/max offset tracking
 */
uint8* LatteTextureLoader_getInputLinearOptimized(LatteTextureLoaderCtx* textureLoader, sint32 x, sint32 y)
{
	// calculate address of input tile
	uint32 bitPos = 0;
	uint32 offset = 0;
	offset = LatteAddrLib::ComputeSurfaceAddrFromCoordLinear(x / textureLoader->stepX, y / textureLoader->stepY, textureLoader->sliceIndex, 0, textureLoader->bpp, textureLoader->pitch, textureLoader->surfaceInfoHeight, textureLoader->surfaceInfoDepth);
	return textureLoader->inputData + offset;
}

#define LatteTextureLoader_getInputLinearOptimized_(__textureLoader,__x,__y,__stepX,__stepY,__bpp,__sliceIndex,__numSlices,__sample,__pitch,__height) (textureLoader->inputData+((__x/__stepX) + __pitch * (__y/__stepY) + (__sliceIndex + __numSlices * __sample) * __height * __pitch)*(__bpp/8))



template<typename texelBaseType, int texelBaseTypeCount, bool isEncodeDirection, bool isCompressed>
void optimizedDecodeLoop_tm04_numSamples1_8x8(LatteTextureLoaderCtx* textureLoader, uint8* outputData, sint32 texelCountX, sint32 texelCountY)
{
	uint16* tableBase = textureLoader->computeAddrInfo.microTilePixelIndexTable + ((textureLoader->computeAddrInfo.slice & 7) << 6);
	for (sint32 yt = 0; yt < texelCountY; yt += 8)
	{
		for (sint32 xt = 0; xt < texelCountX; xt += 8)
		{
			sint32 baseOffset = LatteAddrLib::ComputeSurfaceAddrFromCoordMacroTiledCached_tm04_sample1(xt, yt, &textureLoader->computeAddrInfo); // this is only 10-20% of execution time
			for (sint32 ry = 0; ry < 8; ry++)
			{
				sint32 pixelOffset = ((yt + ry)*textureLoader->decodedTexelCountX + (xt)) * (sizeof(texelBaseType)*texelBaseTypeCount);
				texelBaseType* blockOutput = (texelBaseType*)(outputData + pixelOffset);

				uint16* pixelOffsets = tableBase + (ry << 3);

				for (sint32 rx = 0; rx < 8; rx++)
				{
					uint32 pixelIndex = *pixelOffsets;
					pixelOffsets++;
					uint32 pixelOffset = pixelIndex * sizeof(texelBaseType)*texelBaseTypeCount;
					uint32 elemOffset = pixelOffset;
					if ((sizeof(texelBaseType)*texelBaseTypeCount * 8 * 8) > 256)
					{
						// separate group bytes, for small formats this step is not necessary since elemOffset is never over 0xFF (maximum is 8*8*bpp)
						elemOffset = (elemOffset & 0xFF) | ((elemOffset&~0xFF) << 3);
					}

					sint32 offset = baseOffset + elemOffset;

					uint8* blockData = textureLoader->inputData + offset;
					// copy as-is
					if (texelBaseTypeCount == 1)
					{
						if (isEncodeDirection)
							*(texelBaseType*)blockData = *blockOutput;
						else
							*blockOutput = *(texelBaseType*)blockData;
						blockOutput++;
					}
					else if (texelBaseTypeCount == 2)
					{
						if (isEncodeDirection)
						{
							((texelBaseType*)blockData)[0] = blockOutput[0];
							((texelBaseType*)blockData)[1] = blockOutput[1];
						}
						else
						{
							blockOutput[0] = ((texelBaseType*)blockData)[0];
							blockOutput[1] = ((texelBaseType*)blockData)[1];
						}
						blockOutput += 2;
					}
					else
						assert_dbg();
				}
			}
		}
	}
}

template<typename texelBaseType, int texelBaseTypeCount, bool isEncodeDirection, bool isCompressed>
void optimizedDecodeLoop_tm04_numSamples1_8x8_optimizedRowCopy(LatteTextureLoaderCtx* textureLoader, uint8* outputData, sint32 texelCountX, sint32 texelCountY)
{
	uint16* tableBase = textureLoader->computeAddrInfo.microTilePixelIndexTable + ((textureLoader->computeAddrInfo.slice & 7) << 6);
	for (sint32 yt = 0; yt < texelCountY; yt += 8)
	{
		for (sint32 xt = 0; xt < texelCountX; xt += 8)
		{
			sint32 baseOffset = LatteAddrLib::ComputeSurfaceAddrFromCoordMacroTiledCached_tm04_sample1(xt, yt, &textureLoader->computeAddrInfo); // this is only 10-20% of execution time
			for (sint32 ry = 0; ry < 8; ry++)
			{
				sint32 pixelOffset = ((yt + ry)*textureLoader->decodedTexelCountX + (xt)) * (sizeof(texelBaseType)*texelBaseTypeCount);
				texelBaseType* blockOutput = (texelBaseType*)(outputData + pixelOffset);

				uint16* pixelOffsets = tableBase + (ry << 3);

				uint32 pixelIndex = *pixelOffsets;
				pixelOffsets++;
				uint32 elemOffset = pixelIndex * sizeof(texelBaseType)*texelBaseTypeCount;
				if ((sizeof(texelBaseType)*texelBaseTypeCount * 8 * 8) > 256)
				{
					// separate group bytes, for small formats this step is not necessary since elemOffset is never over 0xFF (maximum is 8*8*bpp)
					elemOffset = (elemOffset & 0xFF) | ((elemOffset&~0xFF) << 3);
				}

				sint32 offset = baseOffset + elemOffset;

				texelBaseType* blockData = (texelBaseType*)(textureLoader->inputData + offset);
				// x-to-offset translation table (for bpp = 64)
				// 0	->	0
				// 1	->	1
				// 2	->	4
				// 3	->	5
				// 4	->	8
				// 5	->	9
				// 6	->	12
				// 7	->	13

				// x-to-offset translation table (for bpp = 32)
				// 0	->	0
				// 1	->	1
				// 2	->	2
				// 3	->	3
				// 4	->	8
				// 5	->	9
				// 6	->	10
				// 7	->	11


				if ((sizeof(texelBaseType)*texelBaseTypeCount) == 8)
				{
					// bpp = 64
					if (texelBaseTypeCount == 1)
					{
						if (isEncodeDirection)
						{
							blockData[0] = blockOutput[0];
							blockData[1] = blockOutput[1];
							blockData[4] = blockOutput[2];
							blockData[5] = blockOutput[3];
							blockData[8] = blockOutput[4];
							blockData[9] = blockOutput[5];
							blockData[12] = blockOutput[6];
							blockData[13] = blockOutput[7];
						}
						else
						{
							blockOutput[0] = blockData[0];
							blockOutput[1] = blockData[1];
							blockOutput[2] = blockData[4];
							blockOutput[3] = blockData[5];
							blockOutput[4] = blockData[8];
							blockOutput[5] = blockData[9];
							blockOutput[6] = blockData[12];
							blockOutput[7] = blockData[13];
						}
						blockOutput += 8;
					}
					else
						assert_dbg();
				}
				else if ((sizeof(texelBaseType)*texelBaseTypeCount) == 4)
				{
					// bpp = 32
					if (texelBaseTypeCount == 1)
					{
						uint64* blockOutput64 = (uint64*)blockOutput;
						uint64* blockData64 = (uint64*)blockData;
						if (isEncodeDirection)
						{
							blockData64[0] = blockOutput64[0];
							blockData64[1] = blockOutput64[1];
							blockData64[4] = blockOutput64[2];
							blockData64[5] = blockOutput64[3];
						}
						else
						{
							blockOutput64[0] = blockData64[0];
							blockOutput64[1] = blockData64[1];
							blockOutput64[2] = blockData64[4];
							blockOutput64[3] = blockData64[5];
						}
						blockOutput += 8;
					}
					else
						cemu_assert_unimplemented();
				}
				else if ((sizeof(texelBaseType)*texelBaseTypeCount) == 1)
				{
					// bpp = 8
					if (texelBaseTypeCount == 1)
					{
						uint64* blockOutput64 = (uint64*)blockOutput;
						uint64* blockData64 = (uint64*)blockData;
						if (isEncodeDirection)
							blockData64[0] = blockOutput64[0];
						else
							blockOutput64[0] = blockData64[0];
						blockOutput += 8;
					}
					else
						cemu_assert_unimplemented();
				}
				else
					cemu_assert_unimplemented();
			}
		}
	}
}

template<typename texelBaseType, int texelBaseTypeCount, bool isEncodeDirection, bool isCompressed>
void optimizedDecodeLoops(LatteTextureLoaderCtx* textureLoader, uint8* outputData)
{
	sint32 texelCountX;
	sint32 texelCountY;
	if (isCompressed)
	{
		texelCountX = (textureLoader->width + 3) / 4;
		texelCountY = (textureLoader->height + 3) / 4;
	}
	else
	{
		texelCountX = textureLoader->width;
		texelCountY = textureLoader->height;
	}

	if (textureLoader->tileMode == Latte::E_HWTILEMODE::TM_2D_TILED_THIN1 && textureLoader->computeAddrInfo.numSamples == 1)
	{
		sint32 texelCountOrigX = texelCountX;
		sint32 texelCountOrigY = texelCountY;
		texelCountX &= ~7;
		texelCountY &= ~7;
		// full tiles (assuming tileMode=4 and numSamples=1)
		// only recalculate tile related offset at the beginning of each block
		// calculate offsets in loop

		// unsure if this variant is faster:
		if (textureLoader->computeAddrInfo.microTileType == 0 && (sizeof(texelBaseType)*texelBaseTypeCount) == 8)
		{
			optimizedDecodeLoop_tm04_numSamples1_8x8_optimizedRowCopy<texelBaseType, texelBaseTypeCount, isEncodeDirection, isCompressed>(textureLoader, outputData, texelCountX, texelCountY);
		}
		else if (textureLoader->computeAddrInfo.microTileType == 0 && (sizeof(texelBaseType)*texelBaseTypeCount) == 4)
		{
			optimizedDecodeLoop_tm04_numSamples1_8x8_optimizedRowCopy<texelBaseType, texelBaseTypeCount, isEncodeDirection, isCompressed>(textureLoader, outputData, texelCountX, texelCountY);
		}
		else if (textureLoader->computeAddrInfo.microTileType == 0 && (sizeof(texelBaseType)*texelBaseTypeCount) == 1)
		{
			optimizedDecodeLoop_tm04_numSamples1_8x8_optimizedRowCopy<texelBaseType, texelBaseTypeCount, isEncodeDirection, isCompressed>(textureLoader, outputData, texelCountX, texelCountY);
		}
		else
		{
			optimizedDecodeLoop_tm04_numSamples1_8x8<texelBaseType, texelBaseTypeCount, isEncodeDirection, isCompressed>(textureLoader, outputData, texelCountX, texelCountY);
		}
		// the above code only handles full 8x8 pixel blocks, for uneven sizes we need to process the remaining pixels here
		// right border
		for (sint32 yt = 0; yt < texelCountY; yt++)
		{
			sint32 pixelOffset = (yt*textureLoader->decodedTexelCountX + texelCountX) * (sizeof(texelBaseType)*texelBaseTypeCount);
			texelBaseType* blockOutput = (texelBaseType*)(outputData + pixelOffset);
			for (sint32 xt = texelCountX; xt < texelCountOrigX; xt++)
			{
				sint32 offset = LatteAddrLib::ComputeSurfaceAddrFromCoordMacroTiledCached_tm04_sample1(xt, yt, &textureLoader->computeAddrInfo);
				uint8* blockData = textureLoader->inputData + offset;
				// copy as-is
				if (texelBaseTypeCount == 1)
				{
					if (isEncodeDirection)
						*(texelBaseType*)blockData = *blockOutput;
					else
						*blockOutput = *(texelBaseType*)blockData;
					blockOutput++;
				}
				else if (texelBaseTypeCount == 2)
				{
					if (isEncodeDirection)
					{
						((texelBaseType*)blockData)[0] = blockOutput[0];
						((texelBaseType*)blockData)[1] = blockOutput[1];
					}
					else
					{
						blockOutput[0] = ((texelBaseType*)blockData)[0];
						blockOutput[1] = ((texelBaseType*)blockData)[1];
					}
					blockOutput += 2;
				}
			}
		}
		// bottom border (with bottom right corner)
		for (sint32 yt = texelCountY; yt < texelCountOrigY; yt++)
		{
			sint32 pixelOffset = (yt*textureLoader->decodedTexelCountX) * (sizeof(texelBaseType)*texelBaseTypeCount);
			texelBaseType* blockOutput = (texelBaseType*)(outputData + pixelOffset);
			for (sint32 xt = 0; xt < texelCountOrigX; xt++)
			{
				sint32 offset = LatteAddrLib::ComputeSurfaceAddrFromCoordMacroTiledCached_tm04_sample1(xt, yt, &textureLoader->computeAddrInfo);
				uint8* blockData = textureLoader->inputData + offset;
				// copy as-is
				if (texelBaseTypeCount == 1)
				{
					if (isEncodeDirection)
						*(texelBaseType*)blockData = *blockOutput;
					else
						*blockOutput = *(texelBaseType*)blockData;
					blockOutput++;
				}
				else if (texelBaseTypeCount == 2)
				{
					if (isEncodeDirection)
					{
						((texelBaseType*)blockData)[0] = blockOutput[0];
						((texelBaseType*)blockData)[1] = blockOutput[1];
					}
					else
					{
						blockOutput[0] = ((texelBaseType*)blockData)[0];
						blockOutput[1] = ((texelBaseType*)blockData)[1];
					}
					blockOutput += 2;
				}
			}
		}
	}
	else if (textureLoader->tileMode == Latte::E_HWTILEMODE::TM_LINEAR_ALIGNED)
	{
		// optimized handler for linear textures
		uint32 sliceOffset = textureLoader->sliceIndex * textureLoader->height * textureLoader->pitch;
		for (sint32 y = 0; y < texelCountY; y++)
		{
			sint32 pixelOffset = (y*textureLoader->decodedTexelCountX) * (sizeof(texelBaseType)*texelBaseTypeCount);
			texelBaseType* blockOutput = (texelBaseType*)(outputData + pixelOffset);
			texelBaseType* blockData = (texelBaseType*)(textureLoader->inputData + (textureLoader->pitch * y + sliceOffset) * (sizeof(texelBaseType)*texelBaseTypeCount));
			for (sint32 x = 0; x < texelCountX; x++)
			{
				// copy as-is
				if (texelBaseTypeCount == 1)
				{
					if(isEncodeDirection)
						*(texelBaseType*)blockData = *blockOutput;
					else
						*blockOutput = *(texelBaseType*)blockData;
					blockData++;
					blockOutput++;
				}
				else if (texelBaseTypeCount == 2)
				{
					if (isEncodeDirection)
					{
						((texelBaseType*)blockData)[0] = blockOutput[0];
						((texelBaseType*)blockData)[1] = blockOutput[1];
					}
					else
					{
						blockOutput[0] = ((texelBaseType*)blockData)[0];
						blockOutput[1] = ((texelBaseType*)blockData)[1];
					}
					blockData += 2;
					blockOutput += 2;
				}
			}
		}
	}
	else
	{
		// generic handler
		for (sint32 y = 0; y < textureLoader->height; y += textureLoader->stepY)
		{
			sint32 pixelOffset = ((y / textureLoader->stepY)*textureLoader->decodedTexelCountX) * (sizeof(texelBaseType)*texelBaseTypeCount);
			texelBaseType* blockOutput = (texelBaseType*)(outputData + pixelOffset);
			for (sint32 x = 0; x < textureLoader->width; x += textureLoader->stepX)
			{
				uint8* blockData = LatteTextureLoader_GetInput(textureLoader, x, y);
				// copy as-is
				if (texelBaseTypeCount == 1)
				{
					if (isEncodeDirection)
						*(texelBaseType*)blockData = *blockOutput;
					else
						*blockOutput = *(texelBaseType*)blockData;
					blockOutput++;
				}
				else if (texelBaseTypeCount == 2)
				{
					if (isEncodeDirection)
					{
						((texelBaseType*)blockData)[0] = blockOutput[0];
						((texelBaseType*)blockData)[1] = blockOutput[1];
					}
					else
					{
						blockOutput[0] = ((texelBaseType*)blockData)[0];
						blockOutput[1] = ((texelBaseType*)blockData)[1];
					}
					blockOutput += 2;
				}
			}
		}
	}
}

template<typename copyType>
void optimizedLinearReadbackWriteLoop(LatteTextureLoaderCtx* textureLoader, uint8* linearPixelData, uint32 sourcePitch)
{
	// optimized for linear
	for (sint32 y = 0; y < textureLoader->height; y++)
	{
		copyType* rowPixelData = (copyType*)(linearPixelData + y * sourcePitch);
		copyType* blockData = (copyType*)LatteTextureLoader_getInputLinearOptimized_(textureLoader, 0, y, 1, 1, sizeof(copyType) * 8, textureLoader->sliceIndex, 1, 0, textureLoader->pitch, textureLoader->surfaceInfoHeight);
		if constexpr (sizeof(copyType) == 4)
		{
			memcpy_dwords(blockData, rowPixelData, textureLoader->width);
		}
		else
		{
			for (sint32 x = 0; x < textureLoader->width; x++)
			{
				*blockData = *rowPixelData;
				rowPixelData++;
				blockData++;
			}
		}
	}
}


void oracle_readback_body(LatteTextureLoaderCtx* ctx, Latte::E_GX2SURFFMT format, Latte::E_HWTILEMODE tileMode, uint8* linearPixelData, uint32 sourceRowPitch)
{
	LatteTextureLoaderCtx& textureLoader = *ctx;
	if (tileMode == Latte::E_HWTILEMODE::TM_LINEAR_ALIGNED)
	{
		if (format == Latte::E_GX2SURFFMT::R8_G8_B8_A8_UNORM ||
			format == Latte::E_GX2SURFFMT::R8_G8_B8_A8_SRGB)
		{
			optimizedLinearReadbackWriteLoop<uint32>(&textureLoader, linearPixelData, sourceRowPitch);
		}
		else if (format == Latte::E_GX2SURFFMT::R16_G16_B16_A16_UNORM)
		{
			optimizedLinearReadbackWriteLoop<uint64>(&textureLoader, linearPixelData, sourceRowPitch);
		}
		else if (format == Latte::E_GX2SURFFMT::R32_G32_B32_A32_FLOAT ||
			format == Latte::E_GX2SURFFMT::R32_G32_B32_A32_SINT ||
			format == Latte::E_GX2SURFFMT::R32_G32_B32_A32_UINT)
		{
			for (sint32 y = 0; y < textureLoader.height; y += textureLoader.stepY)
			{
				sint32 yc = y;
				sint32 pixelOffset = yc * sourceRowPitch;
				for (sint32 x = 0; x < textureLoader.width; x += textureLoader.stepX)
				{
					uint8* blockData = LatteTextureLoader_getInputLinearOptimized(&textureLoader, x, y);
					(*(uint32*)(blockData + 0)) = *(uint32*)(linearPixelData + pixelOffset + 0);
					(*(uint32*)(blockData + 4)) = *(uint32*)(linearPixelData + pixelOffset + 4);
					(*(uint32*)(blockData + 8)) = *(uint32*)(linearPixelData + pixelOffset + 8);
					(*(uint32*)(blockData + 12)) = *(uint32*)(linearPixelData + pixelOffset + 12);
					pixelOffset += 16;
				}
			}
		}
		else if (format == Latte::E_GX2SURFFMT::R32_FLOAT)
		{
			for (sint32 y = 0; y < textureLoader.height; y += textureLoader.stepY)
			{
				sint32 yc = y;
				for (sint32 x = 0; x < textureLoader.width; x += textureLoader.stepX)
				{
					uint8* blockData = LatteTextureLoader_getInputLinearOptimized(&textureLoader, x, y);
					sint32 pixelOffset = yc * sourceRowPitch + x * 4;
					(*(uint32*)(blockData + 0)) = *(uint32*)(linearPixelData + pixelOffset + 0);
				}
			}
		}
		else if (format == Latte::E_GX2SURFFMT::R16_G16_B16_A16_FLOAT)
		{
			for (sint32 y = 0; y < textureLoader.height; y += textureLoader.stepY)
			{
				sint32 yc = y;
				for (sint32 x = 0; x < textureLoader.width; x += textureLoader.stepX)
				{
					uint8* blockData = LatteTextureLoader_getInputLinearOptimized(&textureLoader, x, y);
					sint32 pixelOffset = yc * sourceRowPitch + x * 8;
					(*(uint32*)(blockData + 0)) = *(uint32*)(linearPixelData + pixelOffset + 0);
					(*(uint32*)(blockData + 4)) = *(uint32*)(linearPixelData + pixelOffset + 4);
				}
			}
		}
		else if (format == Latte::E_GX2SURFFMT::R8_G8_UNORM)
		{
			optimizedLinearReadbackWriteLoop<uint16>(&textureLoader, linearPixelData, sourceRowPitch);
		}
		else if (format == Latte::E_GX2SURFFMT::R16_G16_B16_A16_UNORM)
		{
			cemu_assert_unimplemented();
		}
		else if (format == Latte::E_GX2SURFFMT::R16_UNORM)
		{
			optimizedLinearReadbackWriteLoop<uint16>(&textureLoader, linearPixelData, sourceRowPitch);
		}
		else
		{
			cemuLog_logDebug(LogType::Force, "Linear texture readback unsupported for format 0x{:04x}", (uint32)format);
			debugBreakpoint();
		}
		return;
	}
	// generic and slow decode loops
	Latte::E_HWFMT hwFormat = Latte::GetHWFormat(format);
	if (hwFormat == Latte::E_HWFMT::HWFMT_8_8_8_8)
	{
		// used in Bayonetta 2
		for (sint32 y = 0; y < textureLoader.height; y++)
		{
			uint8* pixelInput = linearPixelData + y * sourceRowPitch;
			for (sint32 x = 0; x < textureLoader.width; x++)
			{
				uint8* outputData = LatteTextureLoader_GetInput(&textureLoader, x, y);
				*(uint32*)(outputData + 0) = *(uint32*)pixelInput;
				pixelInput += 4;
			}
		}
	}
	else if (hwFormat == Latte::E_HWFMT::HWFMT_32_FLOAT)
	{
		// required by Wind Waker for direct access to depth buffer
		// Bayonetta 2 also uses this but it converts the depth buffer to a color texture first
		for (sint32 y = 0; y < textureLoader.height; y++)
		{
			uint8* pixelInput = linearPixelData + y * sourceRowPitch;
			for (sint32 x = 0; x < textureLoader.width; x++)
			{
				uint8* outputData = LatteTextureLoader_GetInput(&textureLoader, x, y);
				*(uint32*)(outputData + 0) = *(uint32*)pixelInput;
				pixelInput += 4;
			}
		}
	}
	else
	{
		cemuLog_logDebug(LogType::Force, "Texture readback unsupported format {:04x} for tileMode 0x{:02x}", (uint32)format, tileMode);
	}
}
