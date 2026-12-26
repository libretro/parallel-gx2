// The old register interfaces' addresses (oracle_hw.inc, from
// coreinit_HWInterface.cpp) in namespace oracle over the core's precompiled
// header, and flat calls into them for hw_regs_test.cpp
#include "Common/precompiled.h"

#include "oracle.h"

#undef debug_printf
#define debug_printf(...) do {} while (0)

namespace oracle
{
	namespace coreinit
	{
		inline void cemu_assert_debug(bool) {}
#include "oracle_hw.inc"
	}
}

using namespace oracle::coreinit;

uint32_t oracle_user(uint32_t iface, uint32_t offset)
{
	return _GetRegisterPhysicalAddress((RegisterInterfaceId)iface, offset);
}

// the address __OSReadRegister32Ex read: its register's offset after the
// interface's base
uint32_t oracle_sys(uint32_t iface, uint32_t reg)
{
	return _GetSysRegisterPhysicalAddress((SysRegisterInterfaceId)iface, reg * 4);
}
