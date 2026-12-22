/* The frontend's temporal upscaler: request, jitter, scene and draw
 * matching (upscaler.h). C89. */

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include <retro_atomic.h>

#include "upscaler.h"

/* Draws a frame matched at most; past this a frame's draws stand still */
#define UPSCALER_MAX_DRAWS   8192u
/* Twice that, a power of two: the tables' places */
#define UPSCALER_TABLE       16384u
/* Depth targets a frame is counted over */
#define UPSCALER_TARGETS     16u

struct upscaler_slot
{
   uint64_t signature;
   uint32_t ordinal;
   uint32_t stamp;   /* the frame it is for; another frame's is empty */
   uint32_t value;
};

struct upscaler_draw
{
   uint64_t signature;
   uint32_t first;
   uint32_t vertices;
};

struct upscaler_target
{
   uint64_t id;
   unsigned width;
   unsigned height;
   uint32_t draws;
};

/* A triple buffer from one thread to another: the writer fills its slot
 * and swaps it in as the newest, the reader swaps the newest out for the
 * slot it read before. Slots go hand to hand through @middle (a slot's
 * index, and 4 where it is new), never two threads at one. */
struct upscaler_triple
{
   retro_atomic_int_t middle;
   int back;    /* the writer's */
   int front;   /* the reader's */
};

static void triple_init(struct upscaler_triple *t)
{
   retro_atomic_store_release_int(&t->middle, 1);
   t->back = 0;
   t->front = 2;
}

/* the writer's slot, after it is filled: the newest */
static void triple_publish(struct upscaler_triple *t)
{
   t->back = retro_atomic_exchange_int(&t->middle, t->back | 4) & 3;
}

/* the reader's: true with @front the newest where one came since */
static bool triple_take(struct upscaler_triple *t)
{
   if (!(retro_atomic_load_acquire_int(&t->middle) & 4))
      return false;
   t->front = retro_atomic_exchange_int(&t->middle, t->front) & 3;
   return true;
}

struct upscaler_polled
{
   struct retro_hw_upscaler_request request;
   bool requested;
   bool restart;
};

static const struct retro_hw_render_upscaler_interface *s_iface;
/* the request, the frontend's thread to the drawing one */
static struct upscaler_polled s_polled[3];
static struct upscaler_triple s_polled_tb;
/* the inputs, the drawing thread to the frontend's */
static struct retro_hw_upscaler_inputs s_made[3];
static struct upscaler_triple s_made_tb;
/* the drawing thread's */
static struct retro_hw_upscaler_request s_request;
static bool s_requested;
static unsigned s_jitter_index;
static bool s_reset_pending = true;
/* the frontend's thread's */
static double s_elapsed_ms;
static bool s_frames_shown;
static bool s_restart;

/* the scene: this frame's (chosen at the end of the one before), the
 * targets this frame drew into, and the picture's size */
static uint64_t s_scene;
static struct upscaler_target s_targets[UPSCALER_TARGETS];
static unsigned s_target_count;
static unsigned s_scan_width, s_scan_height;

/* the draws: the frame before's (kept) and this one's (next), the tables
 * that find them, and the history's halves */
static struct upscaler_draw *s_kept, *s_next;
static uint32_t s_kept_count, s_next_count;
static struct upscaler_slot *s_kept_table, *s_seen_table;
static uint32_t s_stamp = 1;
static uint32_t s_history_half_places;
static uint32_t s_history_used;
static unsigned s_half;

static void upscaler_free_tables(void)
{
   free(s_kept);
   free(s_next);
   free(s_kept_table);
   free(s_seen_table);
   s_kept = s_next = NULL;
   s_kept_table = s_seen_table = NULL;
   s_kept_count = s_next_count = 0;
}

