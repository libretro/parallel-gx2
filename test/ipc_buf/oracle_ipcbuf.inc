// coreinit_IPCBuf.cpp's pool as it was
	void FIFOInit(IPCFifo_t* fifo, uint32 entryCount, void* entryArray)
	{
		fifo->entryCount = entryCount;
		fifo->entryArray = (FIFOEntry_t*)entryArray;
		fifo->writeIndex = 0;
		fifo->readIndex = -1;
		fifo->availableEntries = 0;
	}

	sint32 FIFOPush(IPCFifo_t* fifo, void* entry)
	{
		if (fifo->readIndex == fifo->writeIndex)
		{
			assert_dbg();
			return -8;
		}
		fifo->entryArray[(uint32)fifo->writeIndex].p = (uint8*)entry;
		if ((sint32)fifo->readIndex < 0)
		{
			// set readIndex to valid value when fifo was empty
			fifo->readIndex = fifo->writeIndex;
		}
		fifo->availableEntries = (uint32)fifo->availableEntries + 1;
		fifo->writeIndex = ((uint32)fifo->writeIndex + 1) % (uint32)fifo->entryCount;
		return 0;
	}

	sint32 FIFOPop(IPCFifo_t* fifo, uint8** entry)
	{
		*entry = nullptr;
		if ((sint32)fifo->readIndex < 0)
			return -7;
		fifo->availableEntries = (uint32)fifo->availableEntries - 1;
		*entry = fifo->entryArray[(uint32)fifo->readIndex].p.GetPtr();
		fifo->readIndex = ((uint32)fifo->readIndex + 1) % (uint32)fifo->entryCount;

		if (fifo->availableEntries == (uint32be)0)
		{
			fifo->readIndex = -1;
		}
		return 0;
	}

	void* getUpwardsAlignedAddr(void* addr, uint32 alignment)
	{
		uint64 v = ((uint64)addr + alignment - 1) & ~(uint64)(alignment - 1);
		return (uint8*)v;
	}

	void* getDownwardsAlignedAddr(void* addr, uint32 alignment)
	{
		uint64 v = ((uint64)addr) & ~(uint64)(alignment - 1);
		return (uint8*)v;
	}

	IPCBufPool_t* IPCBufPoolCreate(uint8* bufferArea, uint32 bufferSize, uint32 entrySize, uint32be* entryCountOutput, uint32 uknR7)
	{
		memset(bufferArea, 0, bufferSize);
		IPCBufPool_t* ipcBufPool = (IPCBufPool_t*)getUpwardsAlignedAddr(bufferArea, 4);
		uint8* alignedEnd = (uint8*)getDownwardsAlignedAddr(bufferArea + bufferSize, 4);
		uint8* dataStart = (uint8*)getUpwardsAlignedAddr(ipcBufPool + 1, 0x4);

		*entryCountOutput = 0;
		// todo: Validate parameters

		OSInitMutexEx(&ipcBufPool->mutex, NULL);

		ipcBufPool->fullBufferPtr = bufferArea;
		ipcBufPool->fullBufferSize = bufferSize;
		ipcBufPool->uknFromParamR7 = uknR7;

		uint32 paddedEntrySize = (entrySize + 0x3F) & ~0x3F;

		ipcBufPool->ukn10 = 0;
		ipcBufPool->magic = 0xBADF00D;

		ipcBufPool->entrySize1 = paddedEntrySize;
		ipcBufPool->entrySize2 = paddedEntrySize;

		uint32 remainingSize = (uint32)((bufferArea + bufferSize) - dataStart);
		uint32 entryCount = remainingSize / paddedEntrySize;
		if (entryCount <= 1)
			assert_dbg();

		ipcBufPool->entryCountMul4 = entryCount * 4;
		if ((uint32)ipcBufPool->entryCountMul4 >= paddedEntrySize)
		{
			// special handling required (need to adjust entry count?)
			assert_dbg();
		}
		else
		{
			entryCount--; // remove one entry to make room for entry pointer array
			ipcBufPool->entryCount = entryCount;
			*entryCountOutput = entryCount;
			ipcBufPool->entryStartPtr = (dataStart + (uint32)ipcBufPool->entryCountMul4);
			FIFOInit(&ipcBufPool->fifo, (uint32)ipcBufPool->entryCount, dataStart);
		}
		// add all entries to the fifo
		for (sint32 i = 0; i < (sint32)ipcBufPool->entryCount; i++)
		{
			uint8* entry = ipcBufPool->entryStartPtr.GetPtr() + i * (uint32)ipcBufPool->entrySize2;
			if (FIFOPush(&ipcBufPool->fifo, entry) != 0)
				return nullptr;
		}
		return ipcBufPool;
	}

	uint8* IPCBufPoolAllocate(IPCBufPool_t* ipcBufPool, uint32 size)
	{
		uint8* entry = nullptr;
		OSLockMutex(&ipcBufPool->mutex);
		if (ipcBufPool->magic == (uint32be)0xBADF00D && size <= (uint32)ipcBufPool->entrySize1)
		{
			FIFOPop(&ipcBufPool->fifo, &entry);
		}
		else
		{
			assert_dbg();
		}
		OSUnlockMutex(&ipcBufPool->mutex);
		return entry;
	}

	sint32 IPCBufPoolFree(IPCBufPool_t* ipcBufPool, uint8* entry)
	{
		OSLockMutex(&ipcBufPool->mutex);
		sint32 res = 0;
		if (ipcBufPool->magic == (uint32be)0xBADF00D)
		{
			// check if entry is actually part of the pool
			uint32 offset = (uint32)(entry - (uint8*)ipcBufPool->entryStartPtr.GetPtr());
			if ((offset % (uint32)ipcBufPool->entrySize2) != 0)
				assert_dbg();
			uint32 index = offset / (uint32)ipcBufPool->entrySize2;
			if ((index >= (uint32)ipcBufPool->entryCount))
				assert_dbg();
			FIFOPush(&ipcBufPool->fifo, entry);
		}
		else
		{
			assert_dbg();
			res = -4;
		}
		OSUnlockMutex(&ipcBufPool->mutex);
		return res;
	}
