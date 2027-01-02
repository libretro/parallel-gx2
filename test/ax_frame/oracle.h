/* the frame work of ax_ist.cpp as it was (oracle_wrap.cpp), on the test's
 * guest memory */
#pragma once
#include <stdint.h>

void oracle_setup(uint8_t* memory, uint8_t* internals, uint8_t* shadows, uint8_t* remix_table);
void oracle_sync_voice(uint8_t* vpb, int protected_voice);
int32_t oracle_remix_set(int32_t device, uint32_t in, uint32_t out, uint32_t matrix);
int32_t oracle_remix_get(uint32_t device, uint32_t in, uint32_t out, uint32_t out_at);
int32_t oracle_upsample(uint32_t* in, uint32_t* out, int32_t* history, int32_t count, int shift, int channels);
void oracle_transfer(uint32_t* in, uint32_t* out, int32_t count, int shift);
void oracle_remix(uint32_t* samples, uint32_t* matrix, int32_t in, int32_t out, int32_t count);
