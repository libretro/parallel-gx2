#include "Cafe/OS/libs/snd_core/ax.h"
#include "Cafe/OS/libs/snd_core/ax_internal.h"
#include "Cafe/HW/Espresso/PPCState.h"
#include "Cafe/HW/Espresso/PPCCallback.h"
#include "Cafe/OS/libs/coreinit/coreinit_Thread.h"
#include "Cafe/OS/libs/coreinit/coreinit_MessageQueue.h"
#include "Cafe/OS/libs/snd_core/ax_frame.h"

namespace snd_core
{
	sint32 __AXDeviceUpsampleStage[AX_DEV_COUNT]; // AX_UPSAMPLE_STAGE_*

	sint32 AXSetDeviceUpsampleStage(sint32 device, int upsampleStage)
	{
		if (device != AX_DEV_TV && device != AX_DEV_DRC)
			return -1;
		__AXDeviceUpsampleStage[device] = upsampleStage;
		return 0;
	}

	sint32 AXGetDeviceUpsampleStage(sint32 device, uint32be* upsampleStage)
	{
		if (device != AX_DEV_TV && device != AX_DEV_DRC)
			return -1;
		*upsampleStage = __AXDeviceUpsampleStage[device];
		return 0;
	}

	sint32 AXGetInputSamplesPerFrame()
	{
		if (sndGeneric.initParam.rendererFreq == AX_RENDERER_FREQ_48KHZ)
			return AX_SAMPLES_PER_3MS_48KHZ;
		return AX_SAMPLES_PER_3MS_32KHZ;
	}

	sint32 AXGetInputSamplesPerSec()
	{
		sint32 samplesPerFrame = AXGetInputSamplesPerFrame();
		sint32 samplesPerSecond = (samplesPerFrame * 1000) / 3;
		return samplesPerSecond;
	}

	struct AXUpsampler
	{
		sint32 samples[AX_SAMPLES_MAX];
	};

	struct
	{
		AXUpsampler upsamplerArray[6];
		bool useLinearUpsampler; // false -> FIR, true -> linear
	}__AXTVUpsampler;

	struct
	{
		AXUpsampler upsamplerArray[4];
		bool useLinearUpsampler; // false -> FIR, true -> linear
	}__AXDRCUpsampler[2];

	void AXUpsampler_Init(AXUpsampler* upsampler)
	{
		memset(upsampler, 0, sizeof(AXUpsampler));
	}

	struct AXFINALMIXCBPARAM
	{
		/* +0x00 */ MEMPTR<MEMPTR<sint32>> data;
		/* +0x04 */ uint16be numChannelInput;
		/* +0x06 */ uint16be numSamples;
		/* +0x08 */ uint16be numDevices;
		/* +0x0A */ uint16be numChannelOutput;
	};

	static_assert(offsetof(AXFINALMIXCBPARAM, data) == 0x00);
	static_assert(offsetof(AXFINALMIXCBPARAM, numChannelInput) == 0x04);
	static_assert(offsetof(AXFINALMIXCBPARAM, numSamples) == 0x06);
	static_assert(offsetof(AXFINALMIXCBPARAM, numDevices) == 0x08);
	static_assert(offsetof(AXFINALMIXCBPARAM, numChannelOutput) == 0x0A);

	SysAllocator<AXFINALMIXCBPARAM> __AXFinalMixCBStructTV;
	SysAllocator<AXFINALMIXCBPARAM> __AXFinalMixCBStructDRC;
	SysAllocator<AXFINALMIXCBPARAM> __AXFinalMixCBStructRMT;

	SysAllocator<MEMPTR<sint32>, 6> __AXFinalMixCBStructTV_dataPtrArray;
	SysAllocator<MEMPTR<sint32>, 4 * 2> __AXFinalMixCBStructDRC_dataPtrArray;

	sint32 __AXFinalMixOutputChannelCount[AX_DEV_COUNT] = { 0 }; // number of output channels returned by final mix callback

