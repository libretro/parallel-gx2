/* The frontend's temporal upscaler (RETRO_ENVIRONMENT_GET_HW_RENDER_UPSCALER_INTERFACE)
 * for any renderer that can feed it (Vulkan, Direct3D 12): whether a
 * request stands, the jitter a frame is drawn under, which depth target is
 * the frame's scene, the draws of the frame before that each draw matches,
 * and the frame's inputs handed over beside its picture. C89.
 *
 * A Wii U game places its vertices in its own vertex shaders, so where a
 * vertex was a frame before is not known on the CPU (as on the PlayStation,
 * the Dreamcast or the N64's HLE). The renderer keeps each scene draw's clip
 * positions in a history buffer; a draw is matched with the draw of the frame
 * before that had the same signature (its shaders, buffers and counts) and
 * came as often before it in its frame, and its motion vectors are read
 * against the positions that draw left. A draw without a match stands still.
 *
 * The scene is the depth target most drawn into among those the size of the
 * picture scanned out: its draws are jittered (the viewport moved by the
 * frame's sub-pixel offset) and given motion vectors, the next frame's by
 * this frame's choice. Everything else - post-processing, the HUD - is drawn
 * as it always is.
 *
 * Two threads: the frontend's (upscaler_set_interface, _poll, _hand_over,
 * _frame_shown) and the one that draws (everything else). The request goes
 * from the one to the other and the frame's inputs back through triple
 * buffers, no lock. */

#ifndef CEMU_UPSCALER_H
#define CEMU_UPSCALER_H

#include <stdint.h>
#include <boolean.h>
#include <libretro.h>

#ifdef __cplusplus
extern "C" {
#endif

/* The interface the frontend answered with, or NULL when the context went
 * or it has none: nothing below does anything then */
void upscaler_set_interface(const struct retro_hw_render_upscaler_interface *iface);
/* Whether the frontend has an upscaler at all: what is kept for it (a
 * vertex shader's SPIR-V) is kept only then */
bool upscaler_available(void);

/* The frontend's thread, once a frame: the frontend's request, for the
 * frames drawn after it. True when one stands. */
bool upscaler_poll(void);
/* The drawing thread, as it begins a frame: the request polled last, which
 * the frame is drawn for. True when one stands. */
bool upscaler_begin_frame(void);
bool upscaler_active(void);
/* The request's sizes, 0 without one */
void upscaler_output_size(unsigned *width, unsigned *height);
void upscaler_render_size(unsigned *width, unsigned *height);
float upscaler_mip_bias(void);

/* This frame's jitter, in pixels of the render (x right, y down), each in
 * [-0.5, 0.5); 0, 0 without a request */
void upscaler_jitter(float *x, float *y);

/* ---- the scene ---- */
/* A draw into @depth_target (an identity the renderer picks, 0 for none),
 * of @width x @height: counted towards this frame's choice of scene. True
 * when it is the scene by the choice made at the end of the frame before:
 * the draw is jittered and gets motion vectors. */
bool upscaler_scene_draw(uint64_t depth_target, unsigned width, unsigned height);
/* The size of the picture scanned out this frame: the scene is chosen among
 * the targets of this size */
void upscaler_scanned_out(unsigned width, unsigned height);
/* The scene chosen for the next frame (0 for none), at the end of this one */
uint64_t upscaler_scene(void);

/* ---- the draws ---- */
/* A scene draw's place in the history: @signature what it draws (its
 * shaders, buffers, counts), @vertices how many places its vertices take
 * (the vertices of an instance times its instances). Returns where this
 * draw's positions go (@first), and in @prev where the matched draw's of the
 * frame before are, or -1 when it has none (it stands still). False when the
 * frame's history is full (the draw gets no motion vectors). */
bool upscaler_draw(uint64_t signature, uint32_t vertices, uint32_t *first, int32_t *prev);
/* The history's size in places, as the renderer made it */
void upscaler_set_history(uint32_t places);
/* Which half of the history this frame writes (0 or 1); the other is the
 * frame before's */
unsigned upscaler_history_half(void);

/* ---- the frame ---- */
/* The frame's inputs, as its picture is made: the motion vectors (two
 * floats a pixel, in pixels of the render, from each pixel to where it was)
 * and the depth of the scene, both the size of the picture, in the API's
 * handles. @flags are RETRO_HW_UPSCALER_*; the frame's jitter and a reset are
 * added here. Ends the frame: the jitter advances, the scene is chosen, the
 * draws become the frame before's. The frontend has them at the next
 * upscaler_hand_over(). */
void upscaler_submit(const struct retro_hw_upscaler_image *motion_vectors,
      const struct retro_hw_upscaler_image *depth, unsigned flags);
/* A frame without inputs (no scene, the upscaler not taking it) ends too */
void upscaler_end_frame(void);

/* The frontend's thread, before it hands the picture over (set_image,
 * video_cb): the newest frame's inputs, if one came since; with none, the
 * picture goes without. Valid until the next call. */
void upscaler_hand_over(void);

/* The frontend's thread, once a frame: the rate frames are shown at. The
 * time handed over with a picture is that since the picture before. */
void upscaler_frame_shown(double hz);

/* The drawing thread: the next frame does not follow this one (a new
 * title, a size change): the upscaler starts its history over */
void upscaler_reset(void);
/* The same, asked on the frontend's thread (a state load): taken with the
 * next poll */
void upscaler_restart(void);

#ifdef __cplusplus
}
#endif

#endif
