/* the MIX library of snd_user.cpp as it was (oracle_wrap.cpp), the AX calls
 * it made recorded */
#pragma once
#include <stdint.h>
#include <string>
#include "Cafe/OS/libs/snd_user/snd_mix.h"

void oracle_setup(uint8_t* memory, uint32_t samples);
// the calls (ax_mix_test.cpp's numbering) on the voice at guest address
// voice, arguments a
void oracle_call(int op, uint32_t voice, const int32_t* a, const uint8_t* control);
// the AX calls it made since the last take, one line each
std::string oracle_take(void);
// the first channel whose state differs from the C's, -2 for the device
// state, -1 for none
int oracle_compare(const mix_state_t* c);
