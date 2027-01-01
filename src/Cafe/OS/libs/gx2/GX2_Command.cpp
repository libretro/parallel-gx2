#include "Cafe/HW/Latte/Core/Latte.h"
#include "Cafe/HW/Latte/Core/LatteDraw.h"
#include "Cafe/OS/common/OSCommon.h"
#include "Cafe/HW/Latte/Core/LattePM4.h"
#include "Cafe/OS/libs/coreinit/coreinit.h"
#include "Cafe/OS/libs/coreinit/coreinit_Thread.h"
#include "Cafe/OS/libs/TCL/TCL.h"
#include "Cafe/HW/Latte/ISA/RegDefines.h"
#include "GX2.h"
#include "GX2_Command.h"
#include "GX2_Shader.h"
#include "GX2_Misc.h"
#include "OS/libs/coreinit/coreinit_MEM.h"
#include "Cafe/HW/Latte/Core/LatteShaderAhead.h"
#include "gx2_cmdbuf.h"

namespace GX2
{
	GX2PerCoreCBState s_perCoreCBState[Espresso::CORE_COUNT];
}

void gx2WriteGather_submitU32AsBE(uint32 v)
{
	uint32 coreIndex = PPCInterpreter_getCoreIndex(PPCInterpreter_getCurrentInstance());
	if (GX2::s_perCoreCBState[coreIndex].currentWritePtr == nullptr)
		return;
	*(uint32*)(GX2::s_perCoreCBState[coreIndex].currentWritePtr) = _swapEndianU32(v);
	GX2::s_perCoreCBState[coreIndex].currentWritePtr++;
	cemu_assert_debug(GX2::s_perCoreCBState[coreIndex].currentWritePtr <= (GX2::s_perCoreCBState[coreIndex].bufferPtr + GX2::s_perCoreCBState[coreIndex].bufferSizeInU32s));
}

void gx2WriteGather_submitU32AsLE(uint32 v)
{
	uint32 coreIndex = PPCInterpreter_getCoreIndex(PPCInterpreter_getCurrentInstance());
	if (GX2::s_perCoreCBState[coreIndex].currentWritePtr == nullptr)
		return;
	*(uint32*)(GX2::s_perCoreCBState[coreIndex].currentWritePtr) = v;
	GX2::s_perCoreCBState[coreIndex].currentWritePtr++;
	cemu_assert_debug(GX2::s_perCoreCBState[coreIndex].currentWritePtr <= (GX2::s_perCoreCBState[coreIndex].bufferPtr + GX2::s_perCoreCBState[coreIndex].bufferSizeInU32s));
}

void gx2WriteGather_submitU32AsLEArray(uint32* v, uint32 numValues)
{
	uint32 coreIndex = PPCInterpreter_getCoreIndex(PPCInterpreter_getCurrentInstance());
	if (GX2::s_perCoreCBState[coreIndex].currentWritePtr == nullptr)
		return;
	memcpy_dwords(GX2::s_perCoreCBState[coreIndex].currentWritePtr, v, numValues);
	GX2::s_perCoreCBState[coreIndex].currentWritePtr += numValues;
	cemu_assert_debug(GX2::s_perCoreCBState[coreIndex].currentWritePtr <= (GX2::s_perCoreCBState[coreIndex].bufferPtr + GX2::s_perCoreCBState[coreIndex].bufferSizeInU32s));
}

namespace GX2
{

	struct GX2CommandState // mapped to PPC space since the GPU writes here
    {
    	// command pool
		MEMPTR<uint32be> commandPoolBase;
    	uint32 commandPoolSizeInU32s;
		MEMPTR<uint32be> gpuCommandReadPtr;
		// timestamp
		uint64be lastSubmissionTime;
    };

	SysAllocator<GX2CommandState> s_commandState;
	GX2PerCoreCBState s_mainCoreLastCommandState;
	bool s_cbBufferIsInternallyAllocated;

	void GX2Command_StartNewCommandBuffer(uint32 numU32s);

