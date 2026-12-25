#ifndef BACKENDAARCH64_SWITCH_CODE_H
#define BACKENDAARCH64_SWITCH_CODE_H

/* The memory recompiled code runs from on the Switch, where nothing is both
 * written and run: code is assembled elsewhere, position independent, and
 * copied in whole. Placed by the recompiler's thread (and before there is
 * one, by the one that starts it). C89. */

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* size octets of code, where they can be run; NULL when there is no code
 * memory, or none left */
void *switch_code_place(const void *code, size_t size);
/* What is placed so far is kept by the rewinds after it */
void switch_code_keep(void);
/* The rest is given up, for the next title's code: nothing runs any of it */
void switch_code_rewind(void);

#ifdef __cplusplus
}
#endif

#endif
