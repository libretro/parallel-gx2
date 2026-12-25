/* deko3d's header for the deko3d renderer's C89 layers: deko3d.h is C99
 * (static inline helpers), which a C89 build takes with inline as its
 * compiler spells it there. C89. */

#ifndef CEMU_DK_INCLUDE_H
#define CEMU_DK_INCLUDE_H

#if !defined(__cplusplus) && (!defined(__STDC_VERSION__) || __STDC_VERSION__ < 199901L) && !defined(inline)
#define CEMU_DK_INLINE_SPELLED
#if defined(_MSC_VER)
#define inline __inline
#else
#define inline __inline__
#endif
#endif

#ifdef __SWITCH2__
#include <drako3d.h>
#else
#include <deko3d.h>
#endif
#include "dk_library.h"

#ifdef CEMU_DK_INLINE_SPELLED
#undef inline
#undef CEMU_DK_INLINE_SPELLED
#endif

#endif