	// called from GX2Init. Allocates a 4MB memory chunk from which command buffers are suballocated from
	void GX2Init_commandBufferPool(void* bufferBase, uint32 bufferSize)
	{
		cemu_assert_debug(!s_commandState->commandPoolBase); // should not be allocated already
    	// setup command buffer pool. If not provided allocate a 4MB or custom size buffer
		uint32 poolSize = gx2cb_pool_words(bufferSize) * 4; // 4MB (can be overwritten by custom GX2Init parameters?)
		if (poolSize == 0)
		{
			// too small to ever hold a buffer: the buffers would wait for room for ever
			cemuLog_log(LogType::Force, "GX2: command buffer pool of 0x{:x} bytes too small, taking one of 4MB", bufferSize);
			poolSize = GX2CB_POOL_BYTES;
			bufferBase = nullptr;
		}
		if (bufferBase)
		{
			s_commandState->commandPoolBase = (uint32be*)bufferBase;
			s_cbBufferIsInternallyAllocated = false;
		}
		else
		{
			s_commandState->commandPoolBase = (uint32be*)coreinit::_weak_MEMAllocFromDefaultHeapEx(poolSize, 0x100);
			s_cbBufferIsInternallyAllocated = true;
		}
		if (!s_commandState->commandPoolBase)
		{
			cemuLog_log(LogType::Force, "GX2: Failed to allocate command buffer pool");
		}
		s_commandState->commandPoolSizeInU32s = poolSize / sizeof(uint32be);
		s_commandState->gpuCommandReadPtr = s_commandState->commandPoolBase;
		// init per-core command buffer state
		for (uint32 i = 0; i < Espresso::CORE_COUNT; i++)
		{
			s_perCoreCBState[i].bufferPtr = nullptr;
			s_perCoreCBState[i].bufferSizeInU32s = 0;
			s_perCoreCBState[i].currentWritePtr = nullptr;
			s_perCoreCBState[i].readAheadAt = kReadAheadNever;
		}
		// start first command buffer for main core
		GX2Command_StartNewCommandBuffer(0x100);
	}

	void GX2Shutdown_commandBufferPool()
	{
		if (!s_commandState->commandPoolBase)
			return;
		if (s_cbBufferIsInternallyAllocated)
			coreinit::_weak_MEMFreeToDefaultHeap(s_commandState->commandPoolBase.GetPtr());
		s_cbBufferIsInternallyAllocated = false;
		s_commandState->commandPoolBase = nullptr;
		s_commandState->commandPoolSizeInU32s = 0;
		s_commandState->gpuCommandReadPtr = nullptr;
	}

	// current position of where the GPU is reading from. Updated via a memory write command submitted to the GPU
	uint32 GX2Command_GetPoolGPUReadIndex()
	{
		stdx::atomic_ref<MEMPTR<uint32be>> _readPtr(s_commandState->gpuCommandReadPtr);
		MEMPTR<uint32be> currentReadPtr = _readPtr.load();
		cemu_assert_debug(currentReadPtr);
		return (uint32)(currentReadPtr.GetPtr() - s_commandState->commandPoolBase.GetPtr());
	}

	void GX2Command_WaitForNextBufferRetired()
	{
		uint64 retiredTimeStamp = GX2GetRetiredTimeStamp();
		retiredTimeStamp += 1;
		// but cant be higher than the submission timestamp
		stdx::atomic_ref<uint64be> _lastSubmissionTime(s_commandState->lastSubmissionTime);
		uint64 submissionTimeStamp = _lastSubmissionTime.load();
		if (retiredTimeStamp > submissionTimeStamp)
			retiredTimeStamp = submissionTimeStamp;
		GX2WaitTimeStamp(retiredTimeStamp);
	}

	void GX2Command_SetupCoreCommandBuffer(uint32be* buffer, uint32 sizeInU32s, bool isDisplayList)
	{
		uint32 coreIndex = coreinit::OSGetCoreId();
		auto& coreCBState = s_perCoreCBState[coreIndex];
		coreCBState.bufferPtr = buffer;
		coreCBState.bufferSizeInU32s = sizeInU32s;
		coreCBState.currentWritePtr = buffer;
		coreCBState.isDisplayList = isDisplayList;
		coreCBState.readAheadAt = isDisplayList ? kReadAheadNever : buffer + gx2cb_read_ahead(0, sizeInU32s, kReadAheadFirst);
	}

