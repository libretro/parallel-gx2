// The old MIX library (oracle_mix.inc), from snd_user.cpp, in namespace
// oracle over the core's precompiled header, the AX calls it makes recorded,
// and calls into it for snd_mix_test.cpp
#include "Common/precompiled.h"
#include "Cafe/HW/MMU/MMU.h"
#include "Cafe/OS/libs/snd_core/ax.h"
#include "Cafe/OS/libs/snd_user/snd_user.h"
#include "oracle.h"

uint8* memory_base;

static std::string s_log;
static uint32_t s_samples = 96;

static void record(const char* what, const void* vpb, const void* data, size_t n)
{
	char b[16];
	s_log += what;
	snprintf(b, sizeof(b), " %08x", (uint32_t)((const uint8_t*)vpb - memory_base));
	s_log += b;
	for (size_t i = 0; i < n; i++)
	{
		snprintf(b, sizeof(b), " %02x", ((const uint8_t*)data)[i]);
		s_log += b;
	}
	s_log += "\n";
}

namespace oracle
{
	using namespace snd_core;
	using snd_user::MixSoundMode;
	template<typename... T>
	void cemuLog_log(T&&...) {}
	inline void cemu_assert(bool) {}

	sint32 AXVoiceBegin(AXVPB*) { return 0; }
	sint32 AXVoiceEnd(AXVPB*) { return 0; }
	sint32 AXGetInputSamplesPerFrame() { return (sint32)s_samples; }
	sint32 AXSetVoiceDeviceMix(AXVPB* vpb, sint32 device, sint32 deviceIndex, AXCHMIX_DEPR* mix)
	{
		record("mix", vpb, mix, 6 * 4 * 4);
		return 0;
	}
	void AXSetVoiceVe(AXVPB* vpb, AXPBVE* ve)
	{
		record("ve", vpb, ve, 4);
	}
	void AXFXInitDefaultHooks() {}
	// used before they are defined, as snd_user.h declared them
	void MIXAssignChannel(AXVPB* voice);
	void MIXInitInputControl(AXVPB* voice, uint16 input, uint32 mode);

#include "oracle_mix.inc"
}

void oracle_setup(uint8_t* memory, uint32_t samples)
{
	memory_base = memory;
	s_samples = samples;
}

void oracle_call(int op, uint32_t voiceAt, const int32_t* a, const uint8_t* control)
{
	snd_core::AXVPB* v = (snd_core::AXVPB*)(memory_base + voiceAt);
	switch (op)
	{
	case 0: oracle::MIXInit(); break;
	case 1: oracle::MIXSetSoundMode((snd_user::MixSoundMode)a[0]); break;
	case 2: oracle::MIXSetDeviceSoundMode((uint32)a[0], (snd_user::MixSoundMode)a[1]); break;
	case 3: oracle::MIXInitChannel(v, (uint32)a[0], (sint16)a[1], (sint16)a[2], (sint16)a[3], (sint16)a[4], (sint16)a[5], (sint16)a[6], (sint16)a[7]); break;
	case 4: oracle::MIXReleaseChannel(v); break;
	case 5: oracle::MIXAssignChannel(v); break;
	case 6: oracle::MIXDRCInitChannel(v, (uint32)a[0], (uint16)a[1], (uint16)a[2], (uint16)a[3]); break;
	case 7: oracle::MIXSetInput(v, (uint16)a[0]); break;
	case 8: oracle::MIXUpdateSettings(); break;
	case 9: oracle::MIXInitDeviceControl(v, (uint32)a[0], (uint32)a[1], (oracle::MixControl*)control, (uint32)a[2]); break;
	case 10: oracle::MIXInitInputControl(v, (uint16)a[0], (uint32)a[1]); break;
	case 11: oracle::MIXSetDeviceFader(v, (uint32)a[0], (uint32)a[1], (sint16)a[2]); break;
	case 12: oracle::MIXSetDevicePan(v, (uint32)a[0], (uint32)a[1], (sint16)a[2]); break;
	case 13: oracle::MIXSetDeviceSPan(v, (uint32)a[0], (uint32)a[1], (sint16)a[2]); break;
	case 14: oracle::MIXSetDeviceLFE(v, (uint32)a[0], (uint32)a[1], (sint16)a[2]); break;
	case 15: oracle::MIXSetDeviceAux(v, (uint32)a[0], (uint32)a[1], (uint32)a[3], (sint16)a[2]); break;
	}
}

std::string oracle_take(void)
{
	std::string r;
	r.swap(s_log);
	return r;
}

static bool same_ctl(const oracle::MixControl& o, const mix_ctl_t& c)
{
	return o.aux[0] == c.aux[0] && o.aux[1] == c.aux[1] && o.aux[2] == c.aux[2] && o.pan == c.pan &&
		o.span == c.span && o.fader == c.fader && o.lfe == c.lfe;
}

static bool same_vol(const oracle::VolumeData& o, const mix_vol_t& c)
{
	return o.volume == c.volume && o.volume_target == c.target;
}

int oracle_compare(const mix_state_t* c)
{
	const auto& o = oracle::g_snd_user_data;
	if ((o.initialized ? 1 : 0) != (c->initialized ? 1 : 0) || (uint32)o.device_info.tv_sound_mode != c->tv_sound ||
		(uint32)o.device_info.drc_sound_mode != c->drc_sound || (uint32)o.device_info.rmt_sound_mode != c->rmt_sound ||
		(o.initialized && o.max_voices != c->max_voices))
		return -2;
	for (int i = 0; i < 96; i++)
	{
		const auto& a = o.mix_channel[i];
		const mix_channel_t& b = c->channel[i];
		bool ok = a.voice.GetMPTR() == b.voice && a.update_mode == b.update_mode && a.input_level == b.input_level &&
			same_vol(a.volume, b.volume) && same_ctl(a.tv_control, b.tv_control) && a.tv_mode == b.tv_mode;
		for (int j = 0; j < 6; j++)
			ok = ok && a.tv_channels[j] == b.tv_channels[j];
		for (int k = 0; k < 4; k++)
			for (int j = 0; j < 6; j++)
				ok = ok && same_vol(a.tv_volume[k][j], b.tv_volume[k][j]);
		for (int d = 0; d < 2; d++)
		{
			ok = ok && same_ctl(a.drc_control[d], b.drc_control[d]) && a.drc_mode[d] == b.drc_mode[d];
			for (int j = 0; j < 4; j++)
				ok = ok && a.drc_channels[d][j] == b.drc_channels[d][j];
			for (int k = 0; k < 4; k++)
				for (int j = 0; j < 4; j++)
					ok = ok && same_vol(a.drc_volume[d][k][j], b.drc_volume[d][k][j]);
		}
		for (int d = 0; d < 4; d++)
		{
			ok = ok && same_ctl(a.rmt_control[d], b.rmt_control[d]) && a.rmt_mode[d] == b.rmt_mode[d] && a.rmt_channels[d][0] == b.rmt_channels[d][0];
			for (int k = 0; k < 4; k++)
				ok = ok && same_vol(a.rmt_volume[d][k][0], b.rmt_volume[d][k][0]);
		}
		if (!ok)
			return i;
	}
	return -1;
}
