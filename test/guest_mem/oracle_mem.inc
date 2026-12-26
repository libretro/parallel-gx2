	void DCInvalidateRange(MPTR addr, uint32 size)
	{
		MPTR addrEnd = (addr + size + 0x1F) & ~0x1F;
		addr &= ~0x1F;
		//LatteBufferCache_notifyDCFlush(addr, addrEnd - addr);
	}

	void DCFlushRange(MPTR addr, uint32 size)
	{
		MPTR addrEnd = (addr + size + 0x1F) & ~0x1F;
		addr &= ~0x1F;
		LatteBufferCache_notifyDCFlush(addr, addrEnd - addr);
	}

	void DCFlushRangeNoSync(MPTR addr, uint32 size)
	{
		MPTR addrEnd = (addr + size + 0x1F) & ~0x1F;
		addr &= ~0x1F;
		LatteBufferCache_notifyDCFlush(addr, addrEnd - addr);
	}

	void DCStoreRange(MPTR addr, uint32 size)
	{
		MPTR addrEnd = (addr + size + 0x1F) & ~0x1F;
		addr &= ~0x1F;
		//LatteBufferCache_notifyDCFlush(addr, addrEnd - addr);
	}

	void DCStoreRangeNoSync(MPTR addr, uint32 size)
	{
		MPTR addrEnd = (addr + size + 0x1F) & ~0x1F;
		addr &= ~0x1F;
		LatteBufferCache_notifyDCFlush(addr, addrEnd - addr);
	}

	void DCZeroRange(MPTR addr, uint32 size)
	{
		MPTR alignedAddr = addr & ~31;
		uint32 cachlineOffset = addr & 31;
		uint32 blocks = (cachlineOffset + size + 31) / 32;

		if (blocks > 0)
		{
			memset(memory_getPointerFromVirtualOffset(alignedAddr), 0x00, blocks * 32);
			LatteBufferCache_notifyDCFlush(alignedAddr, blocks * 32);
		}
	}

	bool OSIsAddressRangeDCValid(uint32 startOffset, uint32 range)
	{
		uint32 endOffset = startOffset + range - 1;
		uint32 boundaryLow = 0xE8000000;
		uint32 boundaryHigh = 0xEC000000;
		if (startOffset < boundaryLow || startOffset >= boundaryHigh)
			return false;
		if (endOffset < boundaryLow || endOffset >= boundaryHigh)
			return false;
		return true;
	}

	void* coreinit_memset(void* dst, uint32 value, uint32 size)
	{
		memset(dst, value, size);
		return dst;
	}

	void* coreinit_memcpy(MEMPTR<void> dst, MEMPTR<void> src, uint32 size)
	{
		if (dst.GetMPTR() == 0xFFFFFFFF)
		{
			// games this was seen in: The Swapper
			// this may be a bug in the game. The last few bytes of the address space are writable, but wrap-around behavior of COS memcpy is unknown
			cemu_assert_debug(false);
		}
		if (size > 0)
		{
			memcpy(dst.GetPtr(), src.GetPtr(), size);
			// always flushes the cache!
			LatteBufferCache_notifyDCFlush(dst.GetMPTR(), size);
		}

		return dst.GetPtr();
	}

	void* coreinit_memmove(MEMPTR<void> dst, void* src, uint32 size)
	{
		if (size > 0)
		{
			memmove(dst.GetPtr(), src, size);
			// always flushes the cache!
			LatteBufferCache_notifyDCFlush(dst.GetMPTR(), size);
		}
		return dst.GetPtr();
	}

	void* OSBlockMove(MEMPTR<void> dst, MEMPTR<void> src, uint32 size, bool flushDC)
	{
		if (size > 0)
		{
			memmove(dst.GetPtr(), src.GetPtr(), size);
			if (flushDC)
				LatteBufferCache_notifyDCFlush(dst.GetMPTR(), size);
		}
		return dst.GetPtr();
	}

	void* OSBlockSet(MEMPTR<void> dst, uint32 value, uint32 size)
	{
		memset(dst.GetPtr(), value&0xFF, size);
		return dst.GetPtr();
	}