	// The commands the main core has written to its buffer so far, read ahead
	// of their submission where the registers the buffer starts from are
	// offered - by the idle GPU thread, or a read through to the ring's end
	// (LatteShaderAhead_OnGuestCommands); read again once as many more are
	// written, so a buffer is read a few times at most
	void GX2Command_ReadAhead(uint32 coreIndex)
	{
		auto& coreCBState = s_perCoreCBState[coreIndex];
		if (coreIndex != sGX2MainCoreIndex || coreCBState.isDisplayList || !coreCBState.bufferPtr || !coreCBState.currentWritePtr)
		{
			coreCBState.readAheadAt = kReadAheadNever;
			return;
		}
		const uint32 words = (uint32)(coreCBState.currentWritePtr - coreCBState.bufferPtr);
		LatteShaderAhead_OnGuestCommands(memory_virtualToPhysical(MEMPTR<void>(coreCBState.bufferPtr).GetMPTR()), words, TCL::TCLRingWriteIndex());
		const uint32 step = gx2cb_read_ahead(words, coreCBState.bufferSizeInU32s, kReadAheadFirst);
		coreCBState.readAheadAt = step ? coreCBState.currentWritePtr + step : kReadAheadNever;
	}

	void GX2Command_StartNewCommandBuffer(uint32 numU32s)
	{
		// On submission command buffers are padded to 32 byte alignment
		// but nowhere is it guaranteed that internal command buffers have their size aligned to 32 byte (even on console, but testing is required)
		// Thus the padding can write out of bounds but this seems to trigger only very rarely in partice. As a workaround we always pad the command buffer size to 32 bytes here
		numU32s = gx2cb_need(numU32s);

		uint32 coreIndex = coreinit::OSGetCoreId();
		auto& coreCBState = s_perCoreCBState[coreIndex];
		// grab space from command buffer pool and if necessary wait for it
		uint32be* bufferPtr = nullptr;
		uint32 bufferSizeInU32s = 0;
		uint32 readIndex;
		while (true)
		{
			// the first available spot: at the current write location up to the end of the buffer
			// (avoiding an overlap with the read location), else from the start up to the read location
			readIndex = GX2Command_GetPoolGPUReadIndex();
			uint32be* nextWritePos = coreCBState.bufferPtr ? coreCBState.bufferPtr + coreCBState.bufferSizeInU32s : s_commandState->commandPoolBase.GetPtr();
			uint32 writeIndex = nextWritePos - s_commandState->commandPoolBase;
			uint32 poolSizeInU32s = s_commandState->commandPoolSizeInU32s;
			cemu_assert_debug(readIndex < poolSizeInU32s);
			cemu_assert_debug(writeIndex < poolSizeInU32s);
			uint32 start;
			bufferSizeInU32s = gx2cb_take(readIndex, writeIndex, poolSizeInU32s, numU32s, &start);
			if (bufferSizeInU32s)
			{
				bufferPtr = s_commandState->commandPoolBase + start;
				break;
			}
			GX2Command_WaitForNextBufferRetired();
		}
		cemu_assert_debug(bufferPtr);
#ifdef CEMU_DEBUG_ASSERT
		uint32 newWriteIndex = ((bufferPtr - s_commandState->commandPoolBase) + bufferSizeInU32s) % s_commandState->commandPoolSizeInU32s;
		cemu_assert_debug(newWriteIndex != readIndex);
#endif
		// setup buffer and make it the current write gather target
		cemu_assert_debug(bufferPtr >= s_commandState->commandPoolBase && (bufferPtr + bufferSizeInU32s) <= s_commandState->commandPoolBase + s_commandState->commandPoolSizeInU32s);
		GX2Command_SetupCoreCommandBuffer(bufferPtr, bufferSizeInU32s, false);
	}