	// callbacks
	MPTR __AXFrameCallback = MPTR_NULL; // set via AXRegisterFrameCallback()
	MPTR __AXAppFrameCallback[AX_APP_FRAME_CALLBACK_MAX];
	MPTR __AXDeviceFinalMixCallback[AX_DEV_COUNT];
	SysAllocator<coreinit::OSMutex, 1> __AXAppFrameCallbackMutex;

	void AXResetCallbacks()
	{
		__AXFrameCallback = MPTR_NULL;
		for (sint32 i = 0; i < AX_APP_FRAME_CALLBACK_MAX; i++)
		{
			__AXAppFrameCallback[i] = MPTR_NULL;
		}
		coreinit::OSInitMutexEx(__AXAppFrameCallbackMutex.GetPtr(), NULL);
		for (sint32 i = 0; i < AX_DEV_COUNT; i++)
			__AXDeviceFinalMixCallback[i] = MPTR_NULL;
	}

	sint32 AXRegisterAppFrameCallback(MPTR funcAddr)
	{
		if (funcAddr == MPTR_NULL)
			return -17;
		OSLockMutex(__AXAppFrameCallbackMutex.GetPtr());
		for (sint32 i = 0; i < AX_APP_FRAME_CALLBACK_MAX; i++)
		{
			if (__AXAppFrameCallback[i] == MPTR_NULL)
			{
				__AXAppFrameCallback[i] = funcAddr;
				OSUnlockMutex(__AXAppFrameCallbackMutex.GetPtr());
				return 0;
			}
		}
		OSUnlockMutex(__AXAppFrameCallbackMutex.GetPtr());
		return -15;
	}

	sint32 AXDeregisterAppFrameCallback(MPTR funcAddr)
	{
		if (funcAddr == MPTR_NULL)
			return -17;
		OSLockMutex(__AXAppFrameCallbackMutex.GetPtr());
		for (sint32 i = 0; i < AX_APP_FRAME_CALLBACK_MAX; i++)
		{
			if (__AXAppFrameCallback[i] == funcAddr)
			{
				__AXAppFrameCallback[i] = MPTR_NULL;
				OSUnlockMutex(__AXAppFrameCallbackMutex.GetPtr());
				return 0;
			}
		}
		OSUnlockMutex(__AXAppFrameCallbackMutex.GetPtr());
		return -16; // not found
	}

	MPTR AXRegisterFrameCallback(MPTR funcAddr)
	{
		MPTR prevCallbackFunc = __AXFrameCallback;
		__AXFrameCallback = funcAddr;
		return prevCallbackFunc;
	}

	sint32 __AXTVUpsamplerSampleHistory[AX_TV_CHANNEL_COUNT] = { 0 };
	sint32 __AXDRC0UpsamplerSampleHistory[AX_DRC_CHANNEL_COUNT] = { 0 };
	sint32 __AXDRC1UpsamplerSampleHistory[AX_DRC_CHANNEL_COUNT] = { 0 };

	void AXIst_Init()
	{
		// todo - double check defaults
		__AXDeviceUpsampleStage[AX_DEV_TV] = AX_UPSAMPLE_STAGE_BEFORE_FINALMIX;
		__AXDeviceUpsampleStage[AX_DEV_DRC] = AX_UPSAMPLE_STAGE_BEFORE_FINALMIX;
		__AXDeviceUpsampleStage[AX_DEV_RMT] = AX_UPSAMPLE_STAGE_BEFORE_FINALMIX;
		for (sint32 i = 0; i < AX_TV_CHANNEL_COUNT; i++)
			AXUpsampler_Init(__AXTVUpsampler.upsamplerArray + i);
		for (sint32 i = 0; i < AX_DRC_CHANNEL_COUNT; i++)
		{
			AXUpsampler_Init(__AXDRCUpsampler[0].upsamplerArray + i);
			AXUpsampler_Init(__AXDRCUpsampler[1].upsamplerArray + i);
		}
		__AXTVUpsampler.useLinearUpsampler = false;
		__AXDRCUpsampler[0].useLinearUpsampler = false;
		__AXDRCUpsampler[1].useLinearUpsampler = false;
		memset(__AXTVUpsamplerSampleHistory, 0, sizeof(__AXTVUpsamplerSampleHistory));
		memset(__AXDRC0UpsamplerSampleHistory, 0, sizeof(__AXDRC0UpsamplerSampleHistory));
		memset(__AXDRC1UpsamplerSampleHistory, 0, sizeof(__AXDRC1UpsamplerSampleHistory));
		AXResetCallbacks();
	}

