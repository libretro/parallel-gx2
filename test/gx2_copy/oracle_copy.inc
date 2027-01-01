/* from GX2_Surface_Copy.cpp */
void GX2CopySurfaceInternal(GX2Surface* srcSurface, uint32 srcMip, uint32 srcSlice, GX2Surface* dstSurface, uint32 dstMip, uint32 dstSlice)
{
	sint32 dstWidth = dstSurface->width;
	sint32 dstHeight = dstSurface->height;
	sint32 srcWidth = srcSurface->width;
	sint32 srcHeight = srcSurface->height;

	sint32 dstMipWidth = std::max(dstWidth>>dstMip, 1);
	sint32 dstMipHeight = std::max(dstHeight>>dstMip, 1);
	sint32 srcMipWidth = std::max(srcWidth>>srcMip, 1);
	sint32 srcMipHeight = std::max(srcHeight>>srcMip, 1);

	if( dstMipWidth != srcMipWidth || dstMipHeight != srcMipHeight )
	{
		cemuLog_logDebugOnce(LogType::Force, "GX2CopySurface: Mismatching mip resolution");
		return;
	}
	// handle format
	Latte::E_GX2SURFFMT srcFormat = srcSurface->format;
	Latte::E_GX2SURFFMT dstFormat = dstSurface->format;
	auto srcHwFormat = Latte::GetHWFormat(srcFormat);
	auto dstHwFormat = Latte::GetHWFormat(dstFormat);
	// get texture info
	LatteAddrLib::AddrSurfaceInfo_OUT surfOutSrc = {0};
	GX2::GX2CalculateSurfaceInfo(srcSurface, srcMip, &surfOutSrc);
	LatteAddrLib::AddrSurfaceInfo_OUT surfOutDst = {0};
	GX2::GX2CalculateSurfaceInfo(dstSurface, dstMip, &surfOutDst);
	// check parameters
	if (srcSurface->numLevels == 0)
	{
		debug_printf("GX2CopySurface(): mip count is 0\n");
		return;
	}
	// make sure formats are compatible
	if( surfOutSrc.bpp != surfOutDst.bpp )
	{
		cemuLog_logDebug(LogType::Force, "GX2CopySurface(): Format bpp mismatch (src=0x{:04x} dst=0x{:04x})", (sint32)srcFormat, (sint32)dstFormat);
		return;
	}
	// get input pointer
	cemu_assert(srcMip < srcSurface->numLevels);
	uint8* srcDataPtr = nullptr;
	if( srcMip == 0 )
		srcDataPtr = (uint8*)memory_getPointerFromVirtualOffset(srcSurface->imagePtr);
	else if( srcMip == 1 )
		srcDataPtr = (uint8*)memory_getPointerFromVirtualOffset(srcSurface->mipPtr);
	else
		srcDataPtr = (uint8*)memory_getPointerFromVirtualOffset(srcSurface->mipPtr + srcSurface->mipOffset[srcMip - 1]);
	// get output pointer
	cemu_assert(dstMip < dstSurface->numLevels);
	uint8* dstDataPtr = nullptr;
	if( dstMip == 0 )
		dstDataPtr = (uint8*)memory_getPointerFromVirtualOffset(dstSurface->imagePtr);
	else if( dstMip == 1 )
		dstDataPtr = (uint8*)memory_getPointerFromVirtualOffset(dstSurface->mipPtr);
	else
		dstDataPtr = (uint8*)memory_getPointerFromVirtualOffset(dstSurface->mipPtr + dstSurface->mipOffset[dstMip - 1]);
	// note: pitch is taken from surfOutSrc/surfOutDst, which may different from the pitch stored in the input surface structs
	uint32 srcPitch = surfOutSrc.pitch;
	Latte::E_GX2TILEMODE srcTilemode = (srcSurface->tileMode == Latte::E_GX2TILEMODE::TM_LINEAR_SPECIAL) ? srcSurface->tileMode.value() : (Latte::E_GX2TILEMODE)surfOutSrc.hwTileMode;
	Latte::E_GX2TILEMODE dstTilemode = (dstSurface->tileMode == Latte::E_GX2TILEMODE::TM_LINEAR_SPECIAL) ? dstSurface->tileMode.value() : (Latte::E_GX2TILEMODE)surfOutDst.hwTileMode;

	if (srcTilemode == Latte::E_GX2TILEMODE::TM_LINEAR_GENERAL)
	{
		// todo - why is this necessary? GX2CalculateSurfaceInfo should already handle this
		srcPitch = srcSurface->pitch >> srcMip;
		srcPitch = std::max<uint32>(srcPitch, 1);
	}
	uint32 copyWidth = std::max<uint32>(dstWidth>>dstMip, 1);
	uint32 copyHeight = std::max<uint32>(dstHeight>>dstMip, 1);

	cemu_assert(copyWidth <= std::max<uint32>(srcWidth>>srcMip, 1));
	cemu_assert(copyHeight <= std::max<uint32>(srcHeight>>srcMip, 1));

	cemuLog_log(LogType::GX2, "GX2CopySurface:");
	cemuLog_log(LogType::GX2,"srcSurface: imagePtr=0x{:08x} mipPtr=0x{:08x} swizzle=0x{:06x} width={} height={} depth={} pitch=0x{:x} tilemode=0x{:x} format=0x{:x} mip={} slice={}",
		(uint32)srcSurface->imagePtr, (uint32)srcSurface->mipPtr, (uint32)srcSurface->swizzle, (uint32)srcSurface->width, (uint32)srcSurface->height, (uint32)srcSurface->depth, (uint32)srcSurface->pitch,
		(uint32)srcSurface->tileMode.value(), (uint32)srcSurface->format.value(), srcMip, srcSlice);
	cemuLog_log(LogType::GX2, "dstSurface: imagePtr=0x{:08x} mipPtr=0x{:08x} swizzle=0x{:06x} width={} height={} depth={} pitch=0x{:x} tilemode=0x{:x} format=0x{:x} mip={} slice={}",
		(uint32)dstSurface->imagePtr, (uint32)dstSurface->mipPtr, (uint32)dstSurface->swizzle, (uint32)dstSurface->width, (uint32)dstSurface->height, (uint32)dstSurface->depth, (uint32)dstSurface->pitch,
		(uint32)dstSurface->tileMode.value(), (uint32)dstSurface->format.value(), dstMip, dstSlice);

	bool isGX2CPUCopy = srcSurface->tileMode == Latte::E_GX2TILEMODE::TM_LINEAR_SPECIAL || dstSurface->tileMode == Latte::E_GX2TILEMODE::TM_LINEAR_SPECIAL;
	if (isGX2CPUCopy)
	{
		LatteSurfaceCopyParam srcCopy{};
		srcCopy.physDataAddr = MEMPTR<void>(srcDataPtr).GetMPTR();
		srcCopy.swizzle = srcSurface->swizzle;
		srcCopy.surfaceFormat = srcSurface->format;
		srcCopy.heightInTexels = surfOutSrc.height;
		srcCopy.pitch = surfOutSrc.pitch;
		srcCopy.dim = srcSurface->dim;
		srcCopy.tilemode = srcTilemode;
		srcCopy.aa = srcSurface->aa;
		srcCopy.sliceIndex = (sint32)srcSlice;

		LatteSurfaceCopyParam dstCopy{};
		dstCopy.physDataAddr = MEMPTR<void>(dstDataPtr).GetMPTR();
		dstCopy.swizzle = dstSurface->swizzle;
		dstCopy.surfaceFormat = dstSurface->format;
		dstCopy.heightInTexels = surfOutDst.height;
		dstCopy.pitch = surfOutDst.pitch;
		dstCopy.dim = dstSurface->dim;
		dstCopy.tilemode = dstTilemode;
		dstCopy.aa = dstSurface->aa;
		dstCopy.sliceIndex = (sint32)dstSlice;

		LatteSurfaceCopyRect copyRect{};
		copyRect.x = 0;
		copyRect.y = 0;
		copyRect.width = copyWidth;
		copyRect.height = copyHeight;

		LatteAsyncCommand_queueTextureCopy(srcCopy, dstCopy, copyRect);
		// cpu copies have to be finished by the time GX2CopySurface returns
		// since we delegate the copy to the Latte thread, we have to wait for it to finish here
		LatteAsyncCommands_waitUntilAllProcessed();
		return;
	}

	// copy via GPU commands
	// for simplicity and performance Cemu uses a HLE command to handle surface copies,
	// a more accurate implementation would setup actual drawcalls to copy the texture data
	GX2::GX2ReserveCmdSpace(23);
	gx2WriteGather_submit(pm4HeaderType3(IT_HLE_COPY_SURFACE_NEW, 4+9*2),
	// copy rect
	(uint32)0, // x
	(uint32)0, // y
	(uint32)copyWidth,
	(uint32)copyHeight,
	// src
	(uint32)MEMPTR<void>(srcDataPtr).GetMPTR(),
	(uint32)srcSurface->swizzle,
	(uint32)srcSurface->format.value(),
	(uint32)surfOutSrc.pitch,
	(uint32)surfOutSrc.height,
	srcSlice,
	(uint32)srcSurface->dim.value(),
	(uint32)srcTilemode,
	(uint32)srcSurface->aa,
	// dst
	(uint32)MEMPTR<void>(dstDataPtr).GetMPTR(),
	(uint32)dstSurface->swizzle,
	(uint32)dstSurface->format.value(),
	(uint32)surfOutDst.pitch,
	(uint32)surfOutDst.height,
	dstSlice,
	(uint32)dstSurface->dim.value(),
	(uint32)dstTilemode,
	(uint32)dstSurface->aa
	);
}

