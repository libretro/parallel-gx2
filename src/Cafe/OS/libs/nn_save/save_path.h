#ifndef NN_SAVE_SAVE_PATH_H
#define NN_SAVE_SAVE_PATH_H

/* nn_save's paths: a title's own save directory for an account (or the
 * common one for persistent id 0), another title's on the internal
 * storage, and the directories SAVEInit makes. Each is put in out, size
 * bytes with the 0 that ends it, and is false when it does not fit in
 * size - 2 characters (FSA's limit). C89. */

#include <stdint.h>
#include <boolean.h>
#include <retro_common_api.h>

RETRO_BEGIN_DECLS

/* "/vol/save/<id>/" or "/vol/save/common/", then sub (none: nothing) */
bool save_path_own(char *out, uint32_t size, uint32_t persistent_id,
      const char *sub);

/* "/vol/storage_mlc01/usr/save/<high>/<low>/user/<id>/" (or "common/"),
 * then sub */
bool save_path_other(char *out, uint32_t size, uint64_t title_id,
      uint32_t persistent_id, const char *sub);

/* "/vol/storage_mlc01/usr/save/<high>/", then "<low>/" for depth 1 and
 * "meta/" after it for depth 2 */
bool save_path_title_dir(char *out, uint32_t size, uint32_t high,
      uint32_t low, int depth);

RETRO_END_DECLS

#endif
