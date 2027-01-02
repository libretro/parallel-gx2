#include "Cafe/OS/common/OSCommon.h"
#include "Cafe/HW/Espresso/PPCState.h"
#include "Cafe/HW/Espresso/PPCCallback.h"
#include "Cafe/OS/libs/snd_core/ax.h"
#include "Cafe/OS/libs/snd_core/ax_internal.h"
#include "Cafe/OS/libs/coreinit/coreinit_Thread.h"
#include "Cafe/OS/libs/snd_core/ax_vpb.h"

namespace snd_core
{
	inline void AXSetSyncFlag(AXVPB* vpb, uint32 flags)
	{
		vpb->sync = (uint32be)((uint32)vpb->sync | flags);
	}

	inline void AXResetSyncFlag(AXVPB* vpb, uint32 flags)
	{
		vpb->sync = (uint32be)((uint32)vpb->sync & ~flags);
	}

	/* voice lists */
	SysAllocator<coreinit::OSFastMutex> __AXVoiceListMutex;

	// A guest fast mutex (a compare-and-swap when free, the scheduler only for
	// a thread that must wait), held by the guest thread: a host spinlock was
	// held across the title's drop callback, which spun for good when the
	// callback freed a voice, or when another guest thread on the same host
	// thread wanted it
	void AXVoiceList_Lock()
	{
		coreinit::OSFastMutex_Lock(__AXVoiceListMutex.GetPtr());
	}

	void AXVoiceList_Unlock()
	{
		coreinit::OSFastMutex_Unlock(__AXVoiceListMutex.GetPtr());
	}

	// room for every voice from the start: nothing allocated while a game plays
	std::vector<AXVPB*> __AXVoicesPerPriority[AX_PRIORITY_MAX];
	std::vector<AXVPB*> __AXFreeVoices;

	void AXVoiceList_AddFreeVoice(AXVPB* vpb)
	{
		cemu_assert(vpb->priority != AX_PRIORITY_FREE);
		__AXFreeVoices.push_back(vpb);
		vpb->prev = nullptr;
		vpb->next = nullptr;
	}

	AXVPB* AXVoiceList_GetFreeVoice()
	{
		if (__AXFreeVoices.empty())
			return nullptr;
		AXVPB* vpb = __AXFreeVoices.back();
		__AXFreeVoices.pop_back();
		return vpb;
	}

	std::vector<AXVPB*>& AXVoiceList_GetFreeVoices()
	{
		return __AXFreeVoices;
	}

	void AXVoiceList_AddVoice(AXVPB* vpb, sint32 priority)
	{
		cemu_assert(priority != AX_PRIORITY_FREE && priority < AX_PRIORITY_MAX);
		__AXVoicesPerPriority[priority].push_back(vpb);
		vpb->next = nullptr;
		vpb->prev = nullptr;
		vpb->priority = priority;
	}

	void AXVoiceList_RemoveVoice(AXVPB* vpb)
	{
		uint32 priority = (uint32)vpb->priority;
		cemu_assert(priority != AX_PRIORITY_FREE && priority < AX_PRIORITY_MAX);
		vectorRemoveByValue(__AXVoicesPerPriority[priority], vpb);
	}

	AXVPB* AXVoiceList_GetLeastRecentVoiceByPriority(uint32 priority)
	{
		cemu_assert(priority != AX_PRIORITY_FREE && priority < AX_PRIORITY_MAX);
		if (__AXVoicesPerPriority[priority].empty())
			return nullptr;
		return __AXVoicesPerPriority[priority].front();
	}

	std::vector<AXVPB*>& AXVoiceList_GetListByPriority(uint32 priority)
	{
		cemu_assert(priority != AX_PRIORITY_FREE && priority < AX_PRIORITY_MAX);
		return __AXVoicesPerPriority[priority];
	}

    void AXVoiceList_Reset()
    {
        __AXFreeVoices.clear();
        __AXFreeVoices.reserve(AX_MAX_VOICES);
        for (uint32 i = 0; i < AX_PRIORITY_MAX; i++)
        {
            __AXVoicesPerPriority[i].clear();
            __AXVoicesPerPriority[i].reserve(AX_MAX_VOICES);
        }
        coreinit::OSFastMutex_Init(__AXVoiceListMutex.GetPtr(), nullptr);
    }

	SysAllocator<AXVPBInternal_t, AX_MAX_VOICES> _buffer__AXVPBInternalVoiceArray;
	AXVPBInternal_t* __AXVPBInternalVoiceArray;

