#ifndef COREINIT_GUEST_PRINTF_H
#define COREINIT_GUEST_PRINTF_H

/* The guest's printf, as coreinit's OSReport and __os_snprintf have it: its
 * va_list in the console's layout in guest memory (base is where guest
 * address 0 sits; addresses are guest addresses) - the next gpr and fpr
 * index, the overflow area and the save area of eight gprs then eight
 * doubles - and the formatting, everything read kept within the guest's
 * 4 GiB; and the console's lines. C89. */

#include <stdint.h>
#include <boolean.h>
#include <retro_common_api.h>

RETRO_BEGIN_DECLS

#define GVA_SIZE 0x0C

#define GVA_INT32  1
#define GVA_INT64  2
#define GVA_DOUBLE 3

/* a width or precision past it is taken as it */
#define GPRINTF_FIELD_MAX 0x3FFFFFFF
/* a float's precision past it is taken as it */
#define GPRINTF_FLOAT_PREC_MAX 3000

/* the guest address of the next argument of the type, the va_list at va
 * moved past it */
uint32_t gva_arg(uint8_t *base, uint32_t va, int type);

/* the format at fmt (0: none) into out, max bytes with the 0 that ends it,
 * the arguments from the va_list at va; the characters written */
int32_t gprintf_format(uint8_t *base, uint32_t fmt, char *out, int32_t max,
      uint32_t va);

/* a line of the console being put together; flush gets it at a newline or
 * once full */
#define GCONSOLE_LINE 270

typedef struct
{
   char line[GCONSOLE_LINE];
   uint32_t len;
} gconsole_line_t;

typedef void (*gconsole_flush_t)(void *ctx, const char *line, uint32_t len);

void gconsole_write(gconsole_line_t *l, const char *msg, uint32_t len,
      gconsole_flush_t flush, void *ctx);

RETRO_END_DECLS

#endif
