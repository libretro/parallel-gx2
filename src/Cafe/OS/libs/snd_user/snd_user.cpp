#include "Cafe/OS/common/OSCommon.h"
#include "Cafe/OS/libs/snd_user/snd_user.h"
#include "Cafe/OS/libs/snd_core/ax.h"
#include "Cafe/OS/libs/coreinit/coreinit_MEM.h"
#include "Cafe/HW/Espresso/PPCCallback.h"
#include "Cafe/OS/RPL/rpl.h"
#include "Cafe/OS/libs/snd_user/snd_mix.h"

using namespace snd_core;

namespace snd_user
{
	struct MixControl
	{
		sint16be aux[AX_AUX_BUS_COUNT];
		sint16be pan;
		sint16be span;
		sint16be fader;
		sint16be lfe;
	};
	static_assert(sizeof(MixControl) == 0xE, "sizeof(MixControl)");
	static_assert((uint32)MixSoundMode::Surround6CH == MIX_SURROUND6 && MIX_VOICES == AX_MAX_VOICES);
	static_assert(sizeof(AXCHMIX2) == 4 && sizeof(AXPBVE) == 4);

	// the MIX library's channels and what they make are snd_mix.c; this hands
	// it the voices and gives the AX calls what it makes

	// the voice's channel, none for a voice that is null or past the voices
	static mix_channel_t* CheckVoice(AXVPB* voice)
	{
		if (!voice)
		{
			cemuLog_log(LogType::APIErrors, "nullptr voice passed to MIX function");
			return nullptr;
		}
		uint32 index = voice->index;
		if (index >= AX_MAX_VOICES)
		{
			cemuLog_log(LogType::APIErrors, "Voice 0x{:08x} passed to MIX function has invalid index (0x{:08x})", MEMPTR<void>(voice).GetMPTR(), index);
			return nullptr;
		}
		return &mix_state()->channel[index];
	}

	static void MIXUpdateTVMix(mix_channel_t* channel, AXVPB* voice)
	{
		AXCHMIX2 mix[AX_TV_CHANNEL_COUNT][AX_MAX_NUM_BUS];
		if (mix_update_tv(channel, AXGetInputSamplesPerFrame(), (uint8*)&mix[0][0]))
			AXSetVoiceDeviceMix(voice, AX_DEV_TV, 0, (snd_core::AXCHMIX_DEPR*)&mix[0][0]);
	}

	void AXFXInitDefaultHooks();

	void MIXInit()
	{
		cemuLog_log(LogType::SoundAPI, "MIXInit()");
		if (mix_init())
			AXFXInitDefaultHooks();
	}

	void MIXSetSoundMode(MixSoundMode soundMode)
	{
		cemuLog_log(LogType::SoundAPI, "MIXSetSoundMode(0x{:x})", (uint32)soundMode);
		if (mix_set_sound_mode((uint32)soundMode))
			cemuLog_log(LogType::APIErrors, "MIXSetSoundMode() invalid sound mode");
	}

	MixSoundMode MIXGetSoundMode()
	{
		cemuLog_log(LogType::SoundAPI, "MIXGetSoundMode()");
		return (MixSoundMode)mix_state()->tv_sound;
	}

	void MIXSetDeviceSoundMode(uint32 device, MixSoundMode mode)
	{
		cemuLog_log(LogType::SoundAPI, "MIXSetDeviceSoundMode(0x{:x}, {:})", device, (uint32)mode);
		int changed = mix_set_device_sound_mode(device, (uint32)mode);
		if (changed & MIX_SET_INVALID)
			cemuLog_log(LogType::APIErrors, "MIXSetDeviceSoundMode(): Invalid mode");
		if (changed & MIX_SET_NODEV)
			cemuLog_log(LogType::SoundAPI, "ERROR: MIXSetDeviceSoundMode(0x{:x}, 0x{:x}) -> wrong device", device, (uint32)mode);
		if (!(changed & (MIX_SET_TV | MIX_SET_DRC)))
			return;
		mix_state_t* state = mix_state();
		for (sint32 i = 0; i < state->max_voices; ++i)
		{
			mix_channel_t* channel = &state->channel[i];
			if (channel->voice == MPTR_NULL)
				continue;
			AXVPB* voice = MEMPTR<AXVPB>(channel->voice).GetPtr();
			AXVoiceBegin(voice);
			mix_apply_sound_mode(channel, changed);
			AXVoiceEnd(voice);
		}
	}

