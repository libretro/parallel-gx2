/* from GX2_Command.cpp */
bool Take(uint32 numU32s, uint32be*& bufferPtrOut, uint32& bufferSizeOut)
{
		numU32s = (numU32s + 7) & ~0x7;

		uint32 coreIndex = coreinit::OSGetCoreId();
		auto& coreCBState = s_perCoreCBState[coreIndex];
		numU32s = std::max<uint32>(numU32s, 0x100);
		// grab space from command buffer pool and if necessary wait for it
		uint32be* bufferPtr = nullptr;
		uint32 bufferSizeInU32s = 0;
		uint32 readIndex;
		while (true)
		{
			// try to grab buffer data from first available spot:
			// 1. At the current write location up to the end of the buffer (avoiding an overlap with the read location)
			// 2. From the start of the buffer up to the read location
			readIndex = GX2Command_GetPoolGPUReadIndex();
			uint32be* nextWritePos = coreCBState.bufferPtr ? coreCBState.bufferPtr + coreCBState.bufferSizeInU32s : s_commandState->commandPoolBase.GetPtr();
			uint32 writeIndex = nextWritePos - s_commandState->commandPoolBase;
			uint32 poolSizeInU32s = s_commandState->commandPoolSizeInU32s;
			// readIndex == writeIndex can mean either buffer full or buffer empty
			// we could use GX2GetRetiredTimeStamp() == GX2GetLastSubmittedTimeStamp() to determine if the buffer is truly empty
			// but this can have false negatives since the last submission timestamp is updated independently of the read index
			// so instead we just avoid ever filling the buffer completely
			cemu_assert_debug(readIndex < poolSizeInU32s);
			cemu_assert_debug(writeIndex < poolSizeInU32s);
			if (writeIndex < readIndex)
			{
				// writeIndex has wrapped around
				uint32 wordsAvailable = readIndex - writeIndex;
				if (wordsAvailable > 0)
					wordsAvailable--; // avoid writeIndex becoming equal to readIndex
				if (wordsAvailable >= numU32s)
				{
					bufferPtr = s_commandState->commandPoolBase + writeIndex;
					bufferSizeInU32s = wordsAvailable;
					break;
				}
			}
			else
			{
				uint32 wordsAvailable = poolSizeInU32s - writeIndex;
				if (wordsAvailable > 0)
					wordsAvailable--; // avoid writeIndex becoming equal to readIndex
				if (wordsAvailable >= numU32s)
				{
					bufferPtr = nextWritePos;
					bufferSizeInU32s = wordsAvailable;
					break;
				}
				// not enough space at end of buffer, try to grab from the beginning of the buffer
				wordsAvailable = readIndex;
				if (wordsAvailable > 0)
					wordsAvailable--; // avoid writeIndex becoming equal to readIndex
				if (wordsAvailable >= numU32s)
				{
					bufferPtr = s_commandState->commandPoolBase;
					bufferSizeInU32s = wordsAvailable;
					break;
				}
			}
			return false; // no room until the GPU reads on
		}
		cemu_assert_debug(bufferPtr);
		bufferSizeInU32s = std::min<uint32>(numU32s, 0x20000); // size cap
	bufferPtrOut = bufferPtr;
	bufferSizeOut = bufferSizeInU32s;
	return true;
}

	void GX2Command_SubmitCommandBuffer(uint32be* buffer, uint32 sizeInU32s, MEMPTR<uint32be>* completionGPUReadPointer, bool triggerMarkerInterrupt)
	{
		uint32be cmd[10];
		uint32 cmdLen = 4;
		cmd[0] = pm4HeaderType3(IT_INDIRECT_BUFFER_PRIV, 3);
		cmd[1] = memory_virtualToPhysical(MEMPTR<void>(buffer).GetMPTR());
		cmd[2] = 0x00000000; // address high bits
		cmd[3] = sizeInU32s;
		if (completionGPUReadPointer)
		{
			// append command to update completionGPUReadPointer after the GPU is done with the command buffer
			cmd[4] = pm4HeaderType3(IT_MEM_WRITE, 4);
			cmd[5] = memory_virtualToPhysical(MEMPTR<void>(completionGPUReadPointer).GetMPTR()) | 2;
			cmd[6] = 0x40000;
			cmd[7] = MEMPTR<void>(buffer + sizeInU32s).GetMPTR(); // value to write
			cmd[8] = 0x00000000;
			cmdLen = 9;
		}

		betype<TCL::TCLSubmissionFlag> submissionFlags{};
		if (!triggerMarkerInterrupt)
			submissionFlags |= TCL::TCLSubmissionFlag::NO_MARKER_INTERRUPT;
		submissionFlags |= TCL::TCLSubmissionFlag::USE_RETIRED_MARKER;

		TCL::TCLSubmitToRing(cmd, cmdLen, &submissionFlags, &s_commandState->lastSubmissionTime);
	}


	void GX2Command_PadCurrentBuffer()
	{
		uint32 coreIndex = coreinit::OSGetCoreId();
		auto& coreCBState = s_perCoreCBState[coreIndex];
		if (!coreCBState.currentWritePtr)
			return;
		uint32 writeDistance = (uint32)(coreCBState.currentWritePtr - coreCBState.bufferPtr);
		if ((writeDistance&7) != 0)
		{
			uint32 distanceToPad = 0x8 - (writeDistance & 0x7);
			while (distanceToPad)
			{
				*coreCBState.currentWritePtr = pm4HeaderType2Filler();
				coreCBState.currentWritePtr++;
				distanceToPad--;
			}
		}
	}


	void GX2CallDisplayList(MPTR addr, uint32 size)
	{
		cemu_assert_debug((size&3) == 0);
		// write PM4 command
		GX2ReserveCmdSpace(4);
		gx2WriteGather_submit(pm4HeaderType3(IT_INDIRECT_BUFFER_PRIV, 3),
			memory_virtualToPhysical(addr),
			0, // high address bits
			size / 4);
	}


	enum class GX2_PATCH_TYPE : uint32
	{
		FETCH_SHADER			= 1,
		VERTEX_SHADER			= 2,
		GEOMETRY_COPY_SHADER	= 3,
		GEOMETRY_SHADER			= 4,
		PIXEL_SHADER			= 5,
		COMPUTE_SHADER			= 6
	};

	void GX2PatchDisplayList(uint32be* displayData, GX2_PATCH_TYPE patchType, uint32 patchOffset, void* obj)
	{
		cemu_assert_debug((patchOffset & 3) == 0);

		if (patchType == GX2_PATCH_TYPE::VERTEX_SHADER)
		{
			GX2VertexShader* vertexShader = (GX2VertexShader*)obj;
			displayData[patchOffset / 4 + 2] = memory_virtualToPhysical(vertexShader->GetProgramAddr()) >> 8;
		}
		else if (patchType == GX2_PATCH_TYPE::PIXEL_SHADER)
		{
			GX2PixelShader_t* pixelShader = (GX2PixelShader_t*)obj;
			displayData[patchOffset / 4 + 2] = memory_virtualToPhysical(pixelShader->GetProgramAddr()) >> 8;
		}
		else if (patchType == GX2_PATCH_TYPE::FETCH_SHADER)
		{
			GX2FetchShader* fetchShader = (GX2FetchShader*)obj;
			displayData[patchOffset / 4 + 2] = memory_virtualToPhysical(fetchShader->GetProgramAddr()) >> 8;
		}
		else if (patchType == GX2_PATCH_TYPE::GEOMETRY_COPY_SHADER)
		{
			GX2GeometryShader_t* geometryShader = (GX2GeometryShader_t*)obj;
			displayData[patchOffset / 4 + 2] = memory_virtualToPhysical(geometryShader->GetCopyProgramAddr()) >> 8;
		}
		else if (patchType == GX2_PATCH_TYPE::GEOMETRY_SHADER)
		{
			GX2GeometryShader_t* geometryShader = (GX2GeometryShader_t*)obj;
			displayData[patchOffset / 4 + 2] = memory_virtualToPhysical(geometryShader->GetGeometryProgramAddr()) >> 8;
		}
		else
		{
			cemuLog_log(LogType::Force, "GX2PatchDisplayList(): unsupported patchType {}", (uint32)patchType);
			cemu_assert_debug(false);
		}
	}