	void GX2Command_SubmitCommandBuffer(uint32be* buffer, uint32 sizeInU32s, MEMPTR<uint32be>* completionGPUReadPointer, bool triggerMarkerInterrupt)
	{
		uint32 words[GX2CB_SUBMIT_MAX];
		uint32 cmdLen = gx2cb_submit_words(words, memory_virtualToPhysical(MEMPTR<void>(buffer).GetMPTR()), sizeInU32s,
			completionGPUReadPointer ? memory_virtualToPhysical(MEMPTR<void>(completionGPUReadPointer).GetMPTR()) : 0,
			MEMPTR<void>(buffer + sizeInU32s).GetMPTR());
		uint32be cmd[GX2CB_SUBMIT_MAX];
		for (uint32 i = 0; i < cmdLen; i++)
			cmd[i] = words[i];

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
		uint32 distanceToPad = gx2cb_pad((uint32)(coreCBState.currentWritePtr - coreCBState.bufferPtr));
		while (distanceToPad)
		{
			*coreCBState.currentWritePtr = pm4HeaderType2Filler();
			coreCBState.currentWritePtr++;
			distanceToPad--;
		}
	}

	void GX2Command_Flush(uint32 numU32sForNextBuffer, bool triggerMarkerInterrupt)
	{
		uint32 coreIndex = coreinit::OSGetCoreId();
		auto& coreCBState = s_perCoreCBState[coreIndex];
		if (coreCBState.isDisplayList)
		{
			// display list
			cemu_assert_debug((uint32)(coreCBState.currentWritePtr - coreCBState.bufferPtr) < coreCBState.bufferSizeInU32s);
			cemuLog_logDebugOnce(LogType::Force, "GX2 flush called on display list");
		}
		else
		{
			// command buffer
			if (coreCBState.currentWritePtr != coreCBState.bufferPtr)
			{
				// pad the command buffer to 32 byte alignment
				GX2Command_PadCurrentBuffer();
				// submit it to the GPU
				uint32 bufferLength = (uint32)(coreCBState.currentWritePtr - coreCBState.bufferPtr);
				cemu_assert_debug(bufferLength <= coreCBState.bufferSizeInU32s);
				GX2Command_SubmitCommandBuffer(coreCBState.bufferPtr, bufferLength, &s_commandState->gpuCommandReadPtr, triggerMarkerInterrupt);
				GX2Command_StartNewCommandBuffer(numU32sForNextBuffer);
			}
			else
			{
				// current buffer is empty so we dont need to queue it
				if (numU32sForNextBuffer > coreCBState.bufferSizeInU32s)
					GX2Command_StartNewCommandBuffer(numU32sForNextBuffer);
			}
		}
	}

	void GX2Flush()
	{
		GX2Command_Flush(256, true);
	}

	uint64 GX2GetLastSubmittedTimeStamp()
	{
		stdx::atomic_ref<uint64be> _lastSubmissionTime(s_commandState->lastSubmissionTime);
		return _lastSubmissionTime.load();
	}

	uint64 GX2GetRetiredTimeStamp()
	{
		uint64be ts = 0;
		TCL::TCLTimestamp(TCL::TCLTimestampId::TIMESTAMP_LAST_BUFFER_RETIRED, &ts);
		return ts;
	}

	bool GX2WaitTimeStamp(uint64 tsWait)
	{
		// handle GPU timeout here? But for now we timeout after 60 seconds
		TCL::TCLWaitTimestamp(TCL::TCLTimestampId::TIMESTAMP_LAST_BUFFER_RETIRED, tsWait, Espresso::TIMER_CLOCK * 60);
		return true;
	}

	/*
	 * Guarantees that the requested amount of space is available on the current command buffer
	 * If the space is not available, the current command buffer is pushed to the GPU and a new one is allocated
	 */
	void GX2ReserveCmdSpace(uint32 reservedFreeSpaceInU32)
	{
		uint32 coreIndex = coreinit::OSGetCoreId();
		auto& coreCBState = s_perCoreCBState[coreIndex];
		if (coreCBState.currentWritePtr == nullptr)
			return;
		uint32 writeDistance = (uint32)(coreCBState.currentWritePtr - coreCBState.bufferPtr);
		if (writeDistance + reservedFreeSpaceInU32 > coreCBState.bufferSizeInU32s)
		{
			GX2Command_Flush(reservedFreeSpaceInU32, true);
		}
	}