	void AXOut_ResetFinalMixCBData()
	{
		sint32 inputSamplesPerFrame = AXGetInputSamplesPerFrame();
		// TV
		__AXFinalMixCBStructTV->data = nullptr;
		__AXFinalMixCBStructTV->numChannelInput = 6;
		__AXFinalMixCBStructTV->numChannelOutput = 6;
		__AXFinalMixCBStructTV->numSamples = inputSamplesPerFrame;
		__AXFinalMixCBStructTV->numDevices = 1;
		// DRC
		__AXFinalMixCBStructDRC->data = nullptr;
		__AXFinalMixCBStructDRC->numChannelInput = 4;
		__AXFinalMixCBStructDRC->numChannelOutput = 4;
		__AXFinalMixCBStructDRC->numSamples = inputSamplesPerFrame;
		__AXFinalMixCBStructDRC->numDevices = 2;
		// RMT
		__AXFinalMixCBStructRMT->data = nullptr;
		__AXFinalMixCBStructRMT->numChannelInput = 1;
		__AXFinalMixCBStructRMT->numChannelOutput = 1;
		__AXFinalMixCBStructRMT->numSamples = 18; // verify
		__AXFinalMixCBStructRMT->numDevices = 4;
	}

	sint32 AXGetDeviceFinalMixCallback(sint32 device, uint32be* funcAddrPtr)
	{
		if (device != AX_DEV_TV && device != AX_DEV_DRC)
			return -1;
		*funcAddrPtr = __AXDeviceFinalMixCallback[device];
		return 0;
	}

	sint32 AXRegisterDeviceFinalMixCallback(sint32 device, MPTR funcAddr)
	{
		if (device != AX_DEV_TV && device != AX_DEV_DRC)
			return -1;
		__AXDeviceFinalMixCallback[device] = funcAddr;
		return 0;
	}


	SysAllocator<AXRemixMatrices_t, 12> g_remix_matrices;

	static_assert(sizeof(AXRemixMatrices_t) == 36 && AXF_REMIX_ENTRIES == 12);

	sint32 AXSetDeviceRemixMatrix(sint32 deviceId, uint32 inputChannelCount, uint32 outputChannelCount, const MEMPTR<float32be>& matrix)
	{
		sint32 r = axf_remix_set((uint8*)g_remix_matrices.GetPtr(), deviceId, inputChannelCount, outputChannelCount, matrix.GetMPTR());
		if (r == -7)
			cemuLog_log(LogType::APIErrors, "AXSetDeviceRemixMatrix: {} input channels are too many for device {}", inputChannelCount, deviceId);
		else if (r == -8)
			cemuLog_log(LogType::APIErrors, "AXSetDeviceRemixMatrix: {} output channels are not supported for device {}", outputChannelCount, deviceId);
		else if (r == -1)
			cemuLog_log(LogType::APIErrors, "AXSetDeviceRemixMatrix: Only TV (0) and DRC (1) device are supported");
		return r;
	}

	sint32 AXGetDeviceRemixMatrix(uint32 deviceId, uint32 inputChannelCount, uint32 outputChannelCount, MEMPTR<MEMPTR<float32be>>& matrix)
	{
		uint32 found = 0;
		sint32 r = axf_remix_get((const uint8*)g_remix_matrices.GetPtr(), (sint32)deviceId, inputChannelCount, outputChannelCount, &found);
		if (r == 0 && !matrix.IsNull())
			*matrix = MEMPTR<float32be>(found);
		return r;
	}

	SysAllocator<sint32, AX_SAMPLES_MAX * AX_TV_CHANNEL_COUNT> __AXTVOutputBuffer;
	SysAllocator<sint32, AX_SAMPLES_MAX * AX_DRC_CHANNEL_COUNT * 2> __AXDRCOutputBuffer;

