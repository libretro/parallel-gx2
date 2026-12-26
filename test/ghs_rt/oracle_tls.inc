// coreinit_GHS.cpp's __tls_get_addr as it was
	struct OSTLSBlock
	{
		MPTR addr;
		uint32 ukn04;
	};

	static_assert(sizeof(OSTLSBlock) == 8);

	struct TLS_Index
	{
		uint16 ukn00;
		uint16 tlsModuleIndex;
		MPTR   ukn04;
	};

	void* __tls_get_addr(TLS_Index* tlsIndex)
	{
		OSThread_t* currentThread = coreinit::OSGetCurrentThread();

		if (_swapEndianU16(tlsIndex->tlsModuleIndex) == 0)
			assert_dbg();

		// check if we need to allocate additional TLS blocks for this thread
		if (_swapEndianU16(tlsIndex->tlsModuleIndex) >= _swapEndianU32(currentThread->numAllocatedTLSBlocks))
		{
			uint32 allocSize = (RPLLoader_GetMaxTLSModuleIndex() + 1) * sizeof(OSTLSBlock); // __OSDynLoad_gTLSHeader.ukn00 * 8;
			MPTR allocMem = coreinit_allocFromSysArea(allocSize, 4);
			memset(memory_getPointerFromVirtualOffset(allocMem), 0, allocSize);
			if (_swapEndianU32(currentThread->numAllocatedTLSBlocks) != 0)
			{
				// keep previously allocated blocks
				memcpy(memory_getPointerFromVirtualOffset(allocMem), memory_getPointerFromVirtualOffset(_swapEndianU32(currentThread->tlsBlocksMPTR)), _swapEndianU32(currentThread->numAllocatedTLSBlocks) * 8);
			}
			currentThread->tlsBlocksMPTR = _swapEndianU32(allocMem);
			currentThread->numAllocatedTLSBlocks = _swapEndianU16(RPLLoader_GetMaxTLSModuleIndex() + 1);
		}
		// look up TLS address based on moduleIndex
		OSTLSBlock* tlsBlock = (OSTLSBlock*)memory_getPointerFromVirtualOffsetAllowNull(_swapEndianU32(currentThread->tlsBlocksMPTR) + sizeof(OSTLSBlock) * (uint32)_swapEndianU16(tlsIndex->tlsModuleIndex));
		if (tlsBlock->addr != _swapEndianU32(MPTR_NULL))
		{
			//osLib_returnFromFunction(hCPU, _swapEndianU32(tlsBlock->addr)+_swapEndianU32(tlsIndex->ukn04));
			return memory_getPointerFromVirtualOffset(_swapEndianU32(tlsBlock->addr) + _swapEndianU32(tlsIndex->ukn04));
		}
		// alloc data for TLS block
		uint8* tlsSectionData = nullptr;
		sint32 tlsSize = 0;

		bool r = RPLLoader_GetTLSDataByTLSIndex((sint16)_swapEndianU16(tlsIndex->tlsModuleIndex), &tlsSectionData, &tlsSize);
		cemu_assert(r);
		cemu_assert(tlsSize != 0);

		MPTR tlsData = coreinit_allocFromSysArea(tlsSize, 32);
		memcpy(memory_getPointerFromVirtualOffset(tlsData), tlsSectionData, tlsSize);
		tlsBlock->addr = _swapEndianU32(tlsData);
		return memory_getPointerFromVirtualOffset(_swapEndianU32(tlsBlock->addr) + _swapEndianU32(tlsIndex->ukn04));
	}
