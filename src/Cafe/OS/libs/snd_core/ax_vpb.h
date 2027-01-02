#ifndef AX_VPB_H
#define AX_VPB_H

/* AX's voice parameters (C89): what the AXSetVoice* and AXGetVoice* calls
 * write into a voice's AXVPB (vpb, 0x58 bytes) and its internal copy for the
 * mixer (in, AXVPBInternal_t, 0x2C0 bytes), both big-endian, and the sync
 * flags they raise. Those that return 1 want the voice protected. */

#include <stdint.h>
#include <retro_common_api.h>

RETRO_BEGIN_DECLS

#define AXV_VOICES 96

#define AXV_CURRENT 0
#define AXV_LOOP    1
#define AXV_END     2

/* 0, else -1 (no such device) or -2 (no such index) */
int axv_valid_device(int32_t device, int32_t index);
/* mix: the device's channels x 4 buses of volume and delta; 0 or
 * axv_valid_device's error */
int axv_device_mix(uint8_t *vpb, uint8_t *in, int32_t device, int32_t index,
      const uint8_t *mix);
int axv_state(uint8_t *vpb, uint8_t *in, int32_t state);
int axv_running(const uint8_t *in);
void axv_type(uint8_t *vpb, uint8_t *in, uint32_t type);
void axv_adpcm(uint8_t *vpb, uint8_t *in, const uint8_t *adpcm);
void axv_adpcm_loop(uint8_t *vpb, uint8_t *in, const uint8_t *loop);
void axv_src(uint8_t *vpb, uint8_t *in, const uint8_t *src);
/* 0, or -1 for a type there is none of (the filter mode as it was) */
int axv_src_type(uint8_t *vpb, uint8_t *in, uint32_t type);
/* 1 where the ratio changed */
int axv_src_ratio(uint8_t *vpb, uint8_t *in, float ratio);
void axv_ve(uint8_t *vpb, uint8_t *in, const uint8_t *ve);
void axv_lpf(uint8_t *vpb, uint8_t *in, const uint8_t *lpf);
void axv_lpf_coefs(uint8_t *vpb, uint8_t *in, uint32_t a0, uint32_t b0);
void axv_biquad(uint8_t *vpb, uint8_t *in, const uint8_t *biquad);
void axv_biquad_coefs(uint8_t *vpb, uint8_t *in, uint32_t b0, uint32_t b1,
      uint32_t b2, uint32_t a1, uint32_t a2);
/* pb an AXPBOFFSET_t (0x14 bytes) into the voice; base the samples'
 * physical address. 1, or 0 for a format there is none of (the AXVPB's
 * offsets taken, the mixer's left) */
int axv_set_offsets(uint8_t *vpb, uint8_t *in, const uint8_t *pb,
      uint32_t base);
/* the voice's offsets, counted from base, into pb */
void axv_get_offsets(const uint8_t *vpb, const uint8_t *in, uint8_t *pb,
      uint32_t base);
/* one of the offsets (AXV_CURRENT, AXV_LOOP, AXV_END) */
void axv_set_offset(uint8_t *vpb, uint8_t *in, int which, uint32_t offset,
      uint32_t base);
void axv_loop(uint8_t *vpb, uint8_t *in, uint32_t state);
/* the loops the voice index has made, from the frame's samples */
void axv_loop_reset(uint32_t index);
int32_t axv_loop_count(const uint8_t *in, uint32_t index, uint32_t per_frame);

RETRO_END_DECLS

#endif
