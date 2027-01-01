#ifndef GX2_SYNC_H
#define GX2_SYNC_H

/* GX2's init arguments, cache invalidation and context state restore, the
 * words they read and write (C89). */

#include <stdint.h>
#include <retro_common_api.h>

RETRO_BEGIN_DECLS

/* the most words of init arguments read: past them the list has no end */
#define GX2M_INIT_ARGS_MAX 256

/* GX2Init's argument list (big-endian words, ended by 0): the command pool's
 * base and size where given (left as they are where not); the words read,
 * GX2M_INIT_ARGS_MAX for a list with no end within them; an unknown
 * argument's id is left in *unknown (0 for none) */
uint32_t gx2m_init_args(const uint8_t *args, uint32_t *pool_base,
      uint32_t *pool_size, uint32_t *unknown);

/* the SURFACE_SYNC coherence control of GX2Invalidate's flags, without the
 * engine bit; 0 for no GPU cache to invalidate */
uint32_t gx2m_coher(uint32_t flags);
/* the size in 256-byte units the sync takes: all for 0xFFFFFFFF */
uint32_t gx2m_sync_units(uint32_t size);

/* the most words gx2ctx_restore_words writes */
#define GX2CTX_RESTORE_MAX 192
/* the bytes of the hardware context state (the shadowed register areas) */
uint32_t gx2ctx_state_size(void);
/* the byte offset of register area 0..5 (config, context, ALU constants,
 * loop constants, resources, samplers) in the hardware context state */
uint32_t gx2ctx_area_offset(uint32_t area);
/* the context control and the register loads that restore a context state
 * whose six areas sit at the physical addresses phys[0..5], as words the
 * command buffer takes (host order); their count */
uint32_t gx2ctx_restore_words(uint32_t *out, const uint32_t *phys);

RETRO_END_DECLS

#endif