	SysAllocator<AXVPBInternal_t, AX_MAX_VOICES> _buffer__AXVPBInternalVoiceShadowCopyArray;
	AXVPBInternal_t* __AXVPBInternalVoiceShadowCopyArrayPtr; // this is the array used by audio mixing (it's synced at the beginning of every audio frame with __AXVPBInternalVoiceArray)

	SysAllocator<AXVPBItd, AX_MAX_VOICES> _buffer__AXVPBItdArray;
	AXVPBItd* __AXVPBItdArrayPtr;

	SysAllocator<AXVPB, AX_MAX_VOICES> _buffer__AXVPBArray;
	AXVPB* __AXVPBArrayPtr;

	struct AXUSERPROTECTION
	{
		MPTR threadMPTR;
		uint32 count;
	};

	uint32 __AXUserProtectionArraySize = 0;
	AXUSERPROTECTION __AXUserProtectionArray[AX_MAX_VOICES] = { 0 };
	AXUSERPROTECTION __AXVoiceProtection[AX_MAX_VOICES] = { 0 };

	bool AXUserIsProtected()
	{
		return __AXUserProtectionArraySize != 0;
	}

	sint32 AXUserBegin()
	{
		// some games (e.g. Color Splash) can block themselves from calling AXSetVoice* API in time if a thread gets 
		// rescheduled while inside a AXUserBegin() + AXUserEnd() block
		// to prevent this from happening we extend the current thread's quantum while the protection is raised
		PPCCore_boostQuantum(10000);

		if (AXIst_IsFrameBeingProcessed())
		{
			return -2;
		}
		MPTR currentThreadMPTR = memory_getVirtualOffsetFromPointer(coreinit::OSGetCurrentThread());
		for (sint32 i = __AXUserProtectionArraySize - 1; i >= 0; i--)
		{
			if (__AXUserProtectionArray[i].threadMPTR == currentThreadMPTR)
			{
				sint32 newCount = __AXUserProtectionArray[i].count + 1;
				__AXUserProtectionArray[i].count = newCount;
				return newCount;
			}
		}
		// no matching entry found
		if (__AXUserProtectionArraySize >= AX_MAX_VOICES)
		{
			// no entry available
			return -4;
		}
		// create new entry
		if (__AXUserProtectionArraySize < 0)
			assert_dbg();
		sint32 entryIndex = __AXUserProtectionArraySize;
		__AXUserProtectionArray[entryIndex].threadMPTR = currentThreadMPTR;
		__AXUserProtectionArray[entryIndex].count = 1;
		__AXUserProtectionArraySize++;
		return 1;
	}

	sint32 AXUserEnd()
	{
		PPCCore_deboostQuantum(10000);
		if (AXIst_IsFrameBeingProcessed())
			return -2;
		MPTR currentThreadMPTR = memory_getVirtualOffsetFromPointer(coreinit::OSGetCurrentThread());
		for (sint32 i = __AXUserProtectionArraySize - 1; i >= 0; i--)
		{
			if (__AXUserProtectionArray[i].threadMPTR == currentThreadMPTR)
			{
				sint32 newCount = __AXUserProtectionArray[i].count - 1;
				__AXUserProtectionArray[i].count = newCount;
				if (__AXUserProtectionArray[i].count == 0)
				{
					// count == 0 -> remove entry
					if (i >= (sint32)(__AXUserProtectionArraySize - 1))
					{
						// entry is last in array, can just decrease array size
						__AXUserProtectionArraySize--;
						__AXUserProtectionArray[i].threadMPTR = MPTR_NULL;
					}
					else
					{
						// remove entry by shifting all remaining entries
						//for (sint32 f = i; f >= 0; f--)
						//{
						//	__AXUserProtectionArray[f].threadMPTR = __AXUserProtectionArray[f + 1].threadMPTR;
						//	__AXUserProtectionArray[f].count = __AXUserProtectionArray[f + 1].count;
						//}
						cemu_assert_debug(false);
					}
					// remove entries associated with the current thread from __AXVoiceProtection[] if the count is zero
					for (sint32 f = 0; f < AX_MAX_VOICES; f++)
					{
						if (__AXVoiceProtection[f].threadMPTR == currentThreadMPTR && __AXVoiceProtection[f].count == 0)
						{
							__AXVoiceProtection[f].threadMPTR = MPTR_NULL;
						}
					}
				}
				return newCount;
			}
		}
		cemu_assert_debug(false); // voice not found in list, did the game not call AXUserBegin()?
		return -3;
	}