void gx2Surface_GX2CopySurface(GX2Surface* srcSurface, uint32 srcMip, uint32 srcSlice, GX2Surface* dstSurface, uint32 dstMip, uint32 dstSlice)
{
	GX2CopySurfaceInternal(srcSurface, srcMip, srcSlice, dstSurface, dstMip, dstSlice);
}

void gx2Export_GX2CopySurface(PPCInterpreter_t* hCPU)
{
	GX2Surface* srcSurface = (GX2Surface*)memory_getPointerFromVirtualOffset(hCPU->gpr[3]);
	uint32 srcMip = hCPU->gpr[4];
	uint32 srcSlice = hCPU->gpr[5];
	GX2Surface* dstSurface = (GX2Surface*)memory_getPointerFromVirtualOffset(hCPU->gpr[6]);
	uint32 dstMip = hCPU->gpr[7];
	uint32 dstSlice = hCPU->gpr[8];
	gx2Surface_GX2CopySurface(srcSurface, srcMip, srcSlice, dstSurface, dstMip, dstSlice);
	osLib_returnFromFunction(hCPU, 0);
}

typedef struct
{
	sint32 left;
	sint32 top;
	sint32 right;
	sint32 bottom;
}GX2Rect_t;

typedef struct
{
	sint32 x;
	sint32 y;
}GX2Point_t;

