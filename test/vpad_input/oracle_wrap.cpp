// The GamePad's buttons as standalone's VPADController::VPADRead makes them
// and the old touch position (oracle_vpad.inc, from VPADController.cpp and
// vpad.cpp) in namespace oracle over the core's precompiled header, the
// controller stood in for by its sticks and a clock of the test's, and flat
// calls into them for vpad_test.cpp
#include "Common/precompiled.h"

#include "oracle.h"

#undef debug_printf
#define debug_printf(...) do {} while (0)

namespace oracle
{
	struct glm_vec2 { float x, y; };
	struct BtnRepeat { sint32 delay, pulse; };
	struct OracleStatus
	{
		uint32 hold, trig, release;
		glm_vec2 leftStick, rightStick;
	};
#include "oracle_vpad.inc"
}

static oracle::OracleVPAD s_vpad;

void oracle_reset() { s_vpad = oracle::OracleVPAD(); }

void oracle_read(uint32_t held, float lx, float ly, float rx, float ry, int32_t delay, int32_t pulse, uint64_t now_us, uint32_t* hold, uint32_t* trig, uint32_t* release)
{
	oracle::OracleStatus st = {};
	st.hold = held;
	s_vpad.axis_v = { lx, ly };
	s_vpad.rotation_v = { rx, ry };
	s_vpad.s_now = std::chrono::high_resolution_clock::time_point(std::chrono::duration_cast<std::chrono::high_resolution_clock::duration>(std::chrono::microseconds(now_us)));
	oracle::BtnRepeat r = { delay, pulse };
	s_vpad.read(st, r);
	*hold = st.hold;
	*trig = st.trig;
	*release = st.release;
}

void oracle_tp(int32_t x, int32_t y, int32_t w, int32_t h, int32_t* ox, int32_t* oy)
{
	oracle::_tpRawToResolution(x, y, ox, oy, w, h);
}