	SysAllocator<sint32, AX_SAMPLES_MAX * AX_TV_CHANNEL_COUNT> __AXTempFinalMixTVBuffer;
	SysAllocator<sint32, AX_SAMPLES_MAX * AX_DRC_CHANNEL_COUNT * 2> __AXTempFinalMixDRCBuffer;

	// 48KHz buffers
	SysAllocator<sint32, AX_SAMPLES_MAX * AX_TV_CHANNEL_COUNT> __AXTVBuffer48;
	SysAllocator<sint32, AX_SAMPLES_MAX * AX_DRC_CHANNEL_COUNT * 2> __AXDRCBuffer48;

	sint32 AXUpsampleLinear32To48(sint32* inputBuffer, sint32* outputBuffer, sint32* sampleHistory, sint32 sampleCount, bool shiftSamples, sint32 channelCount)
	{
		return axf_upsample((const uint32*)inputBuffer, (uint32*)outputBuffer, sampleHistory, sampleCount, shiftSamples ? 1 : 0, channelCount);
	}

	void AXTransferSamples(sint32* input, sint32* output, sint32 count, bool shiftSamples)
	{
		axf_transfer((const uint32*)input, (uint32*)output, count, shiftSamples ? 1 : 0);
	}

	void AXIst_ProcessFinalMixCallback()
	{
		bool forceLinearUpsampler = true;
		bool isRenderer48 = sndGeneric.initParam.rendererFreq == AX_RENDERER_FREQ_48KHZ;
		sint32 inputSampleCount = AXGetInputSamplesPerFrame();
		// TV
		if (isRenderer48 || __AXDeviceUpsampleStage[AX_DEV_TV] != AX_UPSAMPLE_STAGE_BEFORE_FINALMIX)
		{
			// only copy, >> 8
			AXTransferSamples(__AXTVOutputBuffer.GetPtr(), __AXTempFinalMixTVBuffer.GetPtr(), inputSampleCount * AX_TV_CHANNEL_COUNT, true);
			for (sint32 c = 0; c < AX_TV_CHANNEL_COUNT; c++)
			{
				__AXFinalMixCBStructTV_dataPtrArray[c] = __AXTempFinalMixTVBuffer.GetPtr() + c * inputSampleCount;
			}
			__AXFinalMixCBStructTV->numSamples = (uint16)inputSampleCount;
			__AXFinalMixCBStructTV->data = __AXFinalMixCBStructTV_dataPtrArray.GetPtr();
		}
		else
		{
			// upsample
			sint32 upsampledSampleCount;
			if (__AXTVUpsampler.useLinearUpsampler || forceLinearUpsampler)
			{
				upsampledSampleCount = AXUpsampleLinear32To48(__AXTVOutputBuffer, __AXTVBuffer48.GetPtr(), __AXTVUpsamplerSampleHistory, inputSampleCount, true, AX_TV_CHANNEL_COUNT);
			}
			else
			{
				cemu_assert(false); // todo
			}
			for (sint32 c = 0; c < AX_TV_CHANNEL_COUNT; c++)
			{
				__AXFinalMixCBStructTV_dataPtrArray[c] = __AXTVBuffer48.GetPtr() + c * upsampledSampleCount;
			}
			__AXFinalMixCBStructTV->numSamples = (uint16)upsampledSampleCount;
			__AXFinalMixCBStructTV->data = __AXFinalMixCBStructTV_dataPtrArray.GetPtr();
		}
		// DRC
		if (isRenderer48 || __AXDeviceUpsampleStage[AX_DEV_DRC] != AX_UPSAMPLE_STAGE_BEFORE_FINALMIX)
		{
			// only copy, >> 8
			AXTransferSamples(__AXDRCOutputBuffer.GetPtr(), __AXTempFinalMixDRCBuffer.GetPtr(), inputSampleCount * AX_DRC_CHANNEL_COUNT * 2, true);
			for (sint32 c = 0; c < AX_DRC_CHANNEL_COUNT*2; c++)
			{
				__AXFinalMixCBStructDRC_dataPtrArray[c] = __AXTempFinalMixDRCBuffer.GetPtr() + c * inputSampleCount;
			}
			__AXFinalMixCBStructDRC->numSamples = (uint16)inputSampleCount;
			__AXFinalMixCBStructDRC->data = __AXFinalMixCBStructDRC_dataPtrArray.GetPtr();
		}
		else
		{
			// upsample
			sint32 upsampledSampleCount;
			// DRC0
			if (__AXDRCUpsampler[0].useLinearUpsampler || forceLinearUpsampler)
				upsampledSampleCount = AXUpsampleLinear32To48(__AXDRCOutputBuffer, __AXDRCBuffer48.GetPtr(), __AXDRC0UpsamplerSampleHistory, inputSampleCount, true, AX_DRC_CHANNEL_COUNT);
			else
			{
				cemu_assert(false); // todo
			}
			// DRC1
			if (__AXDRCUpsampler[1].useLinearUpsampler || forceLinearUpsampler)
				upsampledSampleCount = AXUpsampleLinear32To48(__AXDRCOutputBuffer + inputSampleCount * AX_DRC_CHANNEL_COUNT, __AXDRCBuffer48.GetPtr() + upsampledSampleCount * AX_DRC_CHANNEL_COUNT, __AXDRC1UpsamplerSampleHistory, inputSampleCount, true, AX_DRC_CHANNEL_COUNT);
			else
			{
				cemu_assert(false); // todo
			}
			for (sint32 c = 0; c < AX_DRC_CHANNEL_COUNT * 2; c++)
				__AXFinalMixCBStructDRC_dataPtrArray[c] = __AXDRCBuffer48.GetPtr() + c * upsampledSampleCount;
			__AXFinalMixCBStructDRC->numSamples = (uint16)upsampledSampleCount;
			__AXFinalMixCBStructDRC->data = __AXFinalMixCBStructDRC_dataPtrArray.GetPtr();
		}
		

		// do callbacks
		__AXFinalMixOutputChannelCount[0] = AX_TV_CHANNEL_COUNT;
		__AXFinalMixOutputChannelCount[1] = AX_DRC_CHANNEL_COUNT;
		__AXFinalMixOutputChannelCount[2] = AX_RMT_CHANNEL_COUNT;
		for (sint32 i = 0; i < AX_DEV_COUNT; i++)
		{
			if (__AXDeviceFinalMixCallback[i] == MPTR_NULL)
				continue;
			MEMPTR<AXFINALMIXCBPARAM> cbStruct;
			if (i == AX_DEV_TV)
				cbStruct = &__AXFinalMixCBStructTV;
			else if (i == AX_DEV_DRC)
				cbStruct = &__AXFinalMixCBStructDRC;
			else if (i == AX_DEV_RMT)
				cbStruct = &__AXFinalMixCBStructRMT;

			if (i == 2 && __AXDeviceFinalMixCallback[i])
			{
				cemu_assert_debug(false); // RMT callbacks need testing
			}

			PPCCoreCallback(__AXDeviceFinalMixCallback[i], cbStruct);
			__AXFinalMixOutputChannelCount[i] = (sint32)cbStruct->numChannelOutput;
		}

		// handle upsampling
		if (isRenderer48)
		{
			// copy TV
			AXTransferSamples(__AXTempFinalMixTVBuffer.GetPtr(), __AXTVBuffer48.GetPtr(), AX_SAMPLES_PER_3MS_48KHZ*AX_TV_CHANNEL_COUNT, false);
			// copy DRC 0
			AXTransferSamples(__AXTempFinalMixDRCBuffer.GetPtr(), __AXDRCBuffer48.GetPtr(), AX_SAMPLES_PER_3MS_48KHZ*AX_DRC_CHANNEL_COUNT, false);
		}
		else
		{
			if (__AXDeviceUpsampleStage[AX_DEV_TV] == AX_UPSAMPLE_STAGE_BEFORE_FINALMIX)
			{
				// final mix is 48KHz
				// no need to copy since samples are already in right buffer
			}
			else
			{
				// final mix is 32KHz -> upsample
				// TV
				sint32 upsampledSampleCount;
				if (__AXTVUpsampler.useLinearUpsampler || forceLinearUpsampler)
				{
					upsampledSampleCount = AXUpsampleLinear32To48(__AXTempFinalMixTVBuffer.GetPtr(), __AXTVBuffer48.GetPtr(), __AXTVUpsamplerSampleHistory, inputSampleCount, false, AX_TV_CHANNEL_COUNT);
				}
				else
				{
					cemu_assert(false);
				}
				// DRC0
				if (__AXDRCUpsampler[0].useLinearUpsampler || forceLinearUpsampler)
				{
					AXUpsampleLinear32To48(__AXTempFinalMixDRCBuffer.GetPtr(), __AXDRCBuffer48.GetPtr(), __AXDRC0UpsamplerSampleHistory, inputSampleCount, false, AX_DRC_CHANNEL_COUNT);
				}
				else
				{
					cemu_assert(false);
				}
			}
		}
	}

