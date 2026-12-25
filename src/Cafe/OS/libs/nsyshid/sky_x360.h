/* The Xbox 360 Skylander portal's framing, as the Wii U's is passed through
 * it: a report or a read behind its two-byte data header, the speaker's
 * 16-bit PCM as G.721 codes (two a byte, the first sample's low) behind the
 * audio header. Into the caller's buffers, nothing allocated. C89. */

#ifndef NSYSHID_SKY_X360_H
#define NSYSHID_SKY_X360_H

#include <stddef.h>
#include <stdint.h>

#include "g721/g721.h"

#ifdef __cplusplus
extern "C" {
#endif

#define SKY_X360_HEADER 2
/* the most PCM one audio transfer takes (its codes a quarter of it) */
#define SKY_X360_AUDIO_PCM 4096

/* @len bytes of @data behind the data header into @out (room for @cap):
 * its length, 0 where @cap is too small */
size_t sky_x360_frame_data(const uint8_t *data, size_t len, uint8_t *out, size_t cap);

/* The PCM of @pcm (@len bytes: whole sample pairs of four bytes, little
 * endian; a pair left part way not taken) encoded by @state behind the
 * audio header into @out (room for @cap): its length, 0 where @cap is too
 * small */
size_t sky_x360_frame_audio(struct g72x_state *state, const uint8_t *pcm, size_t len, uint8_t *out, size_t cap);

#ifdef __cplusplus
}
#endif

#endif
