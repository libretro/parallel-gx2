#ifndef VPAD_INPUT_H
#define VPAD_INPUT_H

/* A GamePad sample's buttons as VPADRead gives them: the sticks' directions
 * as buttons (pushed past half way, held to a tenth), then the repeat and
 * what was pressed and let go as pad_buttons.c has them; and the touch
 * panel's raw position on a resolution. C89. */

#include <stdint.h>
#include <retro_common_api.h>

#include "input/pad_buttons.h"

RETRO_BEGIN_DECLS

#define VPAD_BTN_STICK_L_UP    0x10000000u
#define VPAD_BTN_STICK_L_DOWN  0x08000000u
#define VPAD_BTN_STICK_L_LEFT  0x40000000u
#define VPAD_BTN_STICK_L_RIGHT 0x20000000u
#define VPAD_BTN_STICK_R_UP    0x01000000u
#define VPAD_BTN_STICK_R_DOWN  0x00800000u
#define VPAD_BTN_STICK_R_LEFT  0x04000000u
#define VPAD_BTN_STICK_R_RIGHT 0x02000000u
#define VPAD_BTN_REPEAT        0x80000000u

typedef pad_buttons_t vpad_buttons_t;
typedef pad_sample_t vpad_sample_t;

/* the sample from the buttons held and the sticks (-1 to 1, up and right
 * positive) at now (microseconds); a pulse of 0 is no repeat, the delay and
 * pulse in milliseconds */
void vpad_buttons_step(vpad_buttons_t *s, uint32_t held, float lx, float ly,
      float rx, float ry, int32_t delay_ms, int32_t pulse_ms, uint64_t now,
      vpad_sample_t *out);

/* the panel's raw position (0 to 4095, y up) on a width by height screen */
void vpad_tp_to_screen(int32_t x, int32_t y, int32_t width, int32_t height,
      int32_t *out_x, int32_t *out_y);

RETRO_END_DECLS

#endif