	void AXIst_SyncSingleVPB(AXVPB* vpb)
	{
		uint32 index = vpb->index;
		if (index >= AX_MAX_VOICES)
			return;
		AXVPBInternal_t* internalVPB = __AXVPBInternalVoiceArray + index;
		AXVPBInternal_t* internalShadowCopy = __AXVPBInternalVoiceShadowCopyArrayPtr + index;
		// the shadow copies link to each other as the voices do
		AXVPBInternal_t* next = internalVPB->nextToProcess.GetPtr();
		if (next != nullptr && (uint32)next->index < AX_MAX_VOICES)
			internalShadowCopy->nextToProcess = __AXVPBInternalVoiceShadowCopyArrayPtr + (sint32)next->index;
		else
			internalShadowCopy->nextToProcess = nullptr;
		axf_sync_voice((uint8*)vpb, (uint8*)internalVPB, (uint8*)internalShadowCopy, AXVoiceProtection_IsProtectedByAnyThread(vpb) ? 1 : 0);
	}

	void AXIst_SyncVPB(AXVPBInternal_t** lastProcessedDSPShadowCopy, AXVPBInternal_t** lastProcessedPPCShadowCopy)
	{
		AXVoiceList_Lock();

		AXVPBInternal_t* previousInternalDSP = nullptr;
		AXVPBInternal_t* previousInternalPPC = nullptr;
		for (sint32 priority = AX_PRIORITY_MAX - 1; priority >= AX_PRIORITY_LOWEST; priority--)
		{
			auto& voiceArray = AXVoiceList_GetListByPriority(priority);
			for(auto vpb : voiceArray)
			{
				sint32 index = vpb->index;
				sint32 depop = vpb->depop;
				AXVPBInternal_t* internalVPB = __AXVPBInternalVoiceArray + index;
				AXVPBInternal_t* internalShadowCopy = __AXVPBInternalVoiceShadowCopyArrayPtr + index;
				internalVPB->mixerSelect = vpb->mixerSelect;
				AXVPB* nextVpb = vpb->next.GetPtr();
				if (depop)
				{
					AXMix_DepopVoice(internalShadowCopy);
					vpb->depop = 0;
				}
				if (internalVPB->playbackState != _swapEndianU16(1) && vpb->sync == 0)
				{
					internalVPB->ukn2A2 = 2;
					internalShadowCopy->ukn2A2 = 2;
					internalVPB->nextAddrHigh = 0;
					internalVPB->nextAddrLow = 0;
				}
				else
				{
					internalVPB->ukn2A2 = 1;
					if (previousInternalPPC)
					{
						internalVPB->nextAddrHigh = previousInternalPPC->selfAddrHigh;
						internalVPB->nextAddrLow = previousInternalPPC->selfAddrLow;
						internalVPB->nextToProcess = previousInternalPPC;
						previousInternalPPC = internalVPB;
					}
					else
					{
						internalVPB->nextAddrHigh = 0;
						internalVPB->nextAddrLow = 0;
						internalVPB->nextToProcess = nullptr;
						previousInternalPPC = internalVPB;
					}
					AXIst_SyncSingleVPB(vpb);
					if (!AXVoiceProtection_IsProtectedByAnyThread(vpb))
					{
						vpb->depop = 0;
						vpb->sync = 0;
					}
				}
			}
		}
		// depop and reset voices which just stopped playing
		auto& freeVoicesArray = AXVoiceList_GetFreeVoices();
		for(auto vpb : freeVoicesArray)
		{
			AXVPBInternal_t* internalVPB = __AXVPBInternalVoiceArray + (sint32)vpb->index;
			AXVPBInternal_t* internalShadowCopy = __AXVPBInternalVoiceShadowCopyArrayPtr + (sint32)vpb->index;
			if (vpb->depop != (uint32be)0)
			{
				AXMix_DepopVoice(internalShadowCopy);
				vpb->depop = 0;
			}
			vpb->playbackState = 0;
			internalVPB->ukn2A2 = 2;
			internalShadowCopy->ukn2A2 = 2;
			internalVPB->playbackState = 0;
			internalShadowCopy->playbackState = 0;
		}
		// return last processed DSP/PPC voice internal shadow copy
		if (lastProcessedDSPShadowCopy)
		{
			if (previousInternalDSP)
			{
				AXVPBInternal_t* internalShadowCopy = __AXVPBInternalVoiceShadowCopyArrayPtr + (sint32)previousInternalDSP->index;
				*lastProcessedDSPShadowCopy = internalShadowCopy;
			}
			else
				*lastProcessedDSPShadowCopy = nullptr;
		}
		if (lastProcessedPPCShadowCopy)
		{
			if (previousInternalPPC)
			{
				AXVPBInternal_t* internalShadowCopy = __AXVPBInternalVoiceShadowCopyArrayPtr + (sint32)previousInternalPPC->index;
				*lastProcessedPPCShadowCopy = internalShadowCopy;
			}
			else
				*lastProcessedPPCShadowCopy = nullptr;
		}
		AXVoiceList_Unlock();
	}