void upscaler_set_interface(const struct retro_hw_render_upscaler_interface *iface)
{
   s_iface = iface;
   s_requested = false;
   memset(&s_request, 0, sizeof(s_request));
   memset(s_polled, 0, sizeof(s_polled));
   triple_init(&s_polled_tb);
   triple_init(&s_made_tb);
   upscaler_free_tables();
   if (iface)
   {
      /* (made as the context is, never during play) */
      s_kept = (struct upscaler_draw *)calloc(UPSCALER_MAX_DRAWS, sizeof(*s_kept));
      s_next = (struct upscaler_draw *)calloc(UPSCALER_MAX_DRAWS, sizeof(*s_next));
      s_kept_table = (struct upscaler_slot *)calloc(UPSCALER_TABLE, sizeof(*s_kept_table));
      s_seen_table = (struct upscaler_slot *)calloc(UPSCALER_TABLE, sizeof(*s_seen_table));
      if (!s_kept || !s_next || !s_kept_table || !s_seen_table)
      {
         upscaler_free_tables();
         s_iface = NULL;
      }
   }
   s_scene = 0;
   s_target_count = 0;
   upscaler_reset();
}

bool upscaler_available(void)
{
   return s_iface != NULL;
}

bool upscaler_poll(void)
{
   struct upscaler_polled *p;
   if (!s_iface)
      return false;
   p = &s_polled[s_polled_tb.back];
   memset(p, 0, sizeof(*p));
   p->requested = s_iface->get_request(s_iface->handle, &p->request)
         && p->request.output_width && p->request.output_height;
   p->restart = s_restart;
   s_restart = false;
   triple_publish(&s_polled_tb);
   return p->requested;
}

bool upscaler_begin_frame(void)
{
   const struct upscaler_polled *p;
   bool was = s_requested;
   if (!s_iface || !triple_take(&s_polled_tb))
      return s_requested;
   p = &s_polled[s_polled_tb.front];
   if (p->restart)
      upscaler_reset();
   s_requested = p->requested;
   if (s_requested)
   {
      if (p->request.output_width != s_request.output_width || p->request.output_height != s_request.output_height)
         upscaler_reset();
      s_request = p->request;
   }
   if (s_requested != was)
      upscaler_reset();
   return s_requested;
}

bool upscaler_active(void)
{
   return s_requested;
}

void upscaler_output_size(unsigned *width, unsigned *height)
{
   *width = s_requested ? s_request.output_width : 0;
   *height = s_requested ? s_request.output_height : 0;
}

void upscaler_render_size(unsigned *width, unsigned *height)
{
   *width = s_requested ? s_request.render_width : 0;
   *height = s_requested ? s_request.render_height : 0;
}

float upscaler_mip_bias(void)
{
   return s_requested ? s_request.mip_bias : 0.f;
}

/* Halton (2, 3), the sequence the upscalers' own samples use, over the
 * phase the ratio of the sizes wants: at least 8 frames of it */
static float halton(unsigned index, unsigned base)
{
   float r = 0.f, f = 1.f;
   for (index++; index > 0; index /= base)
   {
      f /= (float)base;
      r += f * (float)(index % base);
   }
   return r;
}

static unsigned jitter_phase(void)
{
   float ratio;
   unsigned phase;
   if (!s_requested || !s_scan_width)
      return 8;
   ratio = (float)s_request.output_width / (float)s_scan_width;
   phase = (unsigned)ceil(8.f * ratio * ratio);
   return phase < 8 ? 8 : phase > 64 ? 64 : phase;
}

void upscaler_jitter(float *x, float *y)
{
   unsigned i;
   if (!s_requested)
   {
      *x = *y = 0.f;
      return;
   }
   i = s_jitter_index % jitter_phase();
   *x = halton(i, 2) - 0.5f;
   *y = halton(i, 3) - 0.5f;
}

/* ------------------------------------------------------------------ */
/* The scene                                                           */
/* ------------------------------------------------------------------ */

