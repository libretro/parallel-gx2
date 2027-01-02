// The old AX voice mixing (oracle_mix.inc), from ax_mix.cpp, in namespace
// oracle over the core's precompiled header, guest memory the test's, and
// calls into it for ax_dsp_test.cpp
#include "Common/precompiled.h"
#include "Cafe/HW/MMU/MMU.h"
#include "Cafe/OS/libs/snd_core/ax.h"
#include "Cafe/OS/libs/snd_core/ax_internal.h"
#include "oracle.h"

uint8* memory_base;

uint8* memory_getPointerFromVirtualOffset(uint32 virtualOffset)
{
	return memory_base + virtualOffset;
}

#undef cemuLog_logDebug
#define cemuLog_logDebug(...) do {} while (0)

namespace oracle
{
	using namespace snd_core;
	template<typename... T>
	void cemuLog_log(T&&...) {}
	inline void cemu_assert(bool) {}

	sndGeneric_t sndGeneric;
	AXVPB* __AXVPBArrayPtr;

#include "oracle_mix.inc"
}

void oracle_set_memory(uint8_t* base)
{
	memory_base = base;
}

float* oracle_tv(void)
{
	return oracle::__AXMixBufferTV;
}

float* oracle_drc(void)
{
	return oracle::__AXMixBufferDRC;
}

void oracle_voice(uint8_t* voice, uint8_t* vpbs, float* data, int32_t count, int sndcore2)
{
	auto* v = (snd_core::AXVPBInternal_t*)voice;
	oracle::__AXVPBArrayPtr = (snd_core::AXVPB*)vpbs;
	oracle::sndGeneric.isSoundCore2 = sndcore2 != 0;
	oracle::AXVoiceMix_DecodeSamples(v, data, count);
	oracle::AXVoiceMix_ApplyADSR(v, data, count);
	oracle::AXVoiceMix_ApplyBiquad(v, data, count);
	oracle::AXVoiceMix_ApplyLowPass(v, data, count);
	oracle::AXVoiceMix_MixIntoBuses(v, data, count, count);
}

void oracle_decode(uint8_t* voice, uint8_t* vpbs, float* data, int32_t count)
{
	oracle::__AXVPBArrayPtr = (snd_core::AXVPB*)vpbs;
	oracle::AXVoiceMix_DecodeSamples((snd_core::AXVPBInternal_t*)voice, data, count);
}

void oracle_merge_bus(float* in, uint32_t* out, int32_t count, uint16_t* volume, int16_t delta)
{
	uint16 vol = *volume;
	oracle::AXMix_MergeBusSamples(in, (sint32*)out, count, vol, delta);
	*volume = vol;
}

void oracle_aux_store(float* in, uint32_t* out, int32_t count)
{
	oracle::AXAuxMix_StoreAuxSamples(in, (sint32be*)out, count);
}

void oracle_aux_mix(uint32_t* in, float* out, int32_t count, uint16_t volume)
{
	uint16 vol = volume;
	oracle::AXAuxMix_MixProcessedAuxSamplesIntoOutput((sint32be*)in, out, count, &vol, 0);
}