	void AXIst_HandleFrameCallbacks()
	{
		// frame callback
		if (__AXFrameCallback != MPTR_NULL)
		{
			// execute frame callback (no params)
			PPCCore_executeCallbackInternal(__AXFrameCallback);
		}
		// app frame callback
		for (sint32 i = 0; i < AX_APP_FRAME_CALLBACK_MAX; i++)
		{
			if (__AXAppFrameCallback[i] == MPTR_NULL)
				continue;
			// execute app frame callback (no params)
			PPCCore_executeCallbackInternal(__AXAppFrameCallback[i]);
		}
	}

	void AXIst_HandleDeviceRemix()
	{
		extern sint32 __AXOutTVOutputChannelCount;
		extern sint32 __AXOutDRCOutputChannelCount;
		const uint8* table = (const uint8*)g_remix_matrices.GetPtr();
		uint32 tvMatrix = axf_remix_find(table, AX_DEV_TV, __AXFinalMixCBStructTV->numChannelInput, (uint32)__AXOutTVOutputChannelCount);
		if (tvMatrix != MPTR_NULL)
			axf_remix((uint32*)__AXTVBuffer48.GetPtr(), (const uint32*)memory_getPointerFromVirtualOffset(tvMatrix), __AXFinalMixCBStructTV->numChannelInput, __AXOutTVOutputChannelCount, AX_SAMPLES_PER_3MS_48KHZ);
		uint32 drcMatrix = axf_remix_find(table, AX_DEV_DRC, __AXFinalMixCBStructDRC->numChannelInput, (uint32)__AXOutDRCOutputChannelCount);
		if (drcMatrix != MPTR_NULL)
			axf_remix((uint32*)__AXDRCBuffer48.GetPtr(), (const uint32*)memory_getPointerFromVirtualOffset(drcMatrix), __AXFinalMixCBStructDRC->numChannelInput, __AXOutDRCOutputChannelCount, AX_SAMPLES_PER_3MS_48KHZ);
	}