	void MIXInitChannel(AXVPB* voice, uint32 flags, sint16 input, sint16 aux1, sint16 aux2, sint16 aux3, sint16 pan, sint16 span, sint16 fader)
	{
		cemuLog_log(LogType::SoundAPI, "MIXInitChannel(0x{:x}, 0x{:x}, 0x{:x}, 0x{:x}, 0x{:x}, 0x{:x}, 0x{:x}, 0x{:x}, 0x{:x})", MEMPTR(voice).GetMPTR(), flags, input, aux1, aux2, aux3, pan, span, fader);
		mix_channel_t* channel = CheckVoice(voice);
		if (!channel)
			return;
		AXVoiceBegin(voice);
		mix_init_channel(channel, MEMPTR(voice).GetMPTR(), flags, input, aux1, aux2, aux3, pan, span, fader);
		MIXUpdateTVMix(channel, voice);
		AXVoiceEnd(voice);
	}

	void MIXReleaseChannel(AXVPB* voice)
	{
		mix_channel_t* channel = CheckVoice(voice);
		if (!channel)
			return;
		AXVoiceBegin(voice);
		channel->voice = MPTR_NULL;
		AXVoiceEnd(voice);
	}

	void MIXAssignChannel(AXVPB* voice)
	{
		cemuLog_log(LogType::SoundAPI, "MIXAssignChannel(0x{:x})", MEMPTR(voice).GetMPTR());
		mix_channel_t* channel = CheckVoice(voice);
		if (!channel)
			return;
		AXVoiceBegin(voice);
		mix_assign(channel, MEMPTR(voice).GetMPTR());
		AXVoiceEnd(voice);
	}

	void MIXDRCInitChannel(AXVPB* voice, uint32 flags, uint16 aux, uint16 pan, uint16 fader)
	{
		cemuLog_log(LogType::SoundAPI, "MIXDRCInitChannel(0x{:x}, 0x{:x}, 0x{:x}, 0x{:x}, 0x{:x})", MEMPTR(voice).GetMPTR(), flags, aux, pan, fader);
		mix_channel_t* channel = CheckVoice(voice);
		if (!channel)
			return;
		AXVoiceBegin(voice);
		mix_drc_init(channel, flags, (sint16)aux, (sint16)pan, (sint16)fader);
		AXVoiceEnd(voice);
	}

	void MIXSetInput(AXVPB* voice, uint16 input)
	{
		cemuLog_log(LogType::SoundAPI, "MIXSetInput(0x{:x}, 0x{:x})", MEMPTR(voice).GetMPTR(), input);
		mix_channel_t* channel = CheckVoice(voice);
		if (channel)
			mix_set_input(channel, (sint16)input);
	}

	void MIXUpdateSettings()
	{
		cemuLog_log(LogType::SoundAPI, "MIXUpdateSettings()");
		mix_state_t* state = mix_state();
		if (!state->initialized)
			return;
		sint32 samples = AXGetInputSamplesPerFrame();
		for (sint32 i = 0; i < state->max_voices; ++i)
		{
			mix_channel_t* channel = &state->channel[i];
			if (channel->voice == MPTR_NULL)
				continue;
			AXVPB* voice = MEMPTR<AXVPB>(channel->voice).GetPtr();
			AXVoiceBegin(voice);
			AXPBVE ve;
			if (mix_update_ve(channel, samples, (uint8*)&ve))
				AXSetVoiceVe(voice, &ve);
			MIXUpdateTVMix(channel, voice);
			// the DRC and remotes are not mixed
			AXVoiceEnd(voice);
		}
	}

