#include "Cafe/OS/libs/snd_core/ax.h"
#include "Cafe/OS/libs/snd_core/ax_internal.h"
#include "Cafe/HW/MMU/MMU.h"
#include "config/ActiveSettings.h"
#include "Cafe/OS/libs/snd_core/ax_dsp.h"

void mic_updateOnAXFrame();

namespace snd_core
{
	uint32 __AXDefaultMixerSelect = AX_MIXER_SELECT_BOTH;
	uint16 __AXTVAuxReturnVolume[AX_AUX_BUS_COUNT];

	void AXSetDefaultMixerSelect(uint32 mixerSelect)
	{
		__AXDefaultMixerSelect = mixerSelect;
	}

	uint32 AXGetDefaultMixerSelect()
	{
		return __AXDefaultMixerSelect;
	}

	void AXMix_Init()
	{
		AXSetDefaultMixerSelect(AX_MIXER_SELECT_PPC);
	}

	void AXMix_DepopVoice(AXVPBInternal_t* internalShadowCopy)
	{
		// todo
	}

	// the voices' decoding, envelope, filters and bus mixing are ax_dsp.c
	static_assert(offsetof(AXVPBInternal_t, srcFilterMode) == 0x008);
	static_assert(offsetof(AXVPBInternal_t, deviceMixMaskTV) == 0x010);
	static_assert(offsetof(AXVPBInternal_t, deviceMixMaskDRC) == 0x018);
	static_assert(offsetof(AXVPBInternal_t, deviceMixTV) == 0x028);
	static_assert(offsetof(AXVPBInternal_t, deviceMixDRC) == 0x088);
	static_assert(offsetof(AXVPBInternal_t, playbackState) == 0x16A);
	static_assert(offsetof(AXVPBInternal_t, veVolume) == 0x17A);
	static_assert(offsetof(AXVPBInternal_t, internalOffsets) == 0x17E);
	static_assert(offsetof(AXVPBInternal_t, adpcmData) == 0x190);
	static_assert(offsetof(AXVPBInternal_t, src) == 0x1B8);
	static_assert(offsetof(AXVPBInternal_t, adpcmLoop) == 0x1C6);
	static_assert(offsetof(AXVPBInternal_t, lpf) == 0x1CC);
	static_assert(offsetof(AXVPBInternal_t, biquad) == 0x1D4);
	static_assert(offsetof(AXVPBInternal_t, reserved1E8) == 0x1E8);
	static_assert(offsetof(AXVPB, offsets) == 0x34);
	static_assert(offsetof(AXPBOFFSET_t, samples) == 0x10);
	static_assert(AXD_SAMPLES_MAX == AX_SAMPLES_MAX && AXD_BUSES == AX_BUS_COUNT);
	static_assert(AXD_TV_CHANNELS == AX_TV_CHANNEL_COUNT && AXD_DRC_CHANNELS == AX_DRC_CHANNEL_COUNT);

	float __AXMixBufferTV[AX_SAMPLES_MAX * AX_TV_CHANNEL_COUNT * AX_BUS_COUNT];
	float __AXMixBufferDRC[2 * AX_SAMPLES_MAX * AX_DRC_CHANNEL_COUNT * AX_BUS_COUNT];

	void AXMix_ProcessVoices(AXVPBInternal_t* firstVoice)
	{
		if (firstVoice == nullptr)
			return;
		sint32 sampleCount = (sint32)AXGetInputSamplesPerFrame();
		AXVPBInternal_t* internalVoice = firstVoice;
		cemu_assert_debug(sndGeneric.initParam.frameLength == 0);
		float tmpSampleBuffer[AX_SAMPLES_MAX];
		while (internalVoice)
		{
			const AXVPB* vpb = __AXVPBArrayPtr + (sint32)internalVoice->index;
			if (axd_voice((uint8*)internalVoice, (const uint8*)vpb, memory_base, tmpSampleBuffer, sampleCount,
				sndGeneric.isSoundCore2 ? 1 : 0, __AXMixBufferTV, __AXMixBufferDRC))
				cemuLog_log(LogType::Force, "Too many ADPCM samples to decode. ratio = {:08x}", internalVoice->src.GetSrcRatio32());
			internalVoice = internalVoice->nextToProcess.GetPtr();
		}
	}

