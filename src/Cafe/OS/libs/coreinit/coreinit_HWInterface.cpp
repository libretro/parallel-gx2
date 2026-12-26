#include "Cafe/OS/common/OSCommon.h"
#include "coreinit_HWInterface.h"
#include "hw_regs.h"

namespace coreinit
{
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

	/* Userspace register interface */

	// a register the interfaces do not have reads as 0
	uint32 OSReadRegister32(RegisterInterfaceId interfaceId, uint32 offset)
	{
		const PAddr regAddr = hw_regs_user((uint32)interfaceId, offset);
		if (!regAddr)
		{
			cemuLog_logOnce(LogType::APIErrors, "OSReadRegister32: interface {} offset 0x{:x} not known", (uint32)interfaceId, offset);
			return 0;
		}
		return MMU::ReadMMIO_32(regAddr);
	}

	uint16 OSReadRegister16(RegisterInterfaceId interfaceId, uint32 offset)
	{
		const PAddr regAddr = hw_regs_user((uint32)interfaceId, offset);
		if (!regAddr)
		{
			cemuLog_logOnce(LogType::APIErrors, "OSReadRegister16: interface {} offset 0x{:x} not known", (uint32)interfaceId, offset);
			return 0;
		}
		return MMU::ReadMMIO_16(regAddr);
	}

	void OSWriteRegister16(uint16 newValue, RegisterInterfaceId interfaceId, uint32 offset)
	{
		static bool s_dbg = false;
		if (!s_dbg)
		{
			cemu_assert_debug(false);
			s_dbg = true;
		}
	}

	void OSWriteRegister32(uint32 newValue, RegisterInterfaceId interfaceId, uint32 offset)
	{
		static bool s_dbg = false;
		if (!s_dbg)
		{
			cemu_assert_debug(false);
			s_dbg = true;
		}
	}

	void OSModifyRegister16(RegisterInterfaceId interfaceId, uint32 uknR4, uint32 uknR5, uint32 uknR6)
	{
		static bool s_dbg = false;
		if (!s_dbg)
		{
			cemu_assert_debug(false);
			s_dbg = true;
		}
	}

	/* Kernel register interface */

	// a register past the interface's sixteen, or of an interface not
	// known, reads as 0 and is not written
	uint32 __OSReadRegister32Ex(SysRegisterInterfaceId interfaceId, uint32 registerId)
	{
		const PAddr regAddr = hw_regs_sys((uint32)interfaceId, registerId);
		if (!regAddr)
		{
			cemuLog_logOnce(LogType::APIErrors, "__OSReadRegister32Ex: interface {} register {} not known", (uint32)interfaceId, registerId);
			return 0;
		}
		return MMU::ReadMMIO_32(regAddr);
	}

	void __OSWriteRegister32Ex(SysRegisterInterfaceId interfaceId, uint32 registerId, uint32 newValue)
	{
		const PAddr regAddr = hw_regs_sys((uint32)interfaceId, registerId);
		if (!regAddr)
		{
			cemuLog_logOnce(LogType::APIErrors, "__OSWriteRegister32Ex: interface {} register {} not known", (uint32)interfaceId, registerId);
			return;
		}
		MMU::WriteMMIO_32(regAddr, newValue);
	}

	void InitializeHWInterface()
	{
		cafeExportRegister("coreinit", OSReadRegister32, LogType::Placeholder);
		cafeExportRegister("coreinit", OSReadRegister16, LogType::Placeholder);
		cafeExportRegister("coreinit", OSWriteRegister16, LogType::Placeholder);
		cafeExportRegister("coreinit", OSWriteRegister32, LogType::Placeholder);
		cafeExportRegister("coreinit", OSModifyRegister16, LogType::Placeholder);


		cafeExportRegister("coreinit", __OSReadRegister32Ex, LogType::Placeholder);
		cafeExportRegister("coreinit", __OSWriteRegister32Ex, LogType::Placeholder);
	};
};