	void MIXInitDeviceControl(AXVPB* voice, uint32 device, uint32 deviceSubIndex, MixControl* control, uint32 mode)
	{
		// note - lfe is not copied from control
		cemuLog_log(LogType::SoundAPI, "MIXInitDeviceControl(0x{:0x}, 0x{:x}, 0x{:x}, 0x{:x}, 0x{:x} )", MEMPTR(voice).GetMPTR(), device, deviceSubIndex, MEMPTR(control).GetMPTR(), mode);
		mix_channel_t* channel = CheckVoice(voice);
		if (!channel || !control)
			return;
		AXVoiceBegin(voice);
		if (mix_init_device(channel, MEMPTR(voice).GetMPTR(), device, deviceSubIndex, (const uint8*)control, mode) == 1)
			MIXUpdateTVMix(channel, voice);
		AXVoiceEnd(voice);
	}

	void MIXInitInputControl(AXVPB* voice, uint16 input, uint32 mode)
	{
		cemuLog_log(LogType::SoundAPI, "MIXInitInputControl(0x{:x}, 0x{:x}, 0x{:x} )", MEMPTR(voice).GetMPTR(), input, mode);
		mix_channel_t* channel = CheckVoice(voice);
		if (!channel)
			return;
		AXVoiceBegin(voice);
		mix_init_input(channel, input, mode);
		AXVoiceEnd(voice);
	}

	static void MIXSetDeviceParam(AXVPB* vpb, uint32 device, uint32 deviceIndex, int which, uint32 aux, sint16 value)
	{
		mix_channel_t* channel = CheckVoice(vpb);
		if (!channel)
			return;
		AXVoiceBegin(vpb);
		sint32 r = mix_set(channel, device, deviceIndex, which, aux, value);
		if (r == -2)
			cemuLog_log(LogType::APIErrors, "MIXSetDeviceLFE(): Device must be TV");
		else if (r < 0)
			cemuLog_log(LogType::APIErrors, "MIXSetDevice*(): invalid device {} index {} or aux bus {}", device, deviceIndex, aux);
		AXVoiceEnd(vpb);
	}

	void MIXSetDeviceFader(AXVPB* vpb, uint32 device, uint32 deviceIndex, sint16 newFader)
	{
		MIXSetDeviceParam(vpb, device, deviceIndex, MIX_FADER, 0, newFader);
	}

	void MIXSetDevicePan(AXVPB* vpb, uint32 device, uint32 deviceIndex, sint16 newPan)
	{
		MIXSetDeviceParam(vpb, device, deviceIndex, MIX_PAN, 0, newPan);
	}

	void MIXSetDeviceSPan(AXVPB* vpb, uint32 device, uint32 deviceIndex, sint16 newSPan)
	{
		MIXSetDeviceParam(vpb, device, deviceIndex, MIX_SPAN, 0, newSPan);
	}

	void MIXSetDeviceLFE(AXVPB* vpb, uint32 device, uint32 deviceIndex, sint16 newLFE)
	{
		MIXSetDeviceParam(vpb, device, deviceIndex, MIX_LFE, 0, newLFE);
	}

	void MIXSetDeviceAux(AXVPB* vpb, uint32 device, uint32 deviceIndex, uint32 aux, sint16 newAux)
	{
		MIXSetDeviceParam(vpb, device, deviceIndex, MIX_AUX, aux, newAux);
	}

	struct AXPBADPCM
	{
		uint16be table[8][2]; // 0x00
		uint16be gain;
		uint16be predicator;
		uint16be yn1;
		uint16be yn2;
	};

	struct AXPBADPCMLOOP
	{
		uint16be predicator; // 0x00
		uint16be yn1; // 0x02
		uint16be yn2; // 0x04
	};

	struct SPAdpcmEntry
	{
		AXPBADPCM adpcm;
		AXPBADPCMLOOP adpcmLoop;
	};