	bool AXVoiceProtection_IsProtectedByAnyThread(AXVPB* vpb)
	{
		sint32 index = vpb->index;
		return __AXVoiceProtection[index].threadMPTR != MPTR_NULL;
	}

	bool AXVoiceProtection_IsProtectedByCurrentThread(AXVPB* vpb)
	{
		sint32 index = vpb->index;
		bool isProtected = false;
		if (AXIst_IsFrameBeingProcessed())
			isProtected = __AXVoiceProtection[index].threadMPTR != MPTR_NULL;
		else
			isProtected = __AXVoiceProtection[index].threadMPTR != memory_getVirtualOffsetFromPointer(coreinit::OSGetCurrentThread());
		return isProtected;
	}

	void AXVoiceProtection_Acquire(AXVPB* vpb)
	{
		sint32 index = vpb->index;
		if (AXUserIsProtected() == false)
			return;
		if (AXIst_IsFrameBeingProcessed())
			return;
		if (__AXVoiceProtection[index].threadMPTR == MPTR_NULL)
		{
			__AXVoiceProtection[index].threadMPTR = memory_getVirtualOffsetFromPointer(coreinit::OSGetCurrentThread());
			// does not set count?
		}
	}

	void AXVoiceProtection_Release(AXVPB* vpb)
	{
		sint32 index = vpb->index;
		__AXVoiceProtection[index].threadMPTR = MPTR_NULL;
		__AXVoiceProtection[index].count = 0;
	}

	sint32 AXVoiceBegin(AXVPB* voice)
	{
		if (voice == nullptr)
		{
			cemuLog_log(LogType::Force, "AXVoiceBegin(): Invalid voice");
			return -1;
		}
		uint32 index = (uint32)voice->index;
		if (index >= AX_MAX_VOICES)
		{
			cemuLog_log(LogType::Force, "AXVoiceBegin(): Invalid voice index");
			return -1;
		}
		if (AXIst_IsFrameBeingProcessed())
			return -2;
		MPTR currentThreadMPTR = memory_getVirtualOffsetFromPointer(coreinit::OSGetCurrentThread());
		if (__AXVoiceProtection[index].threadMPTR == MPTR_NULL)
		{
			__AXVoiceProtection[index].threadMPTR = currentThreadMPTR;
			__AXVoiceProtection[index].count = 1;
			return 1;
		}
		else if (__AXVoiceProtection[index].threadMPTR == currentThreadMPTR)
		{
			__AXVoiceProtection[index].count++;
			return __AXVoiceProtection[index].count;
		}
		return -1;
	}

	sint32 __GetThreadProtection(MPTR threadMPTR)
	{
		for (sint32 i = __AXUserProtectionArraySize - 1; i >= 0; i--)
		{
			if (__AXUserProtectionArray[i].threadMPTR == threadMPTR)
				return i;
		}
		return -1;
	}

	sint32 AXVoiceEnd(AXVPB* voice)
	{
		if (voice == nullptr)
		{
			cemuLog_log(LogType::Force, "AXVoiceBegin(): Invalid voice");
			return -1;
		}
		uint32 index = (uint32)voice->index;
		if (index >= AX_MAX_VOICES)
		{
			cemuLog_log(LogType::Force, "AXVoiceBegin(): Invalid voice index");
			return -1;
		}
		if (AXIst_IsFrameBeingProcessed())
			return -2;
		MPTR currentThreadMPTR = memory_getVirtualOffsetFromPointer(coreinit::OSGetCurrentThread());
		if (__AXVoiceProtection[index].threadMPTR == currentThreadMPTR)
		{
			if (__AXVoiceProtection[index].count > 0)
				__AXVoiceProtection[index].count--;
			if (__AXVoiceProtection[index].count == 0)
			{
				if (__GetThreadProtection(currentThreadMPTR) == -1)
				{
					__AXVoiceProtection[index].threadMPTR = 0;
				}
			}
			sint32 count = __AXVoiceProtection[index].count;
			return count;
		}
		else
		{
			if (__AXVoiceProtection[index].threadMPTR == MPTR_NULL)
			{
				return -3;
			}
			else
			{
				return -1;
			}
		}
	}

