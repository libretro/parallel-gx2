#ifndef AX_FRAME_H
#define AX_FRAME_H

/* AX's frame work (C89): a voice synced between the mixer's shadow copy and
 * the copy the AXSetVoice* calls write, the final mix's sample copies and
 * linear 32 to 48 kHz upsampling, the device remix matrices and their
 * remix. Samples, voices and the matrix table are big-endian, as the guest
 * has them. */

#include <stdint.h>
#include <retro_common_api.h>

RETRO_BEGIN_DECLS

#define AXF_REMIX_ENTRIES 12

/* what the mixer did to the voice (shadow) back into vpb and in, then,
 * unless the voice is protected, what its sync flags ask from in into
 * shadow */
void axf_sync_voice(uint8_t *vpb, uint8_t *in, uint8_t *shadow,
      int protected_voice);

/* count samples, >> 8 where shift */
void axf_transfer(const uint32_t *in_be, uint32_t *out_be, int32_t count,
      int shift);
/* count samples of each channel from 32 to 48 kHz, history the last sample
 * of each; the samples a channel makes */
int32_t axf_upsample(const uint32_t *in_be, uint32_t *out_be,
      int32_t *history, int32_t count, int shift, int channels);

/* the table of AXF_REMIX_ENTRIES entries of TV, DRC and remote matrices
 * (channels in, out, the matrix's guest address): 0, -1 (no such device),
 * -7 (too many channels in), -8 (channels out it has none of), -9 (table
 * full) */
int32_t axf_remix_set(uint8_t *table, int32_t device, uint32_t in,
      uint32_t out, uint32_t matrix);
/* 0 and the matrix, the errors above or -10 (none) */
int32_t axf_remix_get(const uint8_t *table, int32_t device, uint32_t in,
      uint32_t out, uint32_t *matrix);
/* the matrix set for the device's channels, 0 for none */
uint32_t axf_remix_find(const uint8_t *table, int32_t device, uint32_t in,
      uint32_t out);
/* count samples of each of in channels made out channels by the matrix
 * (out rows of in floats), in place */
void axf_remix(uint32_t *samples_be, const uint32_t *matrix_be, int32_t in,
      int32_t out, int32_t count);

RETRO_END_DECLS

#endif