	struct SPSoundEntry
	{
		uint32be type; // 0x00
		uint32be sampleRate; // 0x04
		uint32be loopAddress; // 0x08
		uint32be loopEndAddress; // 0x0C
		uint32be endOffset; // 0x10
		uint32be currentOffset; // 0x14
		MEMPTR<SPAdpcmEntry> adpcmEntry; // 0x18
	};
	static_assert(sizeof(SPSoundEntry) == 0x1C);

	struct SPSoundTable
	{
		uint32be count;
		SPSoundEntry entries[1];
	};

	void SPInitSoundTable(SPSoundTable* soundTable, uint8* samples, uint32be* endOffsetPtr)
	{
		cemuLog_log(LogType::SoundAPI, "SPInitSoundTable(0x{:x}, 0x{:x}, 0x{:x} )", MEMPTR(soundTable).GetMPTR(), MEMPTR(samples).GetMPTR(), MEMPTR(endOffsetPtr).GetMPTR());
		if (!soundTable)
			return;

		if (!samples)
			return;

		uint32be endOffset = 0;
		for(uint32 i = 0; i < soundTable->count; ++i)
		{
			auto& entryPtr = soundTable->entries[i];
			if(entryPtr.type == 0)
			{
				entryPtr.loopAddress = entryPtr.currentOffset;
				entryPtr.loopEndAddress = 0;
				uint32be tmp = entryPtr.endOffset >> 1;
				if (tmp > endOffset)
					endOffset = tmp;
				/// ???
			}
			else if (entryPtr.type == 1)
			{
				uint32be tmp = entryPtr.endOffset >> 1;
				if (tmp > endOffset)
					endOffset = tmp;
				/// ???
			}
			else if (entryPtr.type == 2)
			{
				entryPtr.loopAddress = entryPtr.currentOffset;
				entryPtr.loopEndAddress = 0;
				uint32be tmp = entryPtr.endOffset << 1;
				if (tmp > endOffset)
					endOffset = tmp;
			}
			else if (entryPtr.type == 3)
			{
				uint32be tmp = entryPtr.endOffset << 1;
				if (tmp > endOffset)
					endOffset = tmp;
			}
			else if (entryPtr.type == 4)
			{
				entryPtr.loopAddress = entryPtr.currentOffset;
				entryPtr.loopEndAddress = 0;

				if (entryPtr.endOffset > endOffset)
					endOffset = entryPtr.endOffset;
			}
			else if (entryPtr.type == 5)
			{
				if (entryPtr.endOffset > endOffset)
					endOffset = entryPtr.endOffset;
			}
		}


		if (endOffsetPtr)
			*endOffsetPtr = endOffset;

	}

	SPSoundEntry* SPGetSoundEntry(SPSoundTable* soundTable, uint32 index)
	{
		cemuLog_log(LogType::SoundAPI, "SPGetSoundEntry(0x{:x}, {})", MEMPTR(soundTable).GetMPTR(), index);
		if (!soundTable)
			return nullptr;

		if (soundTable->count <= index)
			return nullptr;

		return &soundTable->entries[index];
	}

	MEMPTR<void> s_fxAlloc = nullptr;
	MEMPTR<void> s_fxFree = nullptr;

	void _AXDefaultHook_alloc(PPCInterpreter_t* hCPU)
	{
		uint32 size = hCPU->gpr[3];
		MEMPTR<void> mem = coreinit::_weak_MEMAllocFromDefaultHeap(size);
		osLib_returnFromFunction(hCPU, mem.GetMPTR());
	}

	void _AXDefaultHook_free(PPCInterpreter_t* hCPU)
	{
		MEMPTR<void> mem{ hCPU->gpr[3] };
		return coreinit::_weak_MEMFreeToDefaultHeap(mem.GetPtr());
	}

	void AXFXInitDefaultHooks()
	{
		// todo - this should only be applied when the library is loaded? MIXInit() does not affect this?
		if (!s_fxAlloc)
		{
			s_fxAlloc = RPLLoader_MakePPCCallable(_AXDefaultHook_alloc);
			s_fxFree = RPLLoader_MakePPCCallable(_AXDefaultHook_free);
		}
	}

