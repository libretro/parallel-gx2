// The old account slot index (from iosu_act.cpp) and Mii name copy (from
// nn_act.cpp) in oracle_act.inc, in namespace oracle over the core's
// precompiled header, and flat calls into them for act_util_test.cpp
#include "Common/precompiled.h"
#include "Cafe/IOSU/legacy/iosu_act.h"
#include "oracle.h"

#define IOSU_ACT_ACCOUNT_MAX_COUNT (0xC)

namespace oracle
{
#include "oracle_act.inc"
}

int32_t oracle_slot_index(uint8_t slot)
{
	return oracle::iosuAct_getAccountIndexBySlot(slot);
}

void oracle_mii_name(uint8_t* out, const uint8_t* miiData)
{
	oracle::GetMiiNameLoop((uint16be*)out, (const FFLData_t*)miiData);
}

uint32_t oracle_name_offset()
{
	return offsetof(FFLData_t, miiName);
}