void gx2Export_GX2CopySurfaceEx(PPCInterpreter_t* hCPU)
{
	cemuLog_logDebug(LogType::Force, "GX2CopySurfaceEx(0x{:08x},{},{},0x{:08x},{},{},{},0x{:08x},0x{:08x})", hCPU->gpr[3], hCPU->gpr[4], hCPU->gpr[5], hCPU->gpr[6], hCPU->gpr[7], hCPU->gpr[8], hCPU->gpr[9], hCPU->gpr[10], memory_readU32(hCPU->gpr[1]+0x8));
	GX2Surface* srcSurface = (GX2Surface*)memory_getPointerFromVirtualOffset(hCPU->gpr[3]);
	uint32 srcMip = hCPU->gpr[4];
	uint32 srcSlice = hCPU->gpr[5];
	GX2Surface* dstSurface = (GX2Surface*)memory_getPointerFromVirtualOffset(hCPU->gpr[6]);
	uint32 dstMip = hCPU->gpr[7];
	uint32 dstSlice = hCPU->gpr[8];
	sint32 rectCount = hCPU->gpr[9];
	MPTR rectSrcArrayMPTR = hCPU->gpr[10];
	MPTR pointDstArrayMPTR = memory_readU32(hCPU->gpr[1]+0x8);

	GX2Rect_t* rectSrc = (GX2Rect_t*)memory_getPointerFromVirtualOffset(rectSrcArrayMPTR);
	GX2Point_t* rectDst = (GX2Point_t*)memory_getPointerFromVirtualOffset(pointDstArrayMPTR);
	for (sint32 i = 0; i < rectCount; i++)
	{
		cemuLog_logDebug(LogType::Force, "rect left-top: {}/{} size: {}/{}", _swapEndianU32(rectSrc->left), _swapEndianU32(rectSrc->top), _swapEndianU32(rectSrc->right) - _swapEndianU32(rectSrc->left), _swapEndianU32(rectSrc->bottom) - _swapEndianU32(rectSrc->top));
	}

#ifdef CEMU_DEBUG_ASSERT
	if( rectCount != 1 )
		assert_dbg();
	if( srcMip != 0 )
		assert_dbg();
	if( srcSlice != 0 )
		assert_dbg();
	if( dstMip != 0 )
		assert_dbg();
	if( dstSlice != 0 )
		assert_dbg();
#endif

	for(sint32 i=0; i<rectCount; i++)
	{
		uint32 srcWidth = srcSurface->width;
		uint32 srcHeight = srcSurface->height;
		// calculate rect size
		sint32 rectSrcX = (sint32)_swapEndianU32((uint32)rectSrc[i].left);
		sint32 rectSrcY = (sint32)_swapEndianU32((uint32)rectSrc[i].top);
		sint32 rectWidth = (sint32)_swapEndianU32((uint32)rectSrc[i].right) - rectSrcX;
		sint32 rectHeight = (sint32)_swapEndianU32((uint32)rectSrc[i].bottom) - rectSrcY;
		if( rectSrcX == 0 && rectSrcY == 0 && rectWidth == srcWidth && rectHeight == srcHeight )
		{
			// special case in which GX2CopySurfaceEx acts like GX2CopySurface()
			gx2Surface_GX2CopySurface(srcSurface, srcMip, srcSlice, dstSurface, dstMip, dstSlice);
		}
	}

	osLib_returnFromFunction(hCPU, 0);
}

