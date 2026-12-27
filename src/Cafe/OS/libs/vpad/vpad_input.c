/* A GamePad sample's buttons and touch position (vpad_input.h). C89. */

#include "vpad_input.h"

#define AXIS_PUSH 0.5f
#define AXIS_HOLD 0.1f

static uint32_t stick(uint32_t last, float x, float y, uint32_t left,
      uint32_t right, uint32_t down, uint32_t up)
{
   uint32_t b = 0;
   if (x <= -AXIS_PUSH || ((last & left) && x <= -AXIS_HOLD))
      b |= left;
   else if (x >= AXIS_PUSH || ((last & right) && x >= AXIS_HOLD))
      b |= right;
   if (y <= -AXIS_PUSH || ((last & down) && y <= -AXIS_HOLD))
      b |= down;
   else if (y >= AXIS_PUSH || ((last & up) && y >= AXIS_HOLD))
      b |= up;
   return b;
}

void vpad_buttons_step(vpad_buttons_t *s, uint32_t held, float lx, float ly,
      float rx, float ry, int32_t delay_ms, int32_t pulse_ms, uint64_t now,
      vpad_sample_t *out)
{
   uint32_t hold = held;
   hold |= stick(s->last_hold, lx, ly, VPAD_BTN_STICK_L_LEFT,
         VPAD_BTN_STICK_L_RIGHT, VPAD_BTN_STICK_L_DOWN, VPAD_BTN_STICK_L_UP);
   hold |= stick(s->last_hold, rx, ry, VPAD_BTN_STICK_R_LEFT,
         VPAD_BTN_STICK_R_RIGHT, VPAD_BTN_STICK_R_DOWN, VPAD_BTN_STICK_R_UP);
   if (hold != s->last_hold)
      s->last_change = s->last_pulse = now;
   out->hold    = hold;
   if (pulse_ms > 0 && hold
         && s->last_change + (uint64_t)(delay_ms > 0 ? delay_ms : 0) * 1000 <= now
         && s->last_pulse + (uint64_t)pulse_ms * 1000 < now)
   {
      s->last_pulse = now;
      out->hold |= VPAD_BTN_REPEAT;
   }
   out->release = s->last_hold & ~hold;
   out->trig    = ~s->last_hold & hold;
   s->last_hold = hold;
}

void vpad_tp_to_screen(int32_t x, int32_t y, int32_t width, int32_t height,
      int32_t *out_x, int32_t *out_y)
{
   x -= 92;
   y  = (int32_t)(4095.0 - y - 254);
   if (x < 0)
      x = 0;
   if (y < 0)
      y = 0;
   *out_x = (int32_t)(((double)x / 3883.0) * (double)width);
   *out_y = (int32_t)(((double)y / 3694.0) * (double)height);
}
