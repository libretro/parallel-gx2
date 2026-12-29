#ifndef NN_ACT_UTIL_H
#define NN_ACT_UTIL_H

/* The account library's slot numbers and bounded strings (C89). */

#include <stddef.h>
#include <stdint.h>
#include <retro_common_api.h>

RETRO_BEGIN_DECLS

#define ACT_MAX_ACCOUNTS         12
#define ACT_SLOT_THIS            0xFE
#define ACT_RESULT_INVALID_PTR   0xC0712C80u /* a null pointer passed */

/* the account index of a slot number (1 to 12, or the current account's
 * 0xFE and 0xFF); ACT_MAX_ACCOUNTS for any other, the index of no account */
uint32_t act_slot_index(uint32_t slot);

/* src of at most src_max bytes, or to its NUL, copied into size bytes and
 * terminated (nothing for a size of 0, empty for a null src); its length */
size_t act_copy_str(char *dst, size_t size, const char *src, size_t src_max);

/* a Mii name of little-endian 16-bit units (as the Mii data holds it)
 * copied into big-endian ones (as the guest reads it), at most max units to
 * its first zero, then terminated: dst holds max + 1 units; its length */
uint32_t act_mii_name(uint8_t *dst, const uint8_t *src, uint32_t max);

RETRO_END_DECLS

#endif
