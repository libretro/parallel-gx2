#ifndef GX2_SHDR_H
#define GX2_SHDR_H

/* The words GX2's shader setters, shader mode, uniform registers and
 * uniform blocks write, on the guest's shader structs (C89). Words come out
 * in host order, as the command buffer takes them. */

#include <stdint.h>
#include <retro_common_api.h>

RETRO_BEGIN_DECLS

/* the most words each writes */
#define GX2SH_FS_WORDS   11
#define GX2SH_VS_MAX     96
#define GX2SH_PS_MAX     64
#define GX2SH_GS_MAX     64
#define GX2SH_CS_WORDS   7
#define GX2SH_MODE_MAX   26
#define GX2SH_UBLOCK_WORDS 9

/* a fetch shader's program start, size, resources and instance step rates */
uint32_t gx2sh_fs_words(uint32_t *out, const uint8_t *fs);

/* a shader's program address (its pointer, else its GX2R buffer's) and in
 * *size its size */
uint32_t gx2sh_vs_program(const uint8_t *vs, uint32_t *size);
uint32_t gx2sh_ps_program(const uint8_t *ps, uint32_t *size);
uint32_t gx2sh_gs_program(const uint8_t *gs, uint32_t *size);
uint32_t gx2sh_gs_copy_program(const uint8_t *gs, uint32_t *size);
uint32_t gx2sh_cs_program(const uint8_t *cs, uint32_t *size);

/* a shader's registers, its programs at the physical addresses given */
uint32_t gx2sh_vs_words(uint32_t *out, const uint8_t *vs, uint32_t phys);
uint32_t gx2sh_ps_words(uint32_t *out, const uint8_t *ps, uint32_t phys);
uint32_t gx2sh_gs_words(uint32_t *out, const uint8_t *gs, uint32_t phys,
      uint32_t copy_phys);
uint32_t gx2sh_cs_words(uint32_t *out, const uint8_t *cs, uint32_t phys);

/* GX2SetShaderModeEx's registers; 0 words for a mode past compute */
uint32_t gx2sh_mode_words(uint32_t *out, uint32_t mode,
      uint32_t gprs_vs, uint32_t stack_vs, uint32_t gprs_gs,
      uint32_t stack_gs, uint32_t gprs_ps, uint32_t stack_ps,
      int thread_grouping);

/* the uniform registers to write from offset in the ALU constants at base
 * (0 pixel, 0x400 vertex): a multiple of 4, none past the ALU constants;
 * 0 for the special offsets with bit 15 set, in *skip */
uint32_t gx2sh_ureg_count(uint32_t base, uint32_t offset, uint32_t size,
      int *skip);

/* a uniform block's resource words at the resource registers reg_base
 * (index 0); 0 words for an index past the 16 blocks */
uint32_t gx2sh_ublock_words(uint32_t *out, uint32_t reg_base, uint32_t index,
      uint32_t phys, uint32_t size);

RETRO_END_DECLS

#endif
