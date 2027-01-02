// The old voice parameter calls (oracle_voice.inc), from ax_voice.cpp, in
// namespace oracle over the core's precompiled header, the voice protection
// counted, and calls into them for ax_vpb_test.cpp
#include "Common/precompiled.h"
#include "Cafe/HW/MMU/MMU.h"
#include "Cafe/OS/libs/snd_core/ax.h"
#include "Cafe/OS/libs/snd_core/ax_internal.h"
#include "oracle.h"

uint8* memory_base;

uint32 memory_virtualToPhysical(uint32 virtualOffset)
{
	return virtualOffset;
}

uint32 memory_getVirtualOffsetFromPointer(void* ptr)
{
	return (uint32)((uint8*)ptr - memory_base);
}

static uint32_t* s_acquired;
static uint8_t* s_vpbs;
static uint32_t s_per_frame;

namespace oracle
{
	using namespace snd_core;
	template<typename... T>
	void cemuLog_log(T&&...) {}
	inline void cemu_assert(bool) {}

	AXVPBInternal_t* __AXVPBInternalVoiceArray;

	void AXVoiceProtection_Acquire(AXVPB* vpb)
	{
		s_acquired[((uint8_t*)vpb - s_vpbs) / sizeof(AXVPB)]++;
	}

	sint32 AXGetInputSamplesPerFrame()
	{
		return (sint32)s_per_frame;
	}

	// used before it is defined, as ax.h declared it
	void AXGetVoiceOffsets(AXVPB* vpb, AXPBOFFSET_t* pbOffset);

#include "oracle_voice.inc"
}

void oracle_setup(uint8_t* vpbs, uint8_t* internals, uint32_t* acquired, uint32_t samples_per_frame)
{
	s_vpbs = vpbs;
	s_acquired = acquired;
	s_per_frame = samples_per_frame;
	oracle::__AXVPBInternalVoiceArray = (snd_core::AXVPBInternal_t*)internals;
}

int32_t oracle_call(int op, uint8_t* vpbp, const uint32_t* a, uint8_t* data, float ratio)
{
	using namespace snd_core;
	AXVPB* vpb = (AXVPB*)vpbp;
	switch (op)
	{
	case 0: return oracle::AXSetVoiceDeviceMix(vpb, (sint32)a[0], (sint32)a[1], (AXCHMIX_DEPR*)data);
	case 1: oracle::AXSetVoiceState(vpb, (sint32)a[0]); return 0;
	case 2: return oracle::AXIsVoiceRunning(vpb);
	case 3: oracle::AXSetVoiceType(vpb, (uint16)a[0]); return 0;
	case 4: oracle::AXSetVoiceAdpcm(vpb, (AXPBADPCM_t*)data); return 0;
	case 5: oracle::AXSetVoiceAdpcmLoop(vpb, (AXPBADPCMLOOP_t*)data); return 0;
	case 6: oracle::AXSetVoiceSrc(vpb, (AXPBSRC_t*)data); return 0;
	case 7: oracle::AXSetVoiceSrcType(vpb, a[0]); return 0;
	case 8: return oracle::AXSetVoiceSrcRatio(vpb, ratio);
	case 9: oracle::AXSetVoiceVe(vpb, (AXPBVE*)data); return 0;
	case 10: oracle::AXSetVoiceLpf(vpb, (AXPBLPF_t*)data); return 0;
	case 11: oracle::AXSetVoiceLpfCoefs(vpb, (uint16)a[0], (uint16)a[1]); return 0;
	case 12: oracle::AXSetVoiceBiquad(vpb, (AXPBBIQUAD_t*)data); return 0;
	case 13: oracle::AXSetVoiceBiquadCoefs(vpb, (uint16)a[0], (uint16)a[1], (uint16)a[2], (uint16)a[3], (uint16)a[4]); return 0;
	case 14: oracle::AXSetVoiceOffsets(vpb, (AXPBOFFSET_t*)data); return 0;
	case 15: oracle::AXGetVoiceOffsets(vpb, (AXPBOFFSET_t*)data); return 0;
	case 16: oracle::AXSetVoiceCurrentOffset(vpb, a[0]); return 0;
	case 17: oracle::AXSetVoiceLoopOffset(vpb, a[0]); return 0;
	case 18: oracle::AXSetVoiceEndOffset(vpb, a[0]); return 0;
	case 19: oracle::AXSetVoiceLoop(vpb, (uint16)a[0]); return 0;
	case 20: oracle::AXResetVoiceLoopCount(vpb); return 0;
	case 21: return oracle::AXGetVoiceLoopCount(vpb);
	case 22: oracle::AXSetVoiceCurrentOffsetEx(vpb, a[0], a[1]); return 0;
	case 23: oracle::AXSetVoiceLoopOffsetEx(vpb, a[0], a[1]); return 0;
	case 24: oracle::AXSetVoiceEndOffsetEx(vpb, a[0], a[1]); return 0;
	case 25: return (int32_t)oracle::AXGetVoiceCurrentOffsetEx(vpb, a[0]);
	case 26: oracle::AXGetVoiceOffsetsEx(vpb, (AXPBOFFSET_t*)data, a[0]); return 0;
	case 27: oracle::AXSetVoiceSamplesAddr(vpb, memory_base + a[0]); return 0;
	case 28: oracle::AXSetVoiceOffsetsEx(vpb, (AXPBOFFSET_t*)data, memory_base + a[0]); return 0;
	}
	return 0;
}