	void GX2WriteGather_beginDisplayList(PPCInterpreter_t* hCPU, MPTR buffer, uint32 maxSize)
	{
		uint32 coreIndex = PPCInterpreter_getCoreIndex(hCPU);
		if (coreIndex == sGX2MainCoreIndex)
		{
			GX2Command_PadCurrentBuffer();
			cemu_assert_debug(!s_perCoreCBState[coreIndex].isDisplayList);
			s_mainCoreLastCommandState = s_perCoreCBState[coreIndex];
		}
		GX2Command_SetupCoreCommandBuffer(MEMPTR<uint32be>(buffer), maxSize/4, true);
	}

	uint32 GX2WriteGather_getDisplayListWriteDistance(sint32 coreIndex)
	{
		auto& coreCBState = s_perCoreCBState[coreIndex];
		cemu_assert_debug(coreCBState.isDisplayList);
		if (coreCBState.currentWritePtr == nullptr)
			return 0;
		return (uint32)(coreCBState.currentWritePtr - coreCBState.bufferPtr) * 4;
	}

	uint32 GX2WriteGather_endDisplayList(PPCInterpreter_t* hCPU, MPTR buffer)
	{
		uint32 coreIndex = coreinit::OSGetCoreId();
		auto& coreCBState = s_perCoreCBState[coreIndex];
		GX2Command_PadCurrentBuffer();
		uint32 finalWriteIndex = coreCBState.currentWritePtr - coreCBState.bufferPtr;
		cemu_assert_debug(finalWriteIndex <= coreCBState.bufferSizeInU32s);
		// if we are on the main GX2 core then restore the GPU command buffer
		if (coreIndex == sGX2MainCoreIndex)
		{
  			coreCBState = s_mainCoreLastCommandState;
		}
		else
		{
			coreCBState.bufferPtr = nullptr;
			coreCBState.currentWritePtr = nullptr;
			coreCBState.bufferSizeInU32s = 0;
			coreCBState.isDisplayList = false;
		}
		return finalWriteIndex * 4;
	}

	bool GX2GetCurrentDisplayList(MEMPTR<uint32be>* displayListAddr, uint32be* displayListSize)
	{
		uint32 coreIndex = coreinit::OSGetCoreId();
		auto& coreCBState = s_perCoreCBState[coreIndex];
		if (!coreCBState.isDisplayList)
			return false;
		if (displayListAddr)
			*displayListAddr = coreCBState.bufferPtr;
		if (displayListSize)
			*displayListSize = coreCBState.bufferSizeInU32s * sizeof(uint32be);
		return true;
	}

	// returns true if we are writing to a display list
	bool GX2GetDisplayListWriteStatus()
	{
		uint32 coreIndex = coreinit::OSGetCoreId();
		return s_perCoreCBState[coreIndex].isDisplayList;
	}

	void GX2BeginDisplayList(MEMPTR<void> displayListAddr, uint32 size)
	{
		GX2WriteGather_beginDisplayList(PPCInterpreter_getCurrentInstance(), displayListAddr.GetMPTR(), size);
	}

	void GX2BeginDisplayListEx(MEMPTR<void> displayListAddr, uint32 size, bool profiling)
	{
		GX2WriteGather_beginDisplayList(PPCInterpreter_getCurrentInstance(), displayListAddr.GetMPTR(), size);
	}

	uint32 GX2EndDisplayList(MEMPTR<void> displayListAddr)
	{
		cemu_assert_debug(displayListAddr != nullptr);
		uint32 displayListSize = GX2WriteGather_endDisplayList(PPCInterpreter_getCurrentInstance(), displayListAddr.GetMPTR());
		return displayListSize;
	}