bool upscaler_scene_draw(uint64_t depth_target, unsigned width, unsigned height)
{
   unsigned i;
   if (!s_requested || !depth_target)
      return false;
   for (i = 0; i < s_target_count; i++)
      if (s_targets[i].id == depth_target)
         break;
   if (i == s_target_count && i < UPSCALER_TARGETS)
   {
      s_targets[i].id = depth_target;
      s_targets[i].width = width;
      s_targets[i].height = height;
      s_targets[i].draws = 0;
      s_target_count++;
   }
   if (i < s_target_count)
      s_targets[i].draws++;
   return depth_target == s_scene;
}

void upscaler_scanned_out(unsigned width, unsigned height)
{
   s_scan_width = width;
   s_scan_height = height;
}

uint64_t upscaler_scene(void)
{
   return s_scene;
}

/* The target most drawn into of the picture's size: the next frame's
 * scene. True when it is another than this frame's. */
static bool choose_scene(void)
{
   uint32_t most = 0;
   uint64_t scene = 0;
   unsigned i;
   for (i = 0; i < s_target_count; i++)
   {
      const struct upscaler_target *t = &s_targets[i];
      if (t->width != s_scan_width || t->height != s_scan_height)
         continue;
      if (t->draws >= most)
      {
         most = t->draws;
         scene = t->id;
      }
   }
   s_target_count = 0;
   if (scene == s_scene)
      return false;
   s_scene = scene;
   return true;
}

/* ------------------------------------------------------------------ */
/* The draws                                                           */
/* ------------------------------------------------------------------ */

static uint32_t slot_hash(uint64_t signature, uint32_t ordinal)
{
   uint64_t h = (signature ^ ((uint64_t)ordinal * 0x9E3779B97F4A7C15ull)) * 0xD6E8FEB86659FD93ull;
   return (uint32_t)(h >> 32) & (UPSCALER_TABLE - 1);
}

/* @signature, @ordinal's place in @table for @stamp, made if it has none */
static struct upscaler_slot *slot_get(struct upscaler_slot *table, uint32_t stamp, uint64_t signature, uint32_t ordinal)
{
   uint32_t i = slot_hash(signature, ordinal);
   while (table[i].stamp == stamp && (table[i].signature != signature || table[i].ordinal != ordinal))
      i = (i + 1) & (UPSCALER_TABLE - 1);
   if (table[i].stamp != stamp)
   {
      table[i].stamp = stamp;
      table[i].signature = signature;
      table[i].ordinal = ordinal;
      table[i].value = 0;
   }
   return &table[i];
}

static const struct upscaler_slot *slot_find(const struct upscaler_slot *table, uint32_t stamp, uint64_t signature, uint32_t ordinal)
{
   uint32_t i;
   for (i = slot_hash(signature, ordinal); table[i].stamp == stamp; i = (i + 1) & (UPSCALER_TABLE - 1))
      if (table[i].signature == signature && table[i].ordinal == ordinal)
         return &table[i];
   return NULL;
}

void upscaler_set_history(uint32_t places)
{
   s_history_half_places = places / 2;
   upscaler_reset();
}

unsigned upscaler_history_half(void)
{
   return s_half;
}

bool upscaler_draw(uint64_t signature, uint32_t vertices, uint32_t *first, int32_t *prev)
{
   struct upscaler_slot *seen;
   const struct upscaler_slot *kept;
   struct upscaler_draw *d;
   uint32_t ordinal;
   *prev = -1;
   *first = 0;
   if (!s_requested || !s_next || !vertices || s_next_count >= UPSCALER_MAX_DRAWS
         || vertices > s_history_half_places - s_history_used)
      return false;
   seen = slot_get(s_seen_table, s_stamp, signature, 0xFFFFFFFFu);
   ordinal = seen->value++;
   *first = s_half * s_history_half_places + s_history_used;
   s_history_used += vertices;
   d = &s_next[s_next_count++];
   d->signature = signature;
   d->first = *first;
   d->vertices = vertices;
   kept = s_kept_count ? slot_find(s_kept_table, s_stamp, signature, ordinal) : NULL;
   if (kept && s_kept[kept->value].vertices == vertices)
      *prev = (int32_t)s_kept[kept->value].first;
   return true;
}

