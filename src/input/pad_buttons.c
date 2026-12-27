/* A pad's buttons from one read to the next (pad_buttons.h). C89. */

#include "pad_buttons.h"

void pad_buttons_step(pad_buttons_t *s, uint32_t hold, uint32_t repeat,
      int32_t delay_ms, int32_t pulse_ms, uint64_t now, pad_sample_t *out)
{
   if (hold != s->last_hold)
      s->last_change = s->last_pulse = now;
   out->hold = hold;
   if (pulse_ms > 0 && hold
         && s->last_change + (uint64_t)(delay_ms > 0 ? delay_ms : 0) * 1000 <= now
         && s->last_pulse + (uint64_t)pulse_ms * 1000 < now)
   {
      s->last_pulse = now;
      out->hold |= repeat;
   }
   out->release = s->last_hold & ~hold;
   out->trig    = ~s->last_hold & hold;
   s->last_hold = hold;
}

int32_t pad_repeat_ms(float seconds)
{
   if (!(seconds > 0.0f))
      return 0;
   if (seconds > 2000000.0f)
      return 2000000000;
   return (int32_t)(seconds * 1000.0f + 0.5f);
}