	void AXFXSetHooks(void* allocFunc, void* freeFunc)
	{
		s_fxAlloc = allocFunc;
		s_fxFree = freeFunc;
	}

	void AXFXGetHooks(MEMPTR<void>* allocFuncOut, MEMPTR<void>* freeFuncOut)
	{
		*allocFuncOut = s_fxAlloc;
		*freeFuncOut = s_fxFree;
	}

	void* AXFXInternalAlloc(uint32 size, bool clearToZero)
	{
		if (s_fxAlloc)
		{
			MEMPTR<void> mem{ PPCCoreCallback(s_fxAlloc, size) };
			if (clearToZero)
				memset(mem.GetPtr(), 0, size);
			return mem.GetPtr();
		}
		void* mem = coreinit::_weak_MEMAllocFromDefaultHeapEx(size, 4);
		if (clearToZero)
			memset(mem, 0, size);
		return mem;
	}

	void AXFXInternalFree(void* mem)
	{
		if (s_fxFree)
		{
			PPCCoreCallback(s_fxFree, mem);
			return;
		}
		coreinit::_weak_MEMFreeToDefaultHeap(mem);
	}

	/* AUX callback */

	struct AUXCBSAMPLEDATA
	{
		MEMPTR<sint32be> channelSamples[6];
	};

	bool gUnsupportedSoundEffectWarning = false;
	void PrintUnsupportedSoundEffectWarning()
	{
		if (gUnsupportedSoundEffectWarning)
			return;
		cemuLog_log(LogType::Force, "The currently running title is trying to utilize an unsupported audio effect");
		cemuLog_log(LogType::Force, "To emulate these correctly, place snd_user.rpl and snduser2.rpl from the original Wii U firmware in /cafeLibs/ folder");
		gUnsupportedSoundEffectWarning = true;
	}

	void __UnimplementedFXCallback(AUXCBSAMPLEDATA* auxSamples, size_t sampleCount, bool clearCh0, bool clearCh1, bool clearCh2, bool clearCh3, bool clearCh4, bool clearCh5)
	{
		PrintUnsupportedSoundEffectWarning();
		bool clearChannel[6] = { clearCh0, clearCh1, clearCh2, clearCh3, clearCh4, clearCh5 };

		for (sint32 channel = 0; channel < 6; channel++)
		{
			if(!clearChannel[channel])
				continue;
			sint32be* channelPtr = auxSamples->channelSamples[channel].GetPtr();
			while (sampleCount)
			{
				*channelPtr = 0;
				channelPtr++;
				sampleCount--;
			}
		}

	}

	/* AXFXReverbHi */

	struct AXFXReverbHiData
	{
		// todo - implement
		uint32be placeholder;
	};

	void AXFXReverbHiInit(AXFXReverbHiData* param)
	{
		cemuLog_log(LogType::Force, "AXFXReverbHiInit - stub");
	}

	void AXFXReverbHiSettings(AXFXReverbHiData* param)
	{
		cemuLog_log(LogType::Force, "AXFXReverbHiSettings - stub");
	}

	void AXFXReverbHiShutdown(AXFXReverbHiData* param)
	{
		cemuLog_log(LogType::Force, "AXFXReverbHiShutdown - stub");
	}

	void AXFXReverbHiCallback(AUXCBSAMPLEDATA* auxSamples, AXFXReverbHiData* reverbHi)
	{
		// todo - implement me
		__UnimplementedFXCallback(auxSamples, 96, true, true, true, false, false, false);
	}

	/* AXFXMultiChReverb */

	struct AXFXMultiChReverbData
	{
		// todo - implement
		uint32 placeholder;
	};

	void AXFXMultiChReverbInit(AXFXMultiChReverbData* param, int ukn2, int ukn3)
	{
		cemuLog_log(LogType::Force, "AXFXMultiChReverbInit (Stubbed)");
	}

