#ifndef LATTE_FETCH_FMT_H
#define LATTE_FETCH_FMT_H

/* A vertex attribute format's size and alignment, and the hash of a fetch
 * shader's program (C89). */

#include <stdint.h>
#include <retro_common_api.h>

RETRO_BEGIN_DECLS

/* bytes of an attribute of the format (Latte::E_HWFMT), 0 for one a fetch
 * shader does not take */
uint32_t fs_attrib_size(uint32_t format);
/* its alignment, 4 for one not taken */
uint32_t fs_attrib_alignment(uint32_t format);
/* the hash of size bytes of program, its words as the host reads them */
uint64_t fs_program_hash(const void *program, uint32_t size);

RETRO_END_DECLS

#endif
