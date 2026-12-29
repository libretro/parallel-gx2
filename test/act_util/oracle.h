// Flat calls into the old account slot index and Mii name copy
// (oracle_wrap.cpp) for act_util_test.cpp
#pragma once
#include <stdint.h>

int32_t oracle_slot_index(uint8_t slot);
// the 96 bytes of Mii data in, the guest's name buffer of 11 units out
void oracle_mii_name(uint8_t* out, const uint8_t* miiData);
uint32_t oracle_name_offset();
