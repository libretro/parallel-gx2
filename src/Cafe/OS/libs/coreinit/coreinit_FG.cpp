#include "Cafe/OS/common/OSCommon.h"

#include "Cafe/OS/libs/coreinit/fg_bucket.h"

namespace coreinit
{
	MEMPTR<void> fgAddr = nullptr; // NULL if not in foreground
	MEMPTR<uint8> fgSaveAreaAddr = nullptr;

	// the areas' layout and the save and copy areas in fg_bucket.c
	MEMPTR<uint8> GetFGMemByArea(uint32 areaId)
	{
		uint32 offset;
		if (fgAddr == nullptr || !fg_area(areaId, &offset, nullptr))
			return nullptr;
		return MEMPTR<uint8>(fgAddr.GetPtr<uint8>() + offset);
	}


	bool OSGetForegroundBucket(MEMPTR<void>* offset, uint32be* size)
	{
		// return full size of foreground bucket area
		if (offset)
			*offset = { (MPTR)MEMORY_FGBUCKET_AREA_ADDR };
		if (size)
			*size = MEMORY_FGBUCKET_AREA_SIZE;
		// return true if in foreground
		return true;
	}

	// either out pointer may be null
	bool OSGetForegroundBucketFreeArea(MEMPTR<void>* offset, uint32be* size)
	{
		uint8* freeAreaAddr = GetFGMemByArea(FG_AREA_FREE).GetPtr();
		if (offset)
			*offset = freeAreaAddr;
		if (size)
			*size = FG_FREE_SIZE;
		// return true if in foreground
		return (fgAddr != nullptr);
	}

	void coreinitExport_OSGetForegroundBucket(PPCInterpreter_t* hCPU)
	{
		//debug_printf("OSGetForegroundBucket(0x%x,0x%x)\n", hCPU->gpr[3], hCPU->gpr[4]);
		// returns the whole FG bucket area (if the current process is in the foreground)
		ppcDefineParamMPTR(areaOutput, 0);
		ppcDefineParamMPTR(areaSize, 1);
		bool r = OSGetForegroundBucket((MEMPTR<void>*)memory_getPointerFromVirtualOffsetAllowNull(areaOutput), (uint32be*)memory_getPointerFromVirtualOffsetAllowNull(areaSize));
		osLib_returnFromFunction(hCPU, r ? 1 : 0);
	}

	void InitForegroundBucket()
	{
		uint32be fgSize;
		OSGetForegroundBucket(&fgAddr, &fgSize);
		uint8* freeAreaPtr = GetFGMemByArea(FG_AREA_FREE).GetPtr();
		memset(freeAreaPtr, 0, FG_FREE_SIZE);
		uint8* saveAreaPtr = GetFGMemByArea(FG_AREA_SAVE).GetPtr();
		fgSaveAreaAddr = saveAreaPtr;
		fg_save_init(saveAreaPtr, GetFGMemByArea(FG_AREA_COPY).GetPtr());
	}

	void __OSClearCopyData()
	{
		uint8* fgCopyArea = GetFGMemByArea(FG_AREA_COPY).GetPtr();
		if (fgCopyArea)
			fg_copy_clear(fgCopyArea);
	}

	// at most the area's, whatever the guest wrote to its count
	uint32 __OSGetCopyDataSize()
	{
		uint8* fgCopyArea = GetFGMemByArea(FG_AREA_COPY).GetPtr();
		return fgCopyArea ? fg_copy_size(fgCopyArea) : 0;
	}

	uint8* __OSGetCopyDataPtr()
	{
		uint8* fgCopyArea = GetFGMemByArea(FG_AREA_COPY).GetPtr();
		if (fgCopyArea)
			return fgCopyArea + 4;
		return nullptr;
	}

	bool __OSAppendCopyData(uint8* data, sint32 length)
	{
		uint8* fgCopyArea = GetFGMemByArea(FG_AREA_COPY).GetPtr();
		return fgCopyArea && fg_copy_append(fgCopyArea, data, length);
	}

	// can only make copy data smaller
	bool __OSResizeCopyData(sint32 length)
	{
		uint8* fgCopyArea = GetFGMemByArea(FG_AREA_COPY).GetPtr();
		return fgCopyArea && fg_copy_resize(fgCopyArea, length);
	}

	bool OSCopyFromClipboard(void* data, uint32be* size)
	{
		if (!size)
			return false;
		uint32 cSize = *size;
		if (cSize == 0 && data == nullptr)
			return false;
		if (OSGetForegroundBucket(nullptr, nullptr) == false)
			return false;

		// todo

		*size = 0;
		return true;
	}

	void coreinitExport_OSCopyFromClipboard(PPCInterpreter_t* hCPU)
	{
		cemuLog_logDebug(LogType::Force, "OSCopyFromClipboard(0x{:x},0x{:x})", hCPU->gpr[3], hCPU->gpr[4]);
		ppcDefineParamMEMPTR(buffer, void, 0);
		ppcDefineParamMEMPTR(size, uint32be, 1);
		bool r = OSCopyFromClipboard(buffer.GetPtr(), size.GetPtr());
		osLib_returnFromFunction(hCPU, r ? 1 : 0);
	}

	void InitializeFG()
	{
		osLib_addFunction("coreinit", "OSGetForegroundBucket", coreinitExport_OSGetForegroundBucket);
		cafeExportRegister("coreinit", OSGetForegroundBucket, LogType::CoreinitMem);
		cafeExportRegister("coreinit", OSGetForegroundBucketFreeArea, LogType::CoreinitMem);
		osLib_addFunction("coreinit", "OSCopyFromClipboard", coreinitExport_OSCopyFromClipboard);
	}
}
