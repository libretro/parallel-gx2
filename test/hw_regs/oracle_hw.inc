	enum class RegisterInterfaceId : uint32 // for __OSRead/__OSWrite API (register access in userspace)
	{
		INTERFACE_VI_UKN = 0, // 0x0C1E0000

		INTERFACE_VI2_UKN = 3, // might also be some other interface?


	};

	enum class SysRegisterInterfaceId : uint32 // for __OSRead/__OSWriteRegister (register access via kernel systemcall)
	{
		INTERFACE_UKN = 0,

		INTERFACE_3_ACR_VI = 3, // 0x0D00021C

		INTERFACE_6_SI = 6, // 0x0D006400
		INTERFACE_7_AI_PROBABLY = 7, // 0x0D046C00 // AI or some secondary AI interface?

	};

	PAddr _GetRegisterPhysicalAddress(RegisterInterfaceId interfaceId, uint32 offset)
	{
		PAddr base = 0;
		switch (interfaceId)
		{
		case RegisterInterfaceId::INTERFACE_VI_UKN:
			base = 0x0C1E0000;
			break;
		default:
			cemu_assert_debug(false); // todo
			return 0;
		}
		return base + offset;
	}


	PAddr _GetSysRegisterPhysicalAddress(SysRegisterInterfaceId interfaceId, uint32 offset)
	{
		PAddr base = 0;
		switch (interfaceId)
		{
		case SysRegisterInterfaceId::INTERFACE_3_ACR_VI:
			base = 0x0D00021C;
			break;
		case SysRegisterInterfaceId::INTERFACE_6_SI:
			base = 0x0D006400;
			break;
		default:
			cemu_assert_debug(false); // todo
			return 0;
		}
		return base + offset;
	}
