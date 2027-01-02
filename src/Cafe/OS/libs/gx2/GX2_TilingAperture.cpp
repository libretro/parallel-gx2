#include "Cafe/OS/common/OSCommon.h"
#include "GX2.h"
#include "Cafe/HW/Latte/LatteAddrLib/LatteAddrLib.h"
#include "Cafe/HW/Latte/Core/LatteTextureLoader.h"

#include "gx2_aper.h"

static_assert(sizeof(GX2Surface) == sizeof(((gx2ap_t*)0)->surface), "the surface's layout");
static_assert(GX2AP_AREA_ADDR == MEMORY_TILINGAPERTURE_AREA_ADDR && GX2AP_AREA_SIZE == MEMORY_TILINGAPERTURE_AREA_SIZE, "the tiling aperture area");

static gx2ap_table_t sTilingApertures;

std::atomic<uint32> sGenAperatureHandle{1};

uint32 GX2TilingAperature_GenerateHandle()
{
	return sGenAperatureHandle.fetch_add(1);
}

void LatteTextureLoader_begin(LatteTextureLoaderCtx* textureLoader, uint32 sliceIndex, uint32 mipIndex, MPTR physImagePtr, MPTR physMipPtr, Latte::E_GX2SURFFMT format, Latte::E_DIM dim, uint32 width, uint32 height, uint32 depth, uint32 mipLevels, uint32 pitch, Latte::E_HWTILEMODE tileMode, uint32 swizzle);

static void GX2TilingAperature_RetileTexture(const gx2ap_t* tilingAperture, bool doWrite)
{
	gx2ap_copy_t copy;
	if (!gx2ap_plan(&copy, tilingAperture))
		return; // a mip past the surface's, or a bit depth or tile mode not copied
	uint8* inputData = (uint8*)memory_getPointerFromVirtualOffset(tilingAperture->addr);
	if (!copy.fast)
	{
		gx2ap_copy(&copy, inputData, (uint8*)memory_getPointerFromVirtualOffset(copy.out_addr), doWrite);
		return;
	}
	// 2D thin1 at 32 bits: the texture loader's own loops
	LatteTextureLoaderCtx textureLoaderCtx{};
	LatteTextureLoader_begin(&textureLoaderCtx, tilingAperture->slice, 0, copy.image_addr, copy.mip_addr, (Latte::E_GX2SURFFMT)copy.format, (Latte::E_DIM)copy.dim,
		copy.width_px, copy.height_px, copy.depth, copy.levels, copy.pitch, (Latte::E_HWTILEMODE)copy.tile_mode, copy.swizzle);
	textureLoaderCtx.decodedTexelCountX = copy.pitch;
	textureLoaderCtx.decodedTexelCountY = copy.height_px;
	if (doWrite)
		optimizedDecodeLoops<uint32, 1, true, false>(&textureLoaderCtx, inputData);
	else
		optimizedDecodeLoops<uint32, 1, false, false>(&textureLoaderCtx, inputData);
}

void gx2Export_GX2AllocateTilingApertureEx(PPCInterpreter_t* hCPU)
{
	cemuLog_log(LogType::GX2, "GX2AllocateTilingApertureEx(0x{:08x}, {}, {}, {}, 0x{:08x}, 0x{:08x})", hCPU->gpr[3], hCPU->gpr[4], hCPU->gpr[5], hCPU->gpr[6], hCPU->gpr[7], hCPU->gpr[8]);
	uint32 mipLevel = hCPU->gpr[4];
	uint32 sliceIndex = hCPU->gpr[5];
	MPTR handleOut = hCPU->gpr[7];
	MPTR addrOut = hCPU->gpr[8];
	// an aperture of nothing where there is no room, no surface or no mip
	uint32 tilingSize = 0;
	MPTR tilingAddress = MPTR_NULL;
	const uint8* surface = hCPU->gpr[3] ? (const uint8*)memory_getPointerFromVirtualOffset(hCPU->gpr[3]) : nullptr;
	if (surface && sTilingApertures.count < GX2AP_MAX)
		tilingSize = gx2ap_size(surface, mipLevel);
	if (tilingSize)
		tilingAddress = gx2ap_place(&sTilingApertures, tilingSize);
	if (tilingAddress == MPTR_NULL)
	{
		cemuLog_log(LogType::APIErrors, "GX2AllocateTilingApertureEx: none for surface 0x{:08x} mip {}", hCPU->gpr[3], mipLevel);
		if (addrOut != MPTR_NULL)
			memory_writeU32(addrOut, MPTR_NULL);
		if (handleOut != MPTR_NULL)
			memory_writeU32(handleOut, 0);
		osLib_returnFromFunction(hCPU, 0);
		return;
	}
	uint32 taHandle = GX2TilingAperature_GenerateHandle();
	gx2ap_add(&sTilingApertures, tilingAddress, tilingSize, taHandle, hCPU->gpr[6], surface, sliceIndex, mipLevel);
	// return values
	if (addrOut != MPTR_NULL)
		memory_writeU32(addrOut, tilingAddress);
	if (handleOut != MPTR_NULL)
		memory_writeU32(handleOut, taHandle);
	// load texture data into tiling area
	GX2TilingAperature_RetileTexture(&sTilingApertures.ap[sTilingApertures.count - 1], false);
	osLib_returnFromFunction(hCPU, 0);
}

void gx2Export_GX2FreeTilingAperture(PPCInterpreter_t* hCPU)
{
	cemuLog_log(LogType::GX2, "GX2FreeTilingAperture(0x{:08x})", hCPU->gpr[3]);
	sint32 i = gx2ap_find(&sTilingApertures, hCPU->gpr[3]);
	if (i >= 0)
	{
		// flush texture
		GX2TilingAperature_RetileTexture(&sTilingApertures.ap[i], true);
		gx2ap_remove(&sTilingApertures, i);
	}
	osLib_returnFromFunction(hCPU, 0);
}