	void AXVPB_SetVoiceDefault(AXVPB* vpb)
	{
		AXVPBInternal_t* internal = GetInternalVoice(vpb);
		uint32 index = GetVoiceIndex(vpb);
		vpb->playbackState = 0;
		vpb->sync = 0;
		AXSetSyncFlag(vpb, AX_SYNCFLAG_PLAYBACKSTATE);
		AXSetSyncFlag(vpb, AX_SYNCFLAG_SRCDATA);
		AXSetSyncFlag(vpb, AX_SYNCFLAG_LPFDATA);
		AXSetSyncFlag(vpb, AX_SYNCFLAG_BIQUADDATA);
		AXSetSyncFlag(vpb, AX_SYNCFLAG_VOICEREMOTEON);
		AXSetSyncFlag(vpb, AX_SYNCFLAG_ITD20);
		AXSetSyncFlag(vpb, AX_SYNCFLAG_8000000);
		AXSetSyncFlag(vpb, 0x10000000);
		internal->reserved282_rmtIIRGuessed = 0;
		internal->reserved16C = 0;
		internal->reserved148_voiceRmtOn = 0;
		internal->biquad.on = 0;
		internal->lpf.on = 0;
		internal->playbackState = 0;
		uint32 defaultMixer = AXGetDefaultMixerSelect();
		internal->mixerSelect = defaultMixer;
		vpb->mixerSelect = defaultMixer;
		AXResetVoiceLoopCount(vpb);
		internal->reserved280 = 0;
		internal->src.currentFrac = 0;
		internal->src.historySamples[0] = 0;
		internal->src.historySamples[1] = 0;
		internal->src.historySamples[2] = 0;
		internal->src.historySamples[3] = 0;
		internal->reserved278 = 0;
		internal->reserved27A = 0;
		internal->reserved27C = 0;
		internal->reserved27E = 0;
		internal->srcFilterMode = 0;
		memset(&internal->deviceMixMaskTV, 0, 8);
		memset(&internal->deviceMixMaskDRC, 0, 16);
		memset(&internal->deviceMixMaskRMT, 0, 0x20);
		memset(&internal->reserved1E8, 0, 0x30);
		memset(&internal->reserved218, 0, 0x40);
		memset(&internal->reserved258, 0, 0x20);
	}

	AXVPB* AXVPB_DropVoice(sint32 priority)
	{
		for (sint32 i = 1; i < priority; i++)
		{
			AXVPB* voiceItr = AXVoiceList_GetLeastRecentVoiceByPriority(i);
			if (voiceItr)
			{
				// get last voice in chain
				while (voiceItr->next)
					voiceItr = voiceItr->next.GetPtr();
				cemuLog_logDebug(LogType::Force, "Dropped voice {}", (uint32)voiceItr->index);
				// drop voice
				if (voiceItr->playbackState != 0)
				{
					voiceItr->depop = 1;
				}
				// do drop callback
				if (voiceItr->callback)
				{
					PPCCoreCallback(voiceItr->callback, voiceItr);
				}
				voiceItr->ukn4C_dropReason = 0; // probably drop reason?
				if (voiceItr->callbackEx)
				{
					PPCCoreCallback(voiceItr->callbackEx, voiceItr, voiceItr->userParam, voiceItr->ukn4C_dropReason);
				}
				// move voice to new stack
				AXVoiceList_RemoveVoice(voiceItr);
				AXVoiceList_AddVoice(voiceItr, priority);
				return voiceItr;
			}
		}
		return nullptr;
	}

	AXVPB* AXAcquireVoiceEx(uint32 priority, MPTR callbackEx, MPTR userParam)
	{
		cemu_assert(priority != AX_PRIORITY_FREE && priority < AX_PRIORITY_MAX);
		AXVoiceList_Lock();
		AXVPB* vpb = AXVoiceList_GetFreeVoice();
		if (vpb != nullptr)
		{
			AXVoiceList_AddVoice(vpb, priority);
		}
		else
		{
			// no free voice available, try to drop a voice with lower priority
			vpb = AXVPB_DropVoice(priority);
			if (!vpb)
			{
				// no voice available
				AXVoiceList_Unlock();
				return nullptr;
			}
		}
		vpb->userParam = userParam;
		vpb->callback = MPTR_NULL;
		vpb->callbackEx = callbackEx;
		AXVPB_SetVoiceDefault(vpb);
		AXVoiceList_Unlock();
		return vpb;
	}

