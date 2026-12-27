#ifndef INPUT_PAD_BUTTONS_H
#define INPUT_PAD_BUTTONS_H

/* A pad's buttons from one read to the next, for the GamePad's VPADRead
 * and the Wii Remote's and Pro Controller's KPADRead: the repeat flag once
 * a hold has lasted the delay and then every pulse, and what was pressed
 * and let go since the last read (the flag is not a button held). C89. */

#include <stdint.h>
#include <retro_common_api.h>

RETRO_BEGIN_DECLS

typedef struct
{
   uint32_t last_hold;
   uint64_t last_change; /* microseconds */
   uint64_t last_pulse;
} pad_buttons_t;

typedef struct
{
   uint32_t hold;
   uint32_t trig;
   uint32_t release;
} pad_sample_t;

/* the read of the buttons held at now (microseconds), repeat the flag set
 * in out->hold on a repeat; a pulse of 0 or less is no repeat, the delay
 * and pulse in milliseconds */
void pad_buttons_step(pad_buttons_t *s, uint32_t hold, uint32_t repeat,
      int32_t delay_ms, int32_t pulse_ms, uint64_t now, pad_sample_t *out);

/* a delay or pulse in seconds, as the guest gives it, in milliseconds */
int32_t pad_repeat_ms(float seconds);

RETRO_END_DECLS

#endif