	std::atomic_bool __AXIstIsProcessingFrame = false;

	SysAllocator<OSThread_t> __AXIstThread;
	SysAllocator<uint8, 0x4000> __AXIstThreadStack;

	SysAllocator<coreinit::OSMessage, 0x10> __AXIstThreadMsgArray;
	SysAllocator<coreinit::OSMessageQueue, 1> __AXIstThreadMsgQueue;

	void AXIst_InitThread()
	{
        __AXIstIsProcessingFrame = false;
		// create ist message queue
		OSInitMessageQueue(__AXIstThreadMsgQueue.GetPtr(), __AXIstThreadMsgArray.GetPtr(), 0x10);
		// create thread
		uint8 istThreadAttr = 0;
		coreinit::__OSCreateThreadType(__AXIstThread.GetPtr(), PPCInterpreter_makeCallableExportDepr(AXIst_ThreadEntry), 0, &__AXIstThreadMsgQueue, __AXIstThreadStack.GetPtr() + 0x4000, 0x4000, 14, istThreadAttr, OSThread_t::THREAD_TYPE::TYPE_DRIVER);
		coreinit::OSResumeThread(__AXIstThread.GetPtr());
	}

	OSThread_t* AXIst_GetThread()
	{
		return __AXIstThread.GetPtr();
	}

