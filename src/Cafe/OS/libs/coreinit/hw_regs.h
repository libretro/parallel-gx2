#ifndef COREINIT_HW_REGS_H
#define COREINIT_HW_REGS_H

/* Where coreinit's register interfaces sit in physical memory: the user
 * space ones of OSReadRegister (an interface and a byte offset) and the
 * kernel's of __OSReadRegister32Ex (an interface and the index of one of
 * its sixteen 32-bit registers). 0 is an interface not known, a register
 * past the interface's or an address past 4 GiB. C89. */

#include <stdint.h>
#include <retro_common_api.h>

RETRO_BEGIN_DECLS

#define HW_REGS_SYS_COUNT 16

uint32_t hw_regs_user(uint32_t iface, uint32_t offset);
uint32_t hw_regs_sys(uint32_t iface, uint32_t reg);

RETRO_END_DECLS

#endif
