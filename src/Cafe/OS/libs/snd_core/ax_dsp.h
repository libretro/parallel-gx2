#ifndef AX_DSP_H
#define AX_DSP_H

/* AX's voice mixing: the decoding of a voice's samples (ADPCM, PCM16 and
 * PCM8, with no, linear or tap sample rate conversion), its volume
 * envelope, biquad and low pass filters, its mix into the TV and DRC buses
 * and the merging of the buses into the output (C89). The voice is the
 * guest's internal shadow copy (AXVPBInternal_t, 0x2C0 bytes, big-endian),
 * its samples in guest memory from base. */

#include <stdint.h>
#include <retro_common_api.h>

RETRO_BEGIN_DECLS

#define AXD_SAMPLES_MAX 144
#define AXD_TV_CHANNELS 6
#define AXD_DRC_CHANNELS 4
#define AXD_BUSES 4

/* count (to AXD_SAMPLES_MAX) samples of the voice into out (16 bits << 8)
 * by its filter mode and format, zeros for a mode or format there is none
 * for; vpb is the voice's AXVPB (its ADPCM samples, loop and end), base the
 * guest's memory. Nonzero (and zeros) where the sample rate would take more
 * ADPCM samples than the decoder holds. */
int axd_decode(uint8_t *voice, const uint8_t *vpb, uint8_t *base,
      float *out, int32_t count);
/* the volume envelope; sndcore2 clamps to the 16-bit range << 8 */
void axd_envelope(uint8_t *voice, float *data, int32_t count, int sndcore2);
void axd_biquad(uint8_t *voice, float *data, int32_t count);
void axd_lowpass(uint8_t *voice, float *data, int32_t count);
/* the voice's samples into the TV buses (AXD_BUSES x AXD_TV_CHANNELS runs of
 * per_frame) and DRC buses (AXD_BUSES x AXD_DRC_CHANNELS) */
void axd_mix_buses(uint8_t *voice, const float *data, int32_t count,
      int32_t per_frame, float *tv, float *drc);
/* all of it for one voice, data AXD_SAMPLES_MAX floats of scratch; what
 * axd_decode returns */
int axd_voice(uint8_t *voice, const uint8_t *vpb, uint8_t *base,
      float *data, int32_t count, int sndcore2, float *tv, float *drc);
/* a bus into the big-endian output at a volume, moved by delta a sample */
void axd_merge_bus(const float *in, uint32_t *out_be, int32_t count,
      uint16_t *volume, int16_t delta);
/* a bus into an AUX input buffer (big-endian, >> 8), and an AUX output
 * back into a bus at a volume */
void axd_aux_store(const float *in, uint32_t *out_be, int32_t count);
void axd_aux_mix(const uint32_t *in_be, float *out, int32_t count,
      uint16_t volume);

RETRO_END_DECLS

#endif
