#ifndef PROC_UI_PROCUI_CB_H
#define PROC_UI_PROCUI_CB_H

/* proc_ui's callback entries in guest memory (0x70 bytes in the console's
 * layout: an alarm, the period, the function and its parameter, the
 * priority and the next entry; base is where guest address 0 sits) and the
 * lists of them, kept by priority, lowest first; and the memory proc_ui
 * asks a title for. C89. */

#include <stdint.h>
#include <retro_common_api.h>

RETRO_BEGIN_DECLS

#define PROCUI_CB_SIZE     0x70
#define PROCUI_CB_DELAY    0x58
#define PROCUI_CB_FUNC     0x60
#define PROCUI_CB_PARAM    0x64
#define PROCUI_CB_PRIORITY 0x68
#define PROCUI_CB_NEXT     0x6C

void procui_cb_fill(uint8_t *base, uint32_t entry, uint32_t func,
      uint32_t param, uint64_t delay, int32_t priority);

/* the list from head (0 for none) with the entry in it - before the first
 * of a higher priority, or of the same one after the first; the new head */
uint32_t procui_cb_insert(uint8_t *base, uint32_t head, uint32_t entry);

/* the stacks of the three core threads and the message thread and 0x8C0
 * bytes a callback, and 100 more; the largest 32 bits hold past them */
uint32_t procui_memory_size(uint32_t stack_size, uint32_t callbacks);

RETRO_END_DECLS

#endif
