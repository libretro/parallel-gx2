/* the AX mixing of ax_mix.cpp as it was (oracle_wrap.cpp) */
#pragma once
#include <stdint.h>

#define ORACLE_TV (144 * 6 * 4)
#define ORACLE_DRC (2 * 144 * 4 * 4)

void oracle_set_memory(uint8_t* base);
// the C++'s own TV and DRC buses
float* oracle_tv(void);
float* oracle_drc(void);
void oracle_voice(uint8_t* voice, uint8_t* vpbs, float* data, int32_t count, int sndcore2);
void oracle_decode(uint8_t* voice, uint8_t* vpbs, float* data, int32_t count);
void oracle_merge_bus(float* in, uint32_t* out, int32_t count, uint16_t* volume, int16_t delta);
void oracle_aux_store(float* in, uint32_t* out, int32_t count);
void oracle_aux_mix(uint32_t* in, float* out, int32_t count, uint16_t volume);