	void AXFreeVoice(AXVPB* vpb)
	{
		cemu_assert(vpb != nullptr);
		AXVoiceList_Lock();
		if (vpb->priority == (uint32be)AX_PRIORITY_FREE)
		{
			cemuLog_log(LogType::Force, "AXFreeVoice() called on free voice");
			AXVoiceList_Unlock();
			return;
		}
		AXVoiceProtection_Release(vpb);
		AXVoiceList_RemoveVoice(vpb);
		if (vpb->playbackState != (uint32be)0)
		{
			vpb->depop = (uint32be)1;
		}
		AXVPB_SetVoiceDefault(vpb);
		vpb->callback = MPTR_NULL;
		vpb->callbackEx = MPTR_NULL;
		AXVoiceList_AddFreeVoice(vpb);
		AXVoiceList_Unlock();
	}

    void __AXVPBResetVoices()
    {
        __AXVPBInternalVoiceArray = _buffer__AXVPBInternalVoiceArray.GetPtr();
        __AXVPBInternalVoiceShadowCopyArrayPtr = _buffer__AXVPBInternalVoiceShadowCopyArray.GetPtr();
        __AXVPBArrayPtr = _buffer__AXVPBArray.GetPtr();
        __AXVPBItdArrayPtr = _buffer__AXVPBItdArray.GetPtr();

        memset(__AXVPBInternalVoiceShadowCopyArrayPtr, 0, sizeof(AXVPBInternal_t)*AX_MAX_VOICES);
        memset(__AXVPBInternalVoiceArray, 0, sizeof(AXVPBInternal_t)*AX_MAX_VOICES);
        memset(__AXVPBItdArrayPtr, 0, sizeof(AXVPBItd)*AX_MAX_VOICES);
        memset(__AXVPBArrayPtr, 0, sizeof(AXVPB)*AX_MAX_VOICES);
    }

	void AXVPBInit()
	{
        __AXVPBResetVoices();
		for (sint32 i = 0; i < AX_MAX_VOICES; i++)
		{
			AXVPBItd* itd = __AXVPBItdArrayPtr + i;
			AXVPBInternal_t* internalShadowCopy = __AXVPBInternalVoiceShadowCopyArrayPtr + i;
			AXVPBInternal_t* internal = __AXVPBInternalVoiceArray + i;
			AXVPB* vpb = __AXVPBArrayPtr + i;

			MPTR internalShadowCopyPhys = memory_virtualToPhysical(memory_getVirtualOffsetFromPointer(internalShadowCopy));
			MPTR itdPhys = memory_virtualToPhysical(memory_getVirtualOffsetFromPointer(itd));

			vpb->callbackEx = MPTR_NULL;
			vpb->itd = itd;
			vpb->callback = MPTR_NULL;
			vpb->index = i;
			AXVPB_SetVoiceDefault(vpb);

			if (i == (AX_MAX_VOICES - 1))
			{
				internal->nextAddrHigh = 0;
				internal->nextAddrLow = 0;
				internalShadowCopy->nextAddrHigh = 0;
				internalShadowCopy->nextAddrLow = 0;
			}
			else
			{
				MPTR nextShadowCopyPhys = internalShadowCopyPhys + sizeof(AXVPBInternal_t);
				internalShadowCopy->nextAddrHigh = internal->nextAddrHigh = (nextShadowCopyPhys >> 16);
				internalShadowCopy->nextAddrLow = internal->nextAddrLow = (nextShadowCopyPhys & 0xFFFF);
			}
			internalShadowCopy->index = internal->index = i;
			internalShadowCopy->selfAddrHigh = internal->selfAddrHigh = (internalShadowCopyPhys >> 16);
			internalShadowCopy->selfAddrLow = internal->selfAddrLow = (internalShadowCopyPhys & 0xFFFF);
			internalShadowCopy->itdAddrHigh = internal->itdAddrHigh = (itdPhys >> 16);
			internalShadowCopy->itdAddrLow = internal->itdAddrLow = (itdPhys & 0xFFFF);
			vpb->priority = 1;
			AXVoiceList_AddFreeVoice(vpb);
		}
	}

	void AXVPB_Init()
	{
		AXVoiceList_Reset();
		__AXVPBResetVoices();
		AXVPBInit();
	}

    void AXVBP_Reset()
    {
        AXVoiceList_Reset();
        __AXVPBResetVoices();
    }