	uint16 __AXMasterVolume = 0x8000;
	uint16 __AXDRCMasterVolume = 0x8000;

	// mix into __AXTVOutputBuffer
	void AXMix_mergeTVBuses()
	{
		size_t sampleCount = AXGetInputSamplesPerFrame();

		// debug - Erase main bus and only output AUX
		if (ActiveSettings::AudioOutputOnlyAux())
		{
			memset(__AXMixBufferTV, 0, sizeof(float) * sampleCount * 6);
		}
		// Mix aux into TV main bus
		for (sint32 auxBus = 0; auxBus < AX_AUX_BUS_COUNT; auxBus++)
		{
			sint32be* auxOutput = AXAux_GetOutputBuffer(AX_DEV_TV, 0, auxBus);
			if (auxOutput == nullptr)
				continue;
			// AUX return from output buffer
			axd_aux_mix((const uint32*)auxOutput, __AXMixBufferTV, (sint32)(sampleCount * AX_TV_CHANNEL_COUNT), __AXTVAuxReturnVolume[auxBus]);
		}
		// mix TV main bus into output
		float* input = __AXMixBufferTV;
		uint16 masterVolume = __AXMasterVolume;
		sint32* output = __AXTVOutputBuffer.GetPtr();
		cemu_assert_debug(masterVolume == 0x8000); // todo -> Calculate delta between old master volume and new volume
		sint16 delta = 0;
		for (uint16 c = 0; c < AX_TV_CHANNEL_COUNT; c++)
		{
			axd_merge_bus(input, (uint32*)output, (sint32)sampleCount, &masterVolume, delta);
			output += sampleCount;
			input += sampleCount;
		}
	}

	// mix into __AXDRCOutputBuffer
	void AXMix_mergeDRC0Buses()
	{
		sint32* output = __AXDRCOutputBuffer.GetPtr();
		uint16 masterVolume = __AXDRCMasterVolume;		
		size_t sampleCount = AXGetInputSamplesPerFrame();

		// todo - drc0 AUX

		// mix DRC0 main bus into output
		float* input = __AXMixBufferDRC;
		cemu_assert_debug(masterVolume == 0x8000); // todo -> Calculate delta between old master volume and new volume
		sint16 delta = 0;
		for (uint16 c = 0; c < AX_DRC_CHANNEL_COUNT; c++)
		{
			axd_merge_bus(input, (uint32*)output, (sint32)sampleCount, &masterVolume, delta);
			output += sampleCount;
			input += sampleCount;
		}
	}

	void AXMix_process(AXVPBInternal_t* internalShadowCopyHead)
	{
		memset(__AXMixBufferTV, 0, sizeof(__AXMixBufferTV));
		memset(__AXMixBufferDRC, 0, sizeof(__AXMixBufferDRC));

		AXMix_ProcessVoices(internalShadowCopyHead);
		AXAux_Process(); // apply AUX effects to previous frame
		AXIst_HandleFrameCallbacks();

		size_t sampleCount = AXGetInputSamplesPerFrame();
		// TV aux store
		for (sint32 auxBus = 0; auxBus < AX_AUX_BUS_COUNT; auxBus++)
		{
			sint32be* auxInput = AXAux_GetInputBuffer(AX_DEV_TV, 0, auxBus);
			if (auxInput == nullptr)
				continue;
			float* tvInput = __AXMixBufferTV + (1 + auxBus) * (sampleCount * AX_TV_CHANNEL_COUNT);
			axd_aux_store(tvInput, (uint32*)auxInput, (sint32)(sampleCount * AX_TV_CHANNEL_COUNT));
		}

		// DRC aux store
		// todo

		// merge main and aux buses
		AXMix_mergeTVBuses();
		AXMix_mergeDRC0Buses();

		AXAux_incrementBufferIndex();
		// update microphone
		mic_updateOnAXFrame();
	}

}