	void AXFXMultiChReverbSettingsUpdate(AXFXMultiChReverbData* param)
	{
		// todo
	}

	void AXFXMultiChReverbShutdown(AXFXMultiChReverbData* param)
	{
		// todo
	}

	void AXFXMultiChReverbCallback(AUXCBSAMPLEDATA* auxSamples, AXFXMultiChReverbData* reverbHi, AXAUXCBCHANNELINFO* auxInfo)
	{
		// todo - implement me
		__UnimplementedFXCallback(auxSamples, auxInfo->numSamples, true, true, true, true, true, true);
	}

	/* AXFXReverbStd */

	struct AXFXReverbStdData
	{
		uint32be placeholder;
	};

	uint32 AXFXReverbStdExpGetMemSize(AXFXReverbStdData* reverbParam)
	{
		return 0xC; // placeholder size
	}

	bool AXFXReverbStdExpInit(AXFXReverbStdData* reverbParam)
	{
		return true;
	}

	void AXFXReverbStdExpShutdown(AXFXReverbStdData* reverbParam)
	{

	}

	void AXFXReverbStdExpCallback(AUXCBSAMPLEDATA* auxSamples, AXFXReverbStdData* reverbData)
	{
		// todo - implement me
		__UnimplementedFXCallback(auxSamples, 96, true, true, true, false, false, false);
	}

	class : public COSModule
	{
		public:
		std::string_view GetName() override
		{
			return "snd_user";
		}

		void RPLMapped() override
		{
			/* snd_user */
			cafeExportRegister("snd_user", MIXInit, LogType::SoundAPI);
			cafeExportRegister("snd_user", MIXSetSoundMode, LogType::SoundAPI);
			cafeExportRegister("snd_user", MIXGetSoundMode, LogType::SoundAPI);
			cafeExportRegister("snd_user", MIXInitChannel, LogType::SoundAPI);
			cafeExportRegister("snd_user", MIXReleaseChannel, LogType::SoundAPI);
			cafeExportRegister("snd_user", MIXAssignChannel, LogType::SoundAPI);
			cafeExportRegister("snd_user", MIXDRCInitChannel, LogType::SoundAPI);
			cafeExportRegister("snd_user", MIXSetInput, LogType::SoundAPI);
			cafeExportRegister("snd_user", MIXUpdateSettings, LogType::SoundAPI);
			cafeExportRegister("snd_user", MIXSetDeviceSoundMode, LogType::SoundAPI);
			cafeExportRegister("snd_user", MIXSetDeviceFader, LogType::SoundAPI);
			cafeExportRegister("snd_user", MIXSetDevicePan, LogType::SoundAPI);
			cafeExportRegister("snd_user", MIXSetDeviceSPan, LogType::SoundAPI);
			cafeExportRegister("snd_user", MIXSetDeviceLFE, LogType::SoundAPI);
			cafeExportRegister("snd_user", MIXSetDeviceAux, LogType::SoundAPI);
			cafeExportRegister("snd_user", MIXInitDeviceControl, LogType::SoundAPI);
			cafeExportRegister("snd_user", MIXInitInputControl, LogType::SoundAPI);

			cafeExportRegister("snd_user", SPInitSoundTable, LogType::SoundAPI);
			cafeExportRegister("snd_user", SPGetSoundEntry, LogType::SoundAPI);
			//cafeExportRegister("snd_user", SPPrepareSound);
			cafeExportRegister("snd_user", AXFXSetHooks, LogType::SoundAPI);
			cafeExportRegister("snd_user", AXFXGetHooks, LogType::SoundAPI);

			cafeExportRegister("snd_user", AXFXReverbHiInit, LogType::SoundAPI);
			cafeExportRegister("snd_user", AXFXReverbHiSettings, LogType::SoundAPI);
			cafeExportRegister("snd_user", AXFXReverbHiShutdown, LogType::SoundAPI);
			cafeExportRegister("snd_user", AXFXReverbHiCallback, LogType::SoundAPI);

			cafeExportRegister("snd_user", AXFXMultiChReverbInit, LogType::SoundAPI);
			cafeExportRegister("snd_user", AXFXMultiChReverbSettingsUpdate, LogType::SoundAPI);
			cafeExportRegister("snd_user", AXFXMultiChReverbShutdown, LogType::SoundAPI);
			cafeExportRegister("snd_user", AXFXMultiChReverbCallback, LogType::SoundAPI);
		};

	}s_COSsnduser1Module;