	// the voice parameters themselves are ax_vpb.c; a voice past the voice
	// array (or none) is passed over
	static_assert(sizeof(AXVPB) == 0x58 && offsetof(AXVPB, sync) == 0x28 && offsetof(AXVPB, depop) == 0x2C);
	static_assert(offsetof(AXVPB, offsets) == 0x34 && sizeof(AXPBOFFSET_t) == 0x14);
	static_assert(offsetof(AXVPBInternal_t, srcTapFilter) == 0x00A && offsetof(AXVPBInternal_t, voiceType) == 0x00E);
	static_assert(offsetof(AXVPBInternal_t, veVolume) == 0x17A && offsetof(AXVPBInternal_t, internalOffsets) == 0x17E);
	static_assert(offsetof(AXVPBInternal_t, adpcmData) == 0x190 && offsetof(AXVPBInternal_t, src) == 0x1B8);
	static_assert(offsetof(AXVPBInternal_t, adpcmLoop) == 0x1C6 && offsetof(AXVPBInternal_t, lpf) == 0x1CC);
	static_assert(offsetof(AXVPBInternal_t, biquad) == 0x1D4 && sizeof(AXPBADPCM_t) == 0x28);
	static_assert(sizeof(AXPBSRC_t) == 14 && sizeof(AXPBLPF_t) == 8 && sizeof(AXPBBIQUAD_t) == 0x14);
	static_assert(AXV_VOICES == AX_MAX_VOICES);

	static AXVPBInternal_t* AXVoice_Internal(const AXVPB* vpb)
	{
		if (vpb == nullptr)
			return nullptr;
		uint32 index = vpb->index;
		if (index >= AX_MAX_VOICES)
			return nullptr;
		return __AXVPBInternalVoiceArray + index;
	}

#define AXV_VOICE(ret) \
		AXVPBInternal_t* internal = AXVoice_Internal(vpb); \
		if (internal == nullptr) \
			return ret; \
		uint8* v = (uint8*)vpb; \
		uint8* in = (uint8*)internal

	sint32 AXIsValidDevice(sint32 device, sint32 deviceIndex)
	{
		return axv_valid_device(device, deviceIndex);
	}

	sint32 AXSetVoiceDeviceMix(AXVPB* vpb, sint32 device, sint32 deviceIndex, AXCHMIX_DEPR* mix)
	{
		if (AXVoice_Internal(vpb) == nullptr)
			return -4;
		if (mix == nullptr)
			return -3;
		AXV_VOICE(-4);
		sint32 r = axv_device_mix(v, in, device, deviceIndex, (const uint8*)mix);
		if (r == 0)
			AXVoiceProtection_Acquire(vpb);
		return r;
	}

	void AXSetVoiceState(AXVPB* vpb, sint32 voiceState)
	{
		AXV_VOICE();
		if (axv_state(v, in, voiceState))
			AXVoiceProtection_Acquire(vpb);
	}

	sint32 AXIsVoiceRunning(AXVPB* vpb)
	{
		AXV_VOICE(0);
		(void)v;
		return axv_running(in);
	}

	void AXSetVoiceType(AXVPB* vpb, uint16 voiceType)
	{
		AXV_VOICE();
		axv_type(v, in, voiceType);
		AXVoiceProtection_Acquire(vpb);
	}

	void AXSetVoiceAdpcm(AXVPB* vpb, AXPBADPCM_t* adpcm)
	{
		AXV_VOICE();
		if (adpcm == nullptr)
			return;
		axv_adpcm(v, in, (const uint8*)adpcm);
		AXVoiceProtection_Acquire(vpb);
	}

	void AXSetVoiceAdpcmLoop(AXVPB* vpb, AXPBADPCMLOOP_t* adpcmLoop)
	{
		AXV_VOICE();
		if (adpcmLoop == nullptr)
			return;
		axv_adpcm_loop(v, in, (const uint8*)adpcmLoop);
		AXVoiceProtection_Acquire(vpb);
	}

	void AXSetVoiceSrc(AXVPB* vpb, AXPBSRC_t* src)
	{
		AXV_VOICE();
		if (src == nullptr)
			return;
		axv_src(v, in, (const uint8*)src);
		AXVoiceProtection_Acquire(vpb);
	}

	void AXSetVoiceSrcType(AXVPB* vpb, uint32 srcType)
	{
		AXV_VOICE();
		if (axv_src_type(v, in, srcType))
			cemuLog_log(LogType::Force, "AXSetVoiceSrcType(): Unsupported src type {}", srcType);
		AXVoiceProtection_Acquire(vpb);
	}

