#ifndef SYSAPP_SYS_ARGS_H
#define SYSAPP_SYS_ARGS_H

/* sysapp's pieces that are not the launches: the arguments one title
 * leaves the next in the copy data - each its data then a tag after it,
 * "<name>" or "<name size=N>", read from the end back - the system
 * applications' title ids by region, and a title's UPID. C89. */

#include <stdint.h>
#include <retro_common_api.h>

RETRO_BEGIN_DECLS

/* a name is at most this long */
#define SYS_ARG_NAME_MAX 60
/* an argument's data at most this big */
#define SYS_ARG_DATA_MAX (8 * 1024 * 1024)

typedef void (*sys_arg_cb_t)(void *ctx, const char *name,
      const uint8_t *data, uint32_t size);

/* each argument to cb, the last first; 0 once all are read, 1 at one that
 * is not an argument (those after it were given) */
int sys_args_parse(const uint8_t *data, int32_t size, sys_arg_cb_t cb,
      void *ctx);

#define SYS_APP_COUNT 12

/* the title id of a system application in a region (1 Japan, 4 and 8
 * Europe and Australia, the Americas otherwise); 0 for one not known */
uint64_t sys_app_title_id(uint32_t app, uint32_t region);

/* the title's UPID, -1 for none */
int32_t sys_upid(uint64_t title_id);

RETRO_END_DECLS

#endif