/* This frame's draws become the frame before's, found by signature and
 * ordinal under the next frame's stamp */
static void keep_draws(void)
{
   struct upscaler_draw *t;
   uint32_t i, stamp = s_stamp + 1;
   if (stamp == 0)
   {
      /* (after four billion frames: every place emptied) */
      memset(s_kept_table, 0, UPSCALER_TABLE * sizeof(*s_kept_table));
      memset(s_seen_table, 0, UPSCALER_TABLE * sizeof(*s_seen_table));
      stamp = 1;
   }
   t = s_kept;
   s_kept = s_next;
   s_next = t;
   s_kept_count = s_next_count;
   s_next_count = 0;
   for (i = 0; i < s_kept_count; i++)
   {
      struct upscaler_slot *seen = slot_get(s_seen_table, stamp, s_kept[i].signature, 0xFFFFFFFFu);
      slot_get(s_kept_table, stamp, s_kept[i].signature, seen->value++)->value = i;
   }
   /* (the ordinals counted again from none for the frame itself) */
   for (i = 0; i < s_kept_count; i++)
      slot_get(s_seen_table, stamp, s_kept[i].signature, 0xFFFFFFFFu)->value = 0;
   s_stamp = stamp;
   s_history_used = 0;
   s_half ^= 1;
}

/* ------------------------------------------------------------------ */
/* The frame                                                           */
/* ------------------------------------------------------------------ */

void upscaler_end_frame(void)
{
   bool changed;
   if (!s_iface)
      return;
   changed = choose_scene();
   if (s_kept)
      keep_draws();
   if (changed)
   {
      /* another scene: nothing of this frame comes before the next */
      s_reset_pending = true;
      s_kept_count = 0;
   }
   s_jitter_index++;
}

void upscaler_submit(const struct retro_hw_upscaler_image *motion_vectors,
      const struct retro_hw_upscaler_image *depth, unsigned flags)
{
   struct retro_hw_upscaler_inputs *in;
   if (!s_iface || !s_requested)
   {
      upscaler_end_frame();
      return;
   }
   in = &s_made[s_made_tb.back];
   memset(in, 0, sizeof(*in));
   in->flags = flags | (s_reset_pending ? RETRO_HW_UPSCALER_RESET : 0);
   in->motion_vectors = *motion_vectors;
   in->depth = *depth;
   upscaler_jitter(&in->jitter_x, &in->jitter_y);
   in->mv_scale_x = 1.f;
   in->mv_scale_y = 1.f;
   in->pre_exposure = 1.f;
   in->exposure_scale = 1.f;
   triple_publish(&s_made_tb);
   s_reset_pending = false;
   upscaler_end_frame();
}

void upscaler_hand_over(void)
{
   struct retro_hw_upscaler_inputs *in;
   if (!s_iface)
      return;
   if (!triple_take(&s_made_tb))
   {
      s_iface->set_inputs(s_iface->handle, NULL);
      return;
   }
   in = &s_made[s_made_tb.front];
   in->frame_time_ms = !s_frames_shown ? 1000.f / 60.f : (float)s_elapsed_ms;
   s_elapsed_ms = 0.0;
   s_iface->set_inputs(s_iface->handle, in);
}

void upscaler_frame_shown(double hz)
{
   s_frames_shown = true;
   if (hz > 0.0)
      s_elapsed_ms += 1000.0 / hz;
   /* (none handed over for a second: unknown, as after no picture) */
   if (s_elapsed_ms > 1000.0)
      s_elapsed_ms = 0.0;
}

void upscaler_restart(void)
{
   s_restart = true;
}

void upscaler_reset(void)
{
   /* (the frame being drawn matches nothing of the one before) */
   s_reset_pending = true;
   s_jitter_index = 0;
   s_kept_count = 0;
}