	sint32 AXSetVoiceSrcRatio(AXVPB* vpb, float ratio)
	{
		AXV_VOICE(0);
		if (axv_src_ratio(v, in, ratio))
			AXVoiceProtection_Acquire(vpb);
		return 0;
	}

	void AXSetVoiceVe(AXVPB* vpb, AXPBVE* ve)
	{
		AXV_VOICE();
		if (ve == nullptr)
			return;
		axv_ve(v, in, (const uint8*)ve);
		AXVoiceProtection_Acquire(vpb);
	}

	void AXComputeLpfCoefs(uint32 freq, uint16be* a0, uint16be* b0)
	{
		// todo - verify algorithm
		float t1 = cos((float)freq / 32000.0f * 6.2831855f);
		float t2 = 2.0f - t1;
		t1 = (float)sqrt(t2 * t2 - 1.0f);
		t1 = t1 - t2;
		t1 = t1 * 32768.0f;
		t1 = -t1;
		uint32 r = (uint16)t1;
		*a0 = 0x7FFF - r;
		*b0 = r;
	}

	void AXSetVoiceLpf(AXVPB* vpb, AXPBLPF_t* lpf)
	{
		AXV_VOICE();
		if (lpf == nullptr)
			return;
		axv_lpf(v, in, (const uint8*)lpf);
		AXVoiceProtection_Acquire(vpb);
	}

	void AXSetVoiceLpfCoefs(AXVPB* vpb, uint16 a0, uint16 b0)
	{
		AXV_VOICE();
		axv_lpf_coefs(v, in, a0, b0);
		AXVoiceProtection_Acquire(vpb);
	}

	void AXSetVoiceBiquad(AXVPB* vpb, AXPBBIQUAD_t* biquad)
	{
		AXV_VOICE();
		if (biquad == nullptr)
			return;
		axv_biquad(v, in, (const uint8*)biquad);
		AXVoiceProtection_Acquire(vpb);
	}

	void AXSetVoiceBiquadCoefs(AXVPB* vpb, uint16 b0, uint16 b1, uint16 b2, uint16 a1, uint16 a2)
	{
		AXV_VOICE();
		axv_biquad_coefs(v, in, b0, b1, b2, a1, a2);
		AXVoiceProtection_Acquire(vpb);
	}

	void AXSetVoiceOffsets(AXVPB* vpb, AXPBOFFSET_t* pbOffset)
	{
		AXV_VOICE();
		if (pbOffset == nullptr)
			return;
		cemuLog_log(LogType::SoundAPI, "AXSetVoiceOffsets() -> Format: {0:04x} Current: {1:08x} End: {2:08x} Loop: {3:08x}", _swapEndianU16(pbOffset->format), _swapEndianU32(pbOffset->currentOffset), _swapEndianU32(pbOffset->endOffset), _swapEndianU32(pbOffset->loopOffset));
		MPTR sampleBase = _swapEndianU32(pbOffset->samples);
		if (sampleBase == MPTR_NULL)
		{
			cemuLog_log(LogType::Force, "AXSetVoiceOffsets(): Invalid sample address");
			return;
		}
		if (axv_set_offsets(v, in, (const uint8*)pbOffset, memory_virtualToPhysical(sampleBase)))
			AXVoiceProtection_Acquire(vpb);
	}

	void AXSetVoiceOffsetsEx(AXVPB* vpb, AXPBOFFSET_t* pbOffset, void* sampleBase)
	{
		// used by F1 Racing
		if (vpb == nullptr || pbOffset == nullptr || sampleBase == nullptr)
			return;
		AXPBOFFSET_t tmpOffsets = *pbOffset;
		tmpOffsets.samples = _swapEndianU32(memory_getVirtualOffsetFromPointer(sampleBase));
		AXSetVoiceOffsets(vpb, &tmpOffsets);
	}

	void AXSetVoiceSamplesAddr(AXVPB* vpb, void* sampleBase)
	{
		if (vpb == nullptr)
			return;
		vpb->offsets.samples = _swapEndianU32(memory_getVirtualOffsetFromPointer(sampleBase));
		AXGetVoiceOffsets(vpb, &vpb->offsets);
	}

