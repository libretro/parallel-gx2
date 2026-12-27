enum ControllerVPADMapping2 : uint32
{
	VPAD_A = 0x8000,
	VPAD_B = 0x4000,
	VPAD_X = 0x2000,
	VPAD_Y = 0x1000,

	VPAD_L = 0x0020,
	VPAD_R = 0x0010,
	VPAD_ZL = 0x0080,
	VPAD_ZR = 0x0040,

	VPAD_PLUS = 0x0008,
	VPAD_MINUS = 0x0004,
	VPAD_HOME = 0x0002,

	VPAD_UP = 0x0200,
	VPAD_DOWN = 0x0100,
	VPAD_LEFT = 0x0800,
	VPAD_RIGHT = 0x0400,

	VPAD_STICK_R = 0x00020000,
	VPAD_STICK_L = 0x00040000,

	VPAD_STICK_L_UP = 0x10000000,
	VPAD_STICK_L_DOWN = 0x08000000,
	VPAD_STICK_L_LEFT = 0x40000000,
	VPAD_STICK_L_RIGHT = 0x20000000,

	VPAD_STICK_R_UP = 0x01000000,
	VPAD_STICK_R_DOWN = 0x00800000,
	VPAD_STICK_R_LEFT = 0x04000000,
	VPAD_STICK_R_RIGHT = 0x02000000,

	// special flag
	VPAD_REPEAT = 0x80000000,
};

// VPADController::VPADRead as standalone has it, from the sticks to the
// buttons pressed and let go
struct OracleVPAD
{
	uint32 m_last_holdvalue = 0;
	std::chrono::high_resolution_clock::time_point m_last_hold_change{}, m_last_pulse{};
	std::chrono::high_resolution_clock::time_point s_now{};
	glm_vec2 axis_v{}, rotation_v{};
	glm_vec2 get_axis() const { return axis_v; }
	glm_vec2 get_rotation() const { return rotation_v; }
	void read(OracleStatus& status, const BtnRepeat& repeat)
	{
		const auto axis = get_axis();
		status.leftStick.x = axis.x;
		status.leftStick.y = axis.y;

		constexpr float kAxisThreshold = 0.5f;
		constexpr float kHoldAxisThreshold = 0.1f;
		const uint32 last_hold = m_last_holdvalue;

		if (axis.x <= -kAxisThreshold || (HAS_FLAG(last_hold, VPAD_STICK_L_LEFT) && axis.x <= -kHoldAxisThreshold))
			status.hold |= VPAD_STICK_L_LEFT;
		else if (axis.x >= kAxisThreshold || (HAS_FLAG(last_hold, VPAD_STICK_L_RIGHT) && axis.x >= kHoldAxisThreshold))
			status.hold |= VPAD_STICK_L_RIGHT;

		if (axis.y <= -kAxisThreshold || (HAS_FLAG(last_hold, VPAD_STICK_L_DOWN) && axis.y <= -kHoldAxisThreshold))
			status.hold |= VPAD_STICK_L_DOWN;
		else if (axis.y >= kAxisThreshold || (HAS_FLAG(last_hold, VPAD_STICK_L_UP) && axis.y >= kHoldAxisThreshold))
			status.hold |= VPAD_STICK_L_UP;

		const auto rotation = get_rotation();
		status.rightStick.x = rotation.x;
		status.rightStick.y = rotation.y;

		if (rotation.x <= -kAxisThreshold || (HAS_FLAG(last_hold, VPAD_STICK_R_LEFT) && rotation.x <= -kHoldAxisThreshold))
			status.hold |= VPAD_STICK_R_LEFT;
		else if (rotation.x >= kAxisThreshold || (HAS_FLAG(last_hold, VPAD_STICK_R_RIGHT) && rotation.x >=
			kHoldAxisThreshold))
			status.hold |= VPAD_STICK_R_RIGHT;

		if (rotation.y <= -kAxisThreshold || (HAS_FLAG(last_hold, VPAD_STICK_R_DOWN) && rotation.y <= -kHoldAxisThreshold))
			status.hold |= VPAD_STICK_R_DOWN;
		else if (rotation.y >= kAxisThreshold || (HAS_FLAG(last_hold, VPAD_STICK_R_UP) && rotation.y >= kHoldAxisThreshold))
			status.hold |= VPAD_STICK_R_UP;

		// button repeat
		const auto now = s_now;
		uint32 currentHold = status.hold;
		if (currentHold != m_last_holdvalue)
		{
			m_last_hold_change = m_last_pulse = now;
		}

		if (repeat.pulse > 0)
		{
			if (currentHold != 0 && m_last_hold_change + std::chrono::milliseconds(repeat.delay) <= now)
			{
				if ((m_last_pulse + std::chrono::milliseconds(repeat.pulse)) < now)
				{
					m_last_pulse = now;
					status.hold |= VPAD_REPEAT;
				}
			}
		}

		// general
		status.release = m_last_holdvalue & ~currentHold;
		status.trig = ~m_last_holdvalue & currentHold;
		m_last_holdvalue = currentHold;
	}
};

void _tpRawToResolution(sint32 x, sint32 y, sint32* outX, sint32* outY, sint32 width, sint32 height)
{
	x -= 92;
	y = 4095.0 - y - 254;

	x = std::max(x, 0);
	y = std::max(y, 0);

	*outX = (sint32)(((double)x / 3883.0) * (double)width);
	*outY = (sint32)(((double)y / 3694.0) * (double)height);
}