void gx2Export_GX2ResolveAAColorBuffer(PPCInterpreter_t* hCPU)
{
	debug_printf("GX2ResolveAAColorBuffer(0x%08x,0x%08x,%d,%d)\n", hCPU->gpr[3], hCPU->gpr[4], hCPU->gpr[5], hCPU->gpr[6]);
	GX2ColorBuffer* srcColorBuffer = (GX2ColorBuffer*)memory_getPointerFromVirtualOffset(hCPU->gpr[3]);
	GX2Surface* srcSurface = &srcColorBuffer->surface;
	GX2Surface* dstSurface = (GX2Surface*)memory_getPointerFromVirtualOffset(hCPU->gpr[4]);
	uint32 srcMip = srcColorBuffer->viewMip;
	uint32 dstMip = hCPU->gpr[5];
	uint32 srcSlice = srcColorBuffer->viewFirstSlice;
	uint32 dstSlice = hCPU->gpr[6];

#ifdef CEMU_DEBUG_ASSERT
	if( srcColorBuffer->viewMip != 0 || srcColorBuffer->viewFirstSlice != 0 )
		assert_dbg();
#endif

	// allocate pixel buffer
	sint32 dstWidth = dstSurface->width;
	sint32 dstHeight = dstSurface->height;
	sint32 srcWidth = srcSurface->width;
	sint32 srcHeight = srcSurface->height;

	uint32 dstMipWidth = std::max(dstWidth>>dstMip, 1);
	uint32 dstMipHeight = std::max(dstHeight>>dstMip, 1);
	uint32 srcMipWidth = std::max(srcWidth>>srcMip, 1);
	uint32 srcMipHeight = std::max(srcHeight>>srcMip, 1);

	// check if surface properties match
	if( srcSurface->width != dstSurface->width || srcSurface->height != dstSurface->height )
	{
		osLib_returnFromFunction(hCPU, 0);
		return;
	}
	if( dstMipWidth != srcMipWidth || dstMipHeight != srcMipHeight )
	{
		cemu_assert_suspicious();
		osLib_returnFromFunction(hCPU, 0);
		return;
	}
	// handle format
	Latte::E_GX2SURFFMT srcFormat = srcSurface->format;
	Latte::E_GX2SURFFMT dstFormat = dstSurface->format;
	sint32 srcStepX = 1;
	sint32 srcStepY = 1;
	sint32 dstStepX = 1;
	sint32 dstStepY = 1;
	auto srcHwFormat = Latte::GetHWFormat(srcFormat);
	auto dstHwFormat = Latte::GetHWFormat(dstFormat);
	// calculate step size for compressed textures
	if( Latte::IsCompressedFormat(srcHwFormat) )
	{
		srcStepX = 4;
		srcStepY = 4;
	}
	if(Latte::IsCompressedFormat(dstHwFormat) )
	{
		dstStepX = 4;
		dstStepY = 4;
	}
	cemu_assert_debug(srcStepX == dstStepX && srcStepY == dstStepY);

	if( srcHwFormat != dstHwFormat )
	{
		// mismatching format
		debug_printf("GX2ResolveAAColorBuffer(): Format mismatch\n");
		cemu_assert_unimplemented();
		osLib_returnFromFunction(hCPU, 0);
		return;
	}
	GX2CopySurfaceInternal(srcSurface, srcMip, srcSlice, dstSurface, dstMip, dstSlice);
	osLib_returnFromFunction(hCPU, 0);
}