	void AXGetVoiceOffsets(AXVPB* vpb, AXPBOFFSET_t* pbOffset)
	{
		AXV_VOICE();
		if (pbOffset == nullptr)
			return;
		axv_get_offsets(v, in, (uint8*)pbOffset, memory_virtualToPhysical(_swapEndianU32(vpb->offsets.samples)));
		cemuLog_log(LogType::SoundAPI, "Retrieved voice offsets for voice {:08x} - base {:08x} current {:08x} loopFlag {:04x} loop {:08x} end {:08x}", memory_getVirtualOffsetFromPointer(vpb), _swapEndianU32(pbOffset->samples), _swapEndianU32(pbOffset->currentOffset), _swapEndianU16(pbOffset->loopFlag), _swapEndianU32(pbOffset->loopOffset), _swapEndianU32(pbOffset->endOffset));
	}

	void AXGetVoiceOffsetsEx(AXVPB* vpb, AXPBOFFSET_t* pbOffset, MPTR sampleBase)
	{
		if (AXVoice_Internal(vpb) == nullptr || pbOffset == nullptr || sampleBase == MPTR_NULL)
			return;
		vpb->offsets.samples = _swapEndianU32(sampleBase);
		AXGetVoiceOffsets(vpb, pbOffset);
		memcpy(&vpb->offsets, pbOffset, sizeof(AXPBOFFSET_t));
	}

	static void AXVoice_SetOffset(AXVPB* vpb, int which, uint32 offset)
	{
		AXV_VOICE();
		axv_set_offset(v, in, which, offset, memory_virtualToPhysical(_swapEndianU32(vpb->offsets.samples)));
		AXVoiceProtection_Acquire(vpb);
	}

	void AXSetVoiceCurrentOffset(AXVPB* vpb, uint32 currentOffset)
	{
		AXVoice_SetOffset(vpb, AXV_CURRENT, currentOffset);
	}

	void AXSetVoiceLoopOffset(AXVPB* vpb, uint32 loopOffset)
	{
		AXVoice_SetOffset(vpb, AXV_LOOP, loopOffset);
	}

	void AXSetVoiceEndOffset(AXVPB* vpb, uint32 endOffset)
	{
		AXVoice_SetOffset(vpb, AXV_END, endOffset);
	}

	// the Ex calls take the sample base first, as AXGetVoiceOffsets has the
	// offsets from it
	static void AXVoice_SetOffsetEx(AXVPB* vpb, int which, uint32 offset, MPTR sampleBase)
	{
		if (AXVoice_Internal(vpb) == nullptr || sampleBase == MPTR_NULL)
			return;
		AXPBOFFSET_t pbOffset;
		vpb->offsets.samples = _swapEndianU32(sampleBase);
		AXGetVoiceOffsets(vpb, &pbOffset);
		AXVoice_SetOffset(vpb, which, offset);
	}

	void AXSetVoiceCurrentOffsetEx(AXVPB* vpb, uint32 currentOffset, MPTR sampleBase)
	{
		AXVoice_SetOffsetEx(vpb, AXV_CURRENT, currentOffset, sampleBase);
	}

	void AXSetVoiceLoopOffsetEx(AXVPB* vpb, uint32 loopOffset, MPTR sampleBase)
	{
		AXVoice_SetOffsetEx(vpb, AXV_LOOP, loopOffset, sampleBase);
	}

	void AXSetVoiceEndOffsetEx(AXVPB* vpb, uint32 endOffset, MPTR sampleBase)
	{
		AXVoice_SetOffsetEx(vpb, AXV_END, endOffset, sampleBase);
	}

	uint32 AXGetVoiceCurrentOffsetEx(AXVPB* vpb, MPTR sampleBase)
	{
		if (AXVoice_Internal(vpb) == nullptr || sampleBase == MPTR_NULL)
			return 0;
		AXPBOFFSET_t pbOffset;
		AXGetVoiceOffsetsEx(vpb, &pbOffset, sampleBase);
		return _swapEndianU32(pbOffset.currentOffset);
	}

	void AXSetVoiceLoop(AXVPB* vpb, uint16 loopState)
	{
		AXV_VOICE();
		axv_loop(v, in, loopState);
		AXVoiceProtection_Acquire(vpb);
	}

	void AXResetVoiceLoopCount(AXVPB* vpb)
	{
		if (vpb)
			axv_loop_reset(vpb->index);
	}

	sint32 AXGetVoiceLoopCount(AXVPB* vpb)
	{
		AXV_VOICE(0);
		(void)v;
		return axv_loop_count(in, vpb->index, (uint32)AXGetInputSamplesPerFrame());
	}

#undef AXV_VOICE
}