	class : public COSModule
	{
		public:
		std::string_view GetName() override
		{
			return "snduser2";
		}

		void RPLMapped() override
		{
			/* snduser2 */
			cafeExportRegister("snduser2", MIXInit, LogType::SoundAPI);
			cafeExportRegister("snduser2", MIXSetSoundMode, LogType::SoundAPI);
			cafeExportRegister("snduser2", MIXGetSoundMode, LogType::SoundAPI);
			cafeExportRegister("snduser2", MIXInitChannel, LogType::SoundAPI);
			cafeExportRegister("snduser2", MIXReleaseChannel, LogType::SoundAPI);
			cafeExportRegister("snduser2", MIXAssignChannel, LogType::SoundAPI);
			cafeExportRegister("snduser2", MIXDRCInitChannel, LogType::SoundAPI);
			cafeExportRegister("snduser2", MIXSetInput, LogType::SoundAPI);
			cafeExportRegister("snduser2", MIXUpdateSettings, LogType::SoundAPI);
			cafeExportRegister("snduser2", MIXSetDeviceSoundMode, LogType::SoundAPI);
			cafeExportRegister("snduser2", MIXSetDeviceFader, LogType::SoundAPI);
			cafeExportRegister("snduser2", MIXSetDevicePan, LogType::SoundAPI);
			cafeExportRegister("snduser2", MIXSetDeviceSPan, LogType::SoundAPI);
			cafeExportRegister("snduser2", MIXSetDeviceLFE, LogType::SoundAPI);
			cafeExportRegister("snduser2", MIXSetDeviceAux, LogType::SoundAPI);
			cafeExportRegister("snduser2", MIXInitDeviceControl, LogType::SoundAPI);
			cafeExportRegister("snduser2", MIXInitInputControl, LogType::SoundAPI);

			cafeExportRegister("snduser2", AXFXSetHooks, LogType::Placeholder);
			cafeExportRegister("snduser2", AXFXGetHooks, LogType::Placeholder);
			cafeExportRegister("snduser2", AXFXReverbStdExpGetMemSize, LogType::Placeholder);
			cafeExportRegister("snduser2", AXFXReverbStdExpInit, LogType::Placeholder);
			cafeExportRegister("snduser2", AXFXReverbStdExpShutdown, LogType::Placeholder);
			cafeExportRegister("snduser2", AXFXReverbStdExpCallback, LogType::Placeholder);

			cafeExportRegister("snduser2", AXFXReverbHiInit, LogType::SoundAPI);
			cafeExportRegister("snduser2", AXFXReverbHiSettings, LogType::SoundAPI);
			cafeExportRegister("snduser2", AXFXReverbHiShutdown, LogType::SoundAPI);
			cafeExportRegister("snduser2", AXFXReverbHiCallback, LogType::SoundAPI);

			cafeExportRegister("snduser2", AXFXMultiChReverbInit, LogType::SoundAPI);
			cafeExportRegister("snduser2", AXFXMultiChReverbSettingsUpdate, LogType::SoundAPI);
			cafeExportRegister("snduser2", AXFXMultiChReverbShutdown, LogType::SoundAPI);
			cafeExportRegister("snduser2", AXFXMultiChReverbCallback, LogType::SoundAPI);
		};

	}s_COSsnduser2Module;

	COSModule* GetModuleSndUser1()
	{
		return &s_COSsnduser1Module;
	}

	COSModule* GetModuleSndUser2()
	{
		return &s_COSsnduser2Module;
	}
}
