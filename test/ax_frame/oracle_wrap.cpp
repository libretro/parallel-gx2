// The old frame work (oracle_frame.inc), from ax_ist.cpp, in namespace
// oracle over the core's precompiled header, the remix table and voices in
// the test's guest memory, and calls into it for ax_frame_test.cpp
#include "Common/precompiled.h"
#include "Cafe/HW/MMU/MMU.h"
#include "Cafe/OS/libs/snd_core/ax.h"
#include "Cafe/OS/libs/snd_core/ax_internal.h"
#include "oracle.h"

uint8* memory_base;

static int s_protected;

namespace oracle
{
	using namespace snd_core;
	template<typename... T>
	void cemuLog_log(T&&...) {}
	inline void cemu_assert(bool) {}

	AXVPBInternal_t* __AXVPBInternalVoiceArray;
	AXVPBInternal_t* __AXVPBInternalVoiceShadowCopyArrayPtr;

	bool AXVoiceProtection_IsProtectedByAnyThread(AXVPB* vpb)
	{
		return s_protected != 0;
	}

	// the 12 entries as SysAllocator has them
	struct RemixTable
	{
		AXRemixMatrices_t* p;
		AXRemixMatrices_t* GetPtr() { return p; }
		uint32 GetCount() const { return 12; }
		AXRemixMatrices_t& operator[](uint32 i) { return p[i]; }
	} g_remix_matrices;

#include "oracle_frame.inc"
}

void oracle_setup(uint8_t* memory, uint8_t* internals, uint8_t* shadows, uint8_t* remix_table)
{
	memory_base = memory;
	oracle::__AXVPBInternalVoiceArray = (snd_core::AXVPBInternal_t*)internals;
	oracle::__AXVPBInternalVoiceShadowCopyArrayPtr = (snd_core::AXVPBInternal_t*)shadows;
	oracle::g_remix_matrices.p = (snd_core::AXRemixMatrices_t*)remix_table;
}

void oracle_sync_voice(uint8_t* vpb, int protected_voice)
{
	s_protected = protected_voice;
	oracle::AXIst_SyncSingleVPB((snd_core::AXVPB*)vpb);
}

int32_t oracle_remix_set(int32_t device, uint32_t in, uint32_t out, uint32_t matrix)
{
	return oracle::AXSetDeviceRemixMatrix(device, in, out, MEMPTR<float32be>(matrix));
}

int32_t oracle_remix_get(uint32_t device, uint32_t in, uint32_t out, uint32_t out_at)
{
	MEMPTR<MEMPTR<float32be>> p(out_at);
	return oracle::AXGetDeviceRemixMatrix(device, in, out, p);
}

int32_t oracle_upsample(uint32_t* in, uint32_t* out, int32_t* history, int32_t count, int shift, int channels)
{
	return oracle::AXUpsampleLinear32To48((sint32*)in, (sint32*)out, history, count, shift != 0, channels);
}

void oracle_transfer(uint32_t* in, uint32_t* out, int32_t count, int shift)
{
	oracle::AXTransferSamples((sint32*)in, (sint32*)out, count, shift != 0);
}

void oracle_remix(uint32_t* samples, uint32_t* matrix, int32_t in, int32_t out, int32_t count)
{
	oracle::AXIst_ApplyDeviceRemix((sint32be*)samples, (float32be*)matrix, in, out, count);
}
