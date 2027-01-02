/* the voice parameter calls of ax_voice.cpp as they were (oracle_wrap.cpp),
 * on the test's voices */
#pragma once
#include <stdint.h>

/* the voices' AXVPBs and internal copies the C++ works on; the calls' voice
 * protections counted */
void oracle_setup(uint8_t* vpbs, uint8_t* internals, uint32_t* acquired, uint32_t samples_per_frame);
int32_t oracle_call(int op, uint8_t* vpb, const uint32_t* a, uint8_t* data, float ratio);