	void AXIst_GenerateFrame()
	{
		// generate one frame (3MS) of audio
		__AXIstIsProcessingFrame.store(true);

		memset(__AXTVOutputBuffer.GetPtr(), 0, AX_SAMPLES_PER_3MS_48KHZ * AX_TV_CHANNEL_COUNT * sizeof(sint32));
		memset(__AXDRCOutputBuffer.GetPtr(), 0, AX_SAMPLES_PER_3MS_48KHZ * AX_DRC_CHANNEL_COUNT * sizeof(sint32));

		AXVPBInternal_t* internalShadowCopyDSPHead = nullptr;
		AXVPBInternal_t* internalShadowCopyPPCHead = nullptr;

		AXIst_SyncVPB(&internalShadowCopyDSPHead, &internalShadowCopyPPCHead);

		if (internalShadowCopyDSPHead)
			assert_dbg();

		AXMix_process(internalShadowCopyPPCHead);

		AXOut_ResetFinalMixCBData();
		AXIst_ProcessFinalMixCallback();
		AXIst_HandleDeviceRemix();

		// todo - additional phases. See unimplemented API:
		// AXSetDRCVSMode
		// AXSetDeviceCompressor
		// AXRegisterPostFinalMixCallback

		AXOut_SubmitTVFrame(0);
		AXOut_SubmitDRCFrame(0);

		__AXIstIsProcessingFrame.store(false);
	}

	void AXIst_ThreadEntry(PPCInterpreter_t* hCPU)
	{
		while (true)
		{
			StackAllocator<coreinit::OSMessage, 1> msg;
			OSReceiveMessage(__AXIstThreadMsgQueue.GetPtr(), msg.GetPointer(), OS_MESSAGE_BLOCK);
			if (msg.GetPointer()->message == 2)
			{
				cemuLog_logDebug(LogType::Force, "Shut down of AX thread requested");
				coreinit::OSExitThread(0);
				break;
			}
			else if (msg.GetPointer()->message != 1)
				assert_dbg();
			AXIst_GenerateFrame();
			numProcessedFrames++;
		}
	}

	SysAllocator<coreinit::OSMessage> _queueFrameMsg;

	void AXIst_QueueFrame()
	{
		coreinit::OSMessage* msg = _queueFrameMsg.GetPtr();
		msg->message = 1;
		msg->data0 = 0;
		msg->data1 = 0;
		msg->data2 = 0;
		OSSendMessage(__AXIstThreadMsgQueue.GetPtr(), msg, 0);
	}

	void AXIst_StopThread()
	{
		cemu_assert_debug(coreinit::OSIsThreadTerminated(AXIst_GetThread()) == false);
		// request thread stop
		coreinit::OSMessage* msg = _queueFrameMsg.GetPtr();
		msg->message = 2;
		msg->data0 = 0;
		msg->data1 = 0;
		msg->data2 = 0;
		OSSendMessage(__AXIstThreadMsgQueue.GetPtr(), msg, 0);
		while (coreinit::OSIsThreadTerminated(AXIst_GetThread()) == false)
			PPCCore_switchToScheduler();
	}

	bool AXIst_IsFrameBeingProcessed()
	{
		return __AXIstIsProcessingFrame.load();
	}
}
