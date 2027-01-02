#ifndef SND_MIX_H
#define SND_MIX_H

/* snd_user's MIX library (C89): a voice's channel of input level, the
 * TV's, DRC's and remotes' pan, fader, aux sends and LFE, their pans and
 * volumes in dB tenths, and the device mixes and volume envelope made of
 * them. The AX calls that take what it makes are the caller's. */

#include <stdint.h>
#include <retro_common_api.h>

RETRO_BEGIN_DECLS

#define MIX_VOICES 96

#define MIX_DEV_TV  0
#define MIX_DEV_DRC 1
#define MIX_DEV_RMT 2

#define MIX_MONO       0
#define MIX_STEREO     1
#define MIX_SURROUND   2
#define MIX_DPL2       3
#define MIX_SURROUND6  4

/* what mix_set_device_sound_mode changed and found */
#define MIX_SET_TV      1
#define MIX_SET_DRC     2
#define MIX_SET_INVALID 4
#define MIX_SET_NODEV   8

/* mix_set's parameters */
#define MIX_FADER 0
#define MIX_PAN   1
#define MIX_SPAN  2
#define MIX_LFE   3
#define MIX_AUX   4

typedef struct
{
   uint16_t volume;
   uint16_t target;
} mix_vol_t;

typedef struct
{
   int16_t aux[3];
   int16_t pan;
   int16_t span;
   int16_t fader;
   int16_t lfe;
} mix_ctl_t;

typedef struct
{
   uint32_t voice; /* the AXVPB's guest address, 0 for none */
   uint32_t update_mode;
   int16_t input_level;
   mix_vol_t volume;
   mix_ctl_t tv_control;
   int16_t tv_channels[6];
   mix_vol_t tv_volume[4][6];
   uint32_t tv_mode;
   mix_ctl_t drc_control[2];
   int16_t drc_channels[2][4];
   mix_vol_t drc_volume[2][4][4];
   uint32_t drc_mode[2];
   mix_ctl_t rmt_control[4];
   int16_t rmt_channels[4][1];
   mix_vol_t rmt_volume[4][4][1];
   uint32_t rmt_mode[4];
} mix_channel_t;

typedef struct
{
   int initialized;
   uint32_t tv_sound;
   uint32_t drc_sound;
   uint32_t rmt_sound;
   int32_t max_voices;
   mix_channel_t channel[MIX_VOICES];
} mix_state_t;

mix_state_t *mix_state(void);

/* dB tenths to a volume (0x8000 at 0) */
uint32_t mix_translate(int32_t db);
void mix_reset(mix_channel_t *ch);
void mix_reset_tv(mix_channel_t *ch);
void mix_reset_drc(mix_channel_t *ch, int index);
void mix_reset_rmt(mix_channel_t *ch, int index);
/* a device's channel pans of its control, by its sound mode */
void mix_pan(const mix_ctl_t *control, int device, int16_t *channels);

/* 1 the first time, 0 after */
int mix_init(void);
/* 1 where the mode was not one there is (taken as stereo) */
int mix_set_sound_mode(uint32_t mode);
/* MIX_SET_* */
int mix_set_device_sound_mode(uint32_t device, uint32_t mode);
/* a channel's pans and volumes of what mix_set_device_sound_mode changed */
void mix_apply_sound_mode(mix_channel_t *ch, int changed);

void mix_assign(mix_channel_t *ch, uint32_t voice);
void mix_init_input(mix_channel_t *ch, uint32_t input, uint32_t mode);
void mix_init_channel(mix_channel_t *ch, uint32_t voice, uint32_t flags,
      int32_t input, int32_t aux1, int32_t aux2, int32_t aux3, int32_t pan,
      int32_t span, int32_t fader);
void mix_drc_init(mix_channel_t *ch, uint32_t flags, int32_t aux,
      int32_t pan, int32_t fader);
void mix_set_input(mix_channel_t *ch, int32_t input);
/* control: the guest's MixControl (aux[3], pan, span, fader, lfe,
 * big-endian); 1 where the TV's mix wants updating, 0, or -1 for no such
 * device or index */
int mix_init_device(mix_channel_t *ch, uint32_t voice, uint32_t device,
      uint32_t index, const uint8_t *control, uint32_t mode);
/* one of a device's MIX_* parameters (aux, the aux bus); 1 where it
 * changed, 0, -1 for no such device, index or bus, -2 for an LFE not the
 * TV's */
int mix_set(mix_channel_t *ch, uint32_t device, uint32_t index, int which,
      uint32_t aux, int32_t value);

/* the TV's device mix of its volumes, ramped over samples: 6 channels of 4
 * buses of big-endian volume and delta into mix; 1 where there is one to
 * set */
int mix_update_tv(mix_channel_t *ch, int32_t samples, uint8_t *mix);
/* the input level's volume envelope (big-endian volume and delta) into ve;
 * 1 where there is one to set */
int mix_update_ve(mix_channel_t *ch, int32_t samples, uint8_t *ve);

RETRO_END_DECLS

#endif