void gx2Export_GX2ConvertDepthBufferToTextureSurface(PPCInterpreter_t* hCPU)
{
	cemuLog_log(LogType::GX2, "GX2ConvertDepthBufferToTextureSurface(0x{:x}, 0x{:x}, {}, {})", hCPU->gpr[3], hCPU->gpr[4], hCPU->gpr[5], hCPU->gpr[6]);
	GX2DepthBuffer* depthBuffer = (GX2DepthBuffer*)memory_getPointerFromVirtualOffset(hCPU->gpr[3]);
	GX2Surface* dstSurface = (GX2Surface*)memory_getPointerFromVirtualOffset(hCPU->gpr[4]);
	uint32 dstMip = hCPU->gpr[5];
	uint32 dstSlice = hCPU->gpr[6];

	if (dstMip != 0 || dstSlice != 0)
		debugBreakpoint();
	// get texture info
	LatteAddrLib::AddrSurfaceInfo_OUT surfOutSrc = { 0 };
	GX2::GX2CalculateSurfaceInfo(&depthBuffer->surface, 0, &surfOutSrc);
	LatteAddrLib::AddrSurfaceInfo_OUT surfOutDst = { 0 };
	GX2::GX2CalculateSurfaceInfo(dstSurface, 0, &surfOutDst);

	if (depthBuffer->surface.imagePtr == dstSurface->imagePtr)
	{
		// in-place re-tiling doesn't need any actual copy operation?
		if (dstMip != 0 || dstSlice != 0)
			debugBreakpoint();
		debug_printf("In-place re-tiling\n");
		osLib_returnFromFunction(hCPU, 0);
		return;
	}

	uint32 numSlices = std::max<uint32>(depthBuffer->viewNumSlices, 1);
	for (uint32 subSliceIndex = 0; subSliceIndex < numSlices; subSliceIndex++)
	{
		// send copy command to GPU
		GX2CopySurfaceInternal(&depthBuffer->surface, depthBuffer->viewMip.value(), depthBuffer->viewFirstSlice.value() + subSliceIndex, dstSurface, dstMip, dstSlice + subSliceIndex);
	}

	osLib_returnFromFunction(hCPU, 0);
}
