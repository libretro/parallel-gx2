/* The expressions of graphic packs and patches, and the PPC assembler's
 * operands: numbers (decimal, 0x hex, or a leading 0 hex with no decimal
 * point anywhere after it), named constants, functions of one argument,
 * + - * / % ^, == != < <= > >=, parentheses, and one relocation modifier
 * (@ha @hi @h @lo @l) applied to the result. Evaluated as doubles, or as
 * 32- or 64-bit integers, with nothing allocated: the constants are added
 * ahead (at load), each in one growing table. As Cemu's TExpressionParser
 * evaluates them, its quirks included. MSVC C89. */

#ifndef CEMU_EXPR_EVAL_H
#define CEMU_EXPR_EVAL_H

#include <stddef.h>
#include <stdint.h>

#include <boolean.h>

#ifdef __cplusplus
extern "C" {
#endif

enum expr_mode
{
   EXPR_F64 = 0,
   EXPR_I32,
   EXPR_I64
};

/* a value: .f in EXPR_F64, .i otherwise */
typedef union expr_num
{
   double f;
   int64_t i;
} expr_num;

/* A constant not in the table, by name: its value. A function, by name, of
 * its argument: its value. Set *error to fail the evaluation. */
typedef expr_num (*expr_constant_fn)(void *user, const char *name, size_t len, bool *error);
typedef expr_num (*expr_function_fn)(void *user, const char *name, size_t len, expr_num arg, bool *error);

typedef struct expr_constant
{
   uint32_t hash, name_at, name_len;
   expr_num value;
} expr_constant;

typedef struct expr_parser
{
   enum expr_mode mode;
   expr_constant *constants;
   uint32_t count, capacity;
   uint32_t *index;          /* open addressing: a constant's number + 1, 0 for none */
   uint32_t index_capacity;  /* a power of two, twice the capacity */
   char *names;
   size_t names_len, names_capacity;
   expr_constant_fn constant_fn;
   expr_function_fn function_fn;
   void *user;
} expr_parser;

void expr_init(expr_parser *p, enum expr_mode mode);
void expr_free(expr_parser *p);
/* @dst (freed first) the same as @src; false with no memory, @dst then
 * empty */
bool expr_copy(expr_parser *dst, const expr_parser *src);
/* Sets the constant @name (or only adds it: @replace false); false with no
 * memory */
bool expr_set_constant(expr_parser *p, const char *name, size_t len, expr_num value, bool replace);
bool expr_find_constant(const expr_parser *p, const char *name, size_t len, expr_num *value);

/* @len characters of @s evaluated into *@out; false on an error, its
 * message in @err (room for @err_cap) */
bool expr_eval(const expr_parser *p, const char *s, size_t len, expr_num *out, char *err, size_t err_cap);
/* Whether @s evaluates with every constant 1 (and no function) */
bool expr_valid(enum expr_mode mode, const char *s, size_t len);

/* The number at the start of @s (@len characters), signed, as a double:
 * how many characters it took in *@used; false if none */
bool expr_number(const char *s, size_t len, double *out, size_t *used, char *err, size_t err_cap);

/* The relocation functions: an address's high half adjusted for the low
 * half's sign, its high half, its low half */
uint32_t expr_ha(uint32_t addr);
uint32_t expr_hi(uint32_t addr);
uint32_t expr_lo(uint32_t addr);

#ifdef __cplusplus
}
#endif

#endif