	void GX2CallDisplayList(MPTR addr, uint32 size)
	{
		cemu_assert_debug((size&3) == 0);
		// write PM4 command
		uint32 words[GX2CB_CALL_WORDS];
		gx2cb_call_words(words, memory_virtualToPhysical(addr), size);
		GX2ReserveCmdSpace(GX2CB_CALL_WORDS);
		for (uint32 i = 0; i < GX2CB_CALL_WORDS; i++)
			gx2WriteGather_submitU32AsBE(words[i]);
	}

	void GX2DirectCallDisplayList(void* addr, uint32 size)
	{
		// this API submits to TCL directly and bypasses write-gatherer
		// its basically a way to manually submit a command buffer to the GPU
		uint32 coreIndex = coreinit::OSGetCoreId();
		if (coreIndex != sGX2MainCoreIndex)
		{
			cemuLog_logDebugOnce(LogType::Force, "GX2DirectCallDisplayList() called on non-main GX2 core");
		}
		if (!s_perCoreCBState[coreIndex].isDisplayList)
		{
			// make sure any preceeding commands are submitted first
			GX2Command_Flush(0x100, false);
		}
		GX2Command_SubmitCommandBuffer(static_cast<uint32be*>(addr), size / 4, nullptr, false);
	}

	void GX2CopyDisplayList(MEMPTR<uint32be*> addr, uint32 size)
	{
		// copy display list to write gather
		uint32* displayListDWords = (uint32*)addr.GetPtr();
		uint32 dwordCount = size / 4;
		if (dwordCount > GX2CB_MAX_WORDS - 8)
		{
			// more than a command buffer holds: call it where it is, as a copy would write past the buffer
			cemuLog_logOnce(LogType::APIErrors, "GX2CopyDisplayList of {} bytes past a command buffer's, called instead", size);
			GX2CallDisplayList(addr.GetMPTR(), size);
			return;
		}
		if (dwordCount > 0)
		{
			GX2ReserveCmdSpace(dwordCount);
			gx2WriteGather_submitU32AsLEArray(displayListDWords, dwordCount);
		}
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
		uint32 programAddr;
		if (!displayData || !gx2cb_patch_program((uint32)patchType, (const uint8_t*)obj, &programAddr))
		{
			cemuLog_log(LogType::Force, "GX2PatchDisplayList(): unsupported patchType {} or no shader", (uint32)patchType);
			return;
		}
		displayData[patchOffset / 4 + 2] = memory_virtualToPhysical(programAddr) >> 8;
	}

	void GX2CommandInit()
	{
		cafeExportRegister("gx2", GX2Flush, LogType::GX2);

		cafeExportRegister("gx2", GX2GetLastSubmittedTimeStamp, LogType::GX2);
		cafeExportRegister("gx2", GX2GetRetiredTimeStamp, LogType::GX2);
		cafeExportRegister("gx2", GX2WaitTimeStamp, LogType::GX2);

		cafeExportRegister("gx2", GX2BeginDisplayList, LogType::GX2);
		cafeExportRegister("gx2", GX2BeginDisplayListEx, LogType::GX2);
		cafeExportRegister("gx2", GX2EndDisplayList, LogType::GX2);

		cafeExportRegister("gx2", GX2GetCurrentDisplayList, LogType::GX2);
		cafeExportRegister("gx2", GX2GetDisplayListWriteStatus, LogType::GX2);

		cafeExportRegister("gx2", GX2CallDisplayList, LogType::GX2);
		cafeExportRegister("gx2", GX2DirectCallDisplayList, LogType::GX2);
		cafeExportRegister("gx2", GX2CopyDisplayList, LogType::GX2);

		cafeExportRegister("gx2", GX2PatchDisplayList, LogType::GX2);
	}

    void GX2CommandResetToDefaultState()
    {
		s_commandState->commandPoolBase = nullptr;
		s_commandState->commandPoolSizeInU32s = 0;
		s_commandState->gpuCommandReadPtr = nullptr;
		s_cbBufferIsInternallyAllocated = false;
    }

}
