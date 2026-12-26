	struct OSDynLoad_NotifyData
	{
		MEMPTR<char> name;

		uint32be textAddr;
		uint32be textOffset;
		uint32be textSize;

		uint32be dataAddr;
		uint32be dataOffset;
		uint32be dataSize;

		uint32be readAddr;
		uint32be readOffset;
		uint32be readSize;
	};
