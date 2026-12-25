/* Expressions (expr_eval.h): tokenized and put in postfix order by the
 * shunting-yard algorithm, then evaluated, on stacks of the call's own.
 * MSVC C89. */

#include <stdlib.h>
#include <string.h>
#include <math.h>

#include <string/rstrtod.h>

#include "expr_eval.h"

/* the most tokens an expression may have */
#define EXPR_TOKENS 256

enum expr_op
{
   EXPR_ADD = 0,
   EXPR_SUB,
   EXPR_MUL,
   EXPR_DIV,
   EXPR_POW,
   EXPR_MOD,
   EXPR_EQ,
   EXPR_NE,
   EXPR_LT,
   EXPR_LE,
   EXPR_GT,
   EXPR_GE
};

enum expr_token_kind
{
   EXPR_TOKEN_NUMBER = 0,
   EXPR_TOKEN_OPERATOR,
   EXPR_TOKEN_FUNCTION,
   EXPR_TOKEN_PAREN
};

enum expr_reloc
{
   EXPR_RELOC_NONE = 0,
   EXPR_RELOC_HI,
   EXPR_RELOC_HA,
   EXPR_RELOC_LO
};

typedef struct expr_token
{
   unsigned char kind, op, prec, right;
   const char *name;       /* a function's */
   size_t name_len;
   expr_num value;         /* a number's */
} expr_token;

uint32_t expr_ha(uint32_t addr)
{
   return ((addr >> 16) + ((addr & 0x8000u) ? 1u : 0u)) & 0xFFFFu;
}

uint32_t expr_hi(uint32_t addr)
{
   return (addr >> 16) & 0xFFFFu;
}

uint32_t expr_lo(uint32_t addr)
{
   return addr & 0xFFFFu;
}

/* ---- the values ------------------------------------------------------- */

/* a double made an integer as x86 truncates it: out of range the lowest */
static int64_t expr_trunc64(double d)
{
   if (!(d > -9223372036854775808.0 && d < 9223372036854775808.0))
      return (int64_t)((uint64_t)1 << 63);
   return (int64_t)d;
}

static int64_t expr_wrap(enum expr_mode mode, int64_t v)
{
   if (mode == EXPR_I32)
   {
      uint32_t u = (uint32_t)(uint64_t)v;
      return u & 0x80000000u ? (int64_t)u - (int64_t)0x100000000LL : (int64_t)u;
   }
   return v;
}

/* a double made the mode's value, as C++'s cast to its type */
static expr_num expr_from_double(enum expr_mode mode, double d)
{
   expr_num n;
   if (mode == EXPR_F64)
      n.f = d;
   else if (mode == EXPR_I32)
   {
      if (!(d > -2147483649.0 && d < 2147483648.0))
         n.i = -(int64_t)0x80000000LL;
      else
         n.i = (int64_t)(int32_t)d;
   }
   else
      n.i = expr_trunc64(d);
   return n;
}

static uint32_t expr_to_addr(enum expr_mode mode, expr_num n)
{
   return mode == EXPR_F64 ? (uint32_t)(uint64_t)expr_trunc64(n.f) : (uint32_t)(uint64_t)n.i;
}

static expr_num expr_from_addr(enum expr_mode mode, uint32_t a)
{
   expr_num n;
   if (mode == EXPR_F64)
      n.f = (double)a;
   else
      n.i = expr_wrap(mode, (int64_t)a);
   return n;
}

/* ---- the constants ---------------------------------------------------- */

static uint32_t expr_hash(const char *s, size_t len)
{
   uint32_t h = 2166136261u;
   size_t i;
   for (i = 0; i < len; i++)
      h = (h ^ (unsigned char)s[i]) * 16777619u;
   return h;
}

void expr_init(expr_parser *p, enum expr_mode mode)
{
   memset(p, 0, sizeof(*p));
   p->mode = mode;
}

void expr_free(expr_parser *p)
{
   const enum expr_mode mode = p->mode;
   free(p->constants);
   free(p->index);
   free(p->names);
   expr_init(p, mode);
}

static uint32_t expr_lookup(const expr_parser *p, const char *name, size_t len, uint32_t hash)
{
   uint32_t at;
   if (!p->index_capacity)
      return 0;
   for (at = hash & (p->index_capacity - 1);; at = (at + 1) & (p->index_capacity - 1))
   {
      const uint32_t e = p->index[at];
      const expr_constant *c;
      if (!e)
         return 0;
      c = &p->constants[e - 1];
      if (c->hash == hash && c->name_len == len && !memcmp(p->names + c->name_at, name, len))
         return e;
   }
}

static bool expr_grow(expr_parser *p, size_t name_len)
{
   if (p->count == p->capacity)
   {
      const uint32_t capacity = p->capacity ? p->capacity * 2 : 32;
      expr_constant *constants = (expr_constant *)realloc(p->constants, capacity * sizeof(*constants));
      uint32_t *index;
      uint32_t i;
      if (!constants)
         return false;
      p->constants = constants;
      index = (uint32_t *)calloc(capacity * 2, sizeof(*index));
      if (!index)
         return false;
      free(p->index);
      p->index = index;
      p->index_capacity = capacity * 2;
      p->capacity = capacity;
      for (i = 0; i < p->count; i++)
      {
         uint32_t at = p->constants[i].hash & (p->index_capacity - 1);
         while (p->index[at])
            at = (at + 1) & (p->index_capacity - 1);
         p->index[at] = i + 1;
      }
   }
   if (p->names_len + name_len > p->names_capacity)
   {
      size_t capacity = p->names_capacity ? p->names_capacity * 2 : 512;
      char *names;
      while (capacity < p->names_len + name_len)
         capacity *= 2;
      names = (char *)realloc(p->names, capacity);
      if (!names)
         return false;
      p->names = names;
      p->names_capacity = capacity;
   }
   return true;
}

bool expr_set_constant(expr_parser *p, const char *name, size_t len, expr_num value, bool replace)
{
   const uint32_t hash = expr_hash(name, len);
   uint32_t e = expr_lookup(p, name, len, hash), at;
   expr_constant *c;
   if (p->mode != EXPR_F64)
      value.i = expr_wrap(p->mode, value.i);
   if (e)
   {
      if (replace)
         p->constants[e - 1].value = value;
      return true;
   }
   if (len > 0xFFFFFFFFu || !expr_grow(p, len))
      return false;
   c = &p->constants[p->count];
   c->hash = hash;
   c->name_at = (uint32_t)p->names_len;
   c->name_len = (uint32_t)len;
   c->value = value;
   memcpy(p->names + p->names_len, name, len);
   p->names_len += len;
   for (at = hash & (p->index_capacity - 1); p->index[at]; at = (at + 1) & (p->index_capacity - 1))
      ;
   p->index[at] = ++p->count;
   return true;
}

bool expr_find_constant(const expr_parser *p, const char *name, size_t len, expr_num *value)
{
   const uint32_t e = expr_lookup(p, name, len, expr_hash(name, len));
   if (!e)
      return false;
   *value = p->constants[e - 1].value;
   return true;
}

bool expr_copy(expr_parser *dst, const expr_parser *src)
{
   expr_free(dst);
   *dst = *src;
   dst->constants = NULL;
   dst->index = NULL;
   dst->names = NULL;
   if (src->capacity)
   {
      dst->constants = (expr_constant *)malloc(src->capacity * sizeof(*dst->constants));
      dst->index = (uint32_t *)malloc(src->index_capacity * sizeof(*dst->index));
   }
   if (src->names_capacity)
      dst->names = (char *)malloc(src->names_capacity);
   if ((src->capacity && (!dst->constants || !dst->index)) || (src->names_capacity && !dst->names))
   {
      free(dst->constants);
      free(dst->index);
      free(dst->names);
      dst->constants = NULL;
      dst->index = NULL;
      dst->names = NULL;
      expr_free(dst);
      return false;
   }
   if (src->capacity)
   {
      memcpy(dst->constants, src->constants, src->count * sizeof(*dst->constants));
      memcpy(dst->index, src->index, src->index_capacity * sizeof(*dst->index));
   }
   if (src->names_len)
      memcpy(dst->names, src->names, src->names_len);
   return true;
}

/* ---- numbers ---------------------------------------------------------- */

static int expr_is_digit(char c) { return c >= '0' && c <= '9'; }
static int expr_is_alpha(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }
static int expr_is_xdigit(char c) { return expr_is_digit(c) || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'); }
static char expr_lower(char c) { return c >= 'A' && c <= 'Z' ? (char)(c - 'A' + 'a') : c; }

/* @n characters of @s (at most 200) after the *@at of @err's @cap */
static void expr_put(char *err, size_t cap, size_t *at, const char *s, size_t n)
{
   if (n > 200)
      n = 200;
   if (*at + n >= cap)
      n = cap - 1 - *at;
   memcpy(err + *at, s, n);
   *at += n;
   err[*at] = '\0';
}

static bool expr_fail(char *err, size_t cap, const char *what, const char *s, size_t len)
{
   size_t at = 0;
   if (cap)
   {
      err[0] = '\0';
      expr_put(err, cap, &at, what, strlen(what));
      if (s)
         expr_put(err, cap, &at, s, len);
   }
   return false;
}

bool expr_number(const char *s, size_t len, double *out, size_t *used, char *err, size_t err_cap)
{
   const char *start = s;
   bool negative;
   size_t i, n = 0, j;
   double result;
   if (!len)
      return expr_fail(err, err_cap, "can't parse empty number", NULL, 0);
   negative = s[0] == '-';
   if (negative || s[0] == '+')
   {
      s++;
      len--;
   }
   if (len >= 3 && s[0] == '0' && expr_lower(s[1]) == 'x')
      i = 2;
   else
   {
      /* a 0 then a hex digit, no '.' anywhere after it: hex too */
      i = 0;
      if (len >= 2 && s[0] == '0' && expr_is_xdigit(s[1]) && !memchr(s, '.', len))
         i = 1;
   }
   if (i)
   {
      uint64_t v = 0;
      for (j = i; j < len && expr_is_xdigit(s[j]); j++)
      {
         const char c = expr_lower(s[j]);
         const unsigned d = expr_is_digit(c) ? (unsigned)(c - '0') : (unsigned)(c - 'a' + 10);
         if (v > ((uint64_t)0x7FFFFFFFFFFFFFFFLL - d) / 16)
            return expr_fail(err, err_cap, "can't parse number: ", s, len);
         v = v * 16 + d;
      }
      if (j == i)
         return expr_fail(err, err_cap, "can't parse number: ", s, len);
      result = (double)(int64_t)v;
      n = j;
   }
   else
   {
      bool point = false, exponent = false;
      size_t end;
      if (len && s[0] == '+')
      {
         s++;
         len--;
      }
      for (end = 0; end < len; end++)
      {
         const char c = s[end];
         if (expr_is_digit(c))
            continue;
         if (c == '.' && !point)
         {
            point = true;
            continue;
         }
         if (expr_lower(c) == 'e' && !exponent)
         {
            exponent = true;
            continue;
         }
         break;
      }
      if (!end || !(expr_is_digit(s[0]) || (s[0] == '.' && end > 1 && expr_is_digit(s[1]))))
         return expr_fail(err, err_cap, "can't parse number: ", s, len);
      result = rstrtod_len(s, end, &n);
      if (!n || result != result || result - result != 0.0)
         return expr_fail(err, err_cap, "can't parse number: ", s, len);
   }
   *out = negative ? -result : result;
   if (used)
      *used = (size_t)(s - start) + n;
   return true;
}

/* ---- relocation modifiers --------------------------------------------- */

static bool expr_set_reloc(enum expr_reloc *reloc, enum expr_reloc r, char *err, size_t cap)
{
   if (*reloc == r)
      return true;
   if (*reloc != EXPR_RELOC_NONE)
      return expr_fail(err, cap, "Mismatching relocation modifiers (suffix @..) in expression", NULL, 0);
   *reloc = r;
   return true;
}

/* The length of the modifier at @s (its '@' included, 0 for none) into
 * *@taken; false on a modifier unknown or mismatching (an unknown one
 * passed over where @ignore) */
static bool expr_reloc_suffix(const char *s, size_t len, enum expr_reloc *reloc, bool ignore, size_t *taken,
      char *err, size_t cap)
{
   char c0, c1;
   *taken = 0;
   if (!len || s[0] != '@' || len < 2)
      return true;
   c0 = expr_lower(s[1]);
   if (len >= 3)
   {
      c1 = expr_lower(s[2]);
      if (c0 == 'h' && (c1 == 'a' || c1 == 'i'))
      {
         *taken = 3;
         return expr_set_reloc(reloc, c1 == 'a' ? EXPR_RELOC_HA : EXPR_RELOC_HI, err, cap);
      }
      if (c0 == 'l' && c1 == 'o')
      {
         *taken = 3;
         return expr_set_reloc(reloc, EXPR_RELOC_LO, err, cap);
      }
   }
   if (c0 == 'h' || c0 == 'l')
   {
      *taken = 2;
      return expr_set_reloc(reloc, c0 == 'h' ? EXPR_RELOC_HI : EXPR_RELOC_LO, err, cap);
   }
   if (!ignore)
      return expr_fail(err, cap, "Unknown relocation modifier (only @lo, @hi, @ha, @l, @h are supported) at: ", s, len);
   return true;
}

/* ---- evaluation ------------------------------------------------------- */

static int expr_is_blank(char c) { return c == ' ' || c == '\t'; }

bool expr_eval(const expr_parser *p, const char *s, size_t len, expr_num *out, char *err, size_t err_cap)
{
   expr_token output[EXPR_TOKENS], ops[EXPR_TOKENS];
   expr_num values[EXPR_TOKENS];
   size_t n_out = 0, n_ops = 0, n_values = 0, i = 0, k;
   enum expr_reloc reloc = EXPR_RELOC_NONE;
   const enum expr_mode mode = p->mode;
   bool after_operator = true;
   if (err_cap)
      err[0] = '\0';
   if (!len)
      return expr_fail(err, err_cap, "empty expression is not allowed", NULL, 0);
   while (i < len)
   {
      const char c = s[i];
      expr_token t;
      memset(&t, 0, sizeof(t));
      if (expr_is_blank(c))
      {
         i++;
         continue;
      }
      if (n_out >= EXPR_TOKENS || n_ops >= EXPR_TOKENS - 1)
         return expr_fail(err, err_cap, "expression too long: ", s, len);
      /* a number */
      if (expr_is_digit(c) || (after_operator && (c == '-' || c == '+')))
      {
         double d;
         size_t used = 0, taken;
         if (!expr_number(s + i, len - i, &d, &used, err, err_cap))
            return false;
         t.kind = EXPR_TOKEN_NUMBER;
         t.value = expr_from_double(mode, d);
         output[n_out++] = t;
         i += used;
         after_operator = false;
         if (!expr_reloc_suffix(s + i, len - i, &reloc, false, &taken, err, err_cap))
            return false;
         i += taken;
         continue;
      }
      /* a constant or a function */
      if (expr_is_alpha(c) || c == '_' || c == '$')
      {
         size_t j, name_len;
         const char *at = NULL;
         for (j = i + 1; j < len; j++)
         {
            const char v = s[j];
            if (!expr_is_alpha(v) && !expr_is_digit(v) && v != '_' && v != '@' && v != '.')
               break;
         }
         name_len = j - i;
         for (k = name_len; k-- > 0;)
            if (s[i + k] == '@')
            {
               at = s + i + k;
               break;
            }
         if (at)
         {
            /* (the modifier's length cut from the name's end, wherever it
             * is, as Cemu's parser does) */
            size_t taken;
            if (!expr_reloc_suffix(at, (size_t)(s + i + name_len - at), &reloc, true, &taken, err, err_cap))
               return false;
            name_len = name_len - taken;
         }
         if (p->function_fn && j < len && s[j] == '(')
         {
            t.kind = EXPR_TOKEN_FUNCTION;
            t.name = s + i;
            t.name_len = name_len;
            ops[n_ops++] = t;
            t.kind = EXPR_TOKEN_PAREN;
            ops[n_ops++] = t;
            i = j + 1;
            after_operator = true;
            continue;
         }
         if (!expr_find_constant(p, s + i, name_len, &t.value))
         {
            bool error = false;
            if (!p->constant_fn)
            {
               size_t at = 0;
               if (err_cap)
               {
                  err[0] = '\0';
                  expr_put(err, err_cap, &at, "unknown constant found \"", 24);
                  expr_put(err, err_cap, &at, s + i, name_len);
                  expr_put(err, err_cap, &at, "\" in expression: ", 17);
                  expr_put(err, err_cap, &at, s, len);
               }
               return false;
            }
            t.value = p->constant_fn(p->user, s + i, name_len, &error);
            if (error)
               return expr_fail(err, err_cap, "the constant could not be read: ", s + i, name_len);
            if (mode != EXPR_F64)
               t.value.i = expr_wrap(mode, t.value.i);
         }
         t.kind = EXPR_TOKEN_NUMBER;
         output[n_out++] = t;
         i = j;
         after_operator = false;
         continue;
      }
      if (c == '(')
      {
         t.kind = EXPR_TOKEN_PAREN;
         ops[n_ops++] = t;
         i++;
         after_operator = true;
         continue;
      }
      if (c == ')')
      {
         bool match = false;
         while (n_ops)
         {
            if (ops[n_ops - 1].kind != EXPR_TOKEN_PAREN)
            {
               output[n_out++] = ops[--n_ops];
               continue;
            }
            n_ops--;
            match = true;
            break;
         }
         if (!match)
            return expr_fail(err, err_cap, "parentheses mismatch: ", s, len);
         i++;
         continue;
      }
      /* an operator */
      t.kind = EXPR_TOKEN_OPERATOR;
      t.prec = 0;
      switch (c)
      {
         case '+': t.op = EXPR_ADD; t.prec = 2; break;
         case '-': t.op = EXPR_SUB; t.prec = 2; break;
         case '*': t.op = EXPR_MUL; t.prec = 3; break;
         case '/': t.op = EXPR_DIV; t.prec = 3; break;
         case '^': t.op = EXPR_POW; t.prec = 4; t.right = 1; break;
         case '%': t.op = EXPR_MOD; t.prec = 3; break;
         case '=':
            if (i + 1 < len && s[i + 1] == '=')
            {
               t.op = EXPR_EQ;
               t.prec = 1;
               i++;
            }
            break;
         case '!':
            if (i + 1 < len && s[i + 1] == '=')
            {
               t.op = EXPR_NE;
               t.prec = 1;
               i++;
            }
            break;
         case '<':
         case '>':
            t.prec = 1;
            if (i + 1 < len && s[i + 1] == '=')
            {
               t.op = c == '<' ? EXPR_LE : EXPR_GE;
               i++;
            }
            else
               t.op = c == '<' ? EXPR_LT : EXPR_GT;
            break;
         default:
            break;
      }
      if (!t.prec)
         return expr_fail(err, err_cap, "invalid operator found in expression: ", s, len);
      while (n_ops)
      {
         const expr_token *top = &ops[n_ops - 1];
         if (top->kind == EXPR_TOKEN_OPERATOR && ((!t.right && t.prec <= top->prec) || (t.right && t.prec < top->prec)))
         {
            output[n_out++] = ops[--n_ops];
            continue;
         }
         break;
      }
      ops[n_ops++] = t;
      i++;
      after_operator = true;
   }
   while (n_ops)
   {
      if (ops[n_ops - 1].kind == EXPR_TOKEN_PAREN)
         return expr_fail(err, err_cap, "parentheses mismatch in expression: ", s, len);
      if (n_out >= EXPR_TOKENS)
         return expr_fail(err, err_cap, "expression too long: ", s, len);
      output[n_out++] = ops[--n_ops];
   }

   /* the postfix tokens evaluated */
   for (k = 0; k < n_out; k++)
   {
      const expr_token *t = &output[k];
      if (t->kind == EXPR_TOKEN_NUMBER)
      {
         values[n_values++] = t->value;
         continue;
      }
      if (t->kind == EXPR_TOKEN_FUNCTION)
      {
         bool error = false;
         expr_num r;
         if (n_values < 1)
            return expr_fail(err, err_cap, "not enough parameters for equation", NULL, 0);
         r = p->function_fn(p->user, t->name, t->name_len, values[n_values - 1], &error);
         if (error)
            return expr_fail(err, err_cap, "the function could not be applied: ", t->name, t->name_len);
         if (mode != EXPR_F64)
            r.i = expr_wrap(mode, r.i);
         values[n_values - 1] = r;
         continue;
      }
      if (n_values < 2)
         return expr_fail(err, err_cap, "not enough parameters for equation", NULL, 0);
      {
         const expr_num rhs = values[--n_values], lhs = values[n_values - 1];
         expr_num r;
         if (mode == EXPR_F64)
         {
            const double a = lhs.f, b = rhs.f;
            switch (t->op)
            {
               case EXPR_ADD: r.f = a + b; break;
               case EXPR_SUB: r.f = a - b; break;
               case EXPR_MUL: r.f = a * b; break;
               case EXPR_DIV: r.f = b == 0.0 ? 0.0 : a / b; break;
               case EXPR_POW: r.f = pow(a, b); break;
               case EXPR_MOD:
                  {
                     /* both rounded half away from zero, as std::round */
                     const double ra = a < 0.0 ? -floor(-a + 0.5) : floor(a + 0.5);
                     const double rb = b < 0.0 ? -floor(-b + 0.5) : floor(b + 0.5);
                     const int64_t x = expr_trunc64(ra), y = expr_trunc64(rb);
                     r.f = rb == 0.0 || y == -1 ? 0.0 : (double)(x % y);
                  }
                  break;
               case EXPR_EQ: r.f = fabs(a - b) <= 0.0000000001 ? 1.0 : 0.0; break;
               case EXPR_NE: r.f = fabs(a - b) > 0.0000000001 ? 1.0 : 0.0; break;
               case EXPR_LT: r.f = a < b ? 1.0 : 0.0; break;
               case EXPR_LE: r.f = a <= b ? 1.0 : 0.0; break;
               case EXPR_GT: r.f = a > b ? 1.0 : 0.0; break;
               default:      r.f = a >= b ? 1.0 : 0.0; break;
            }
         }
         else
         {
            const int64_t a = lhs.i, b = rhs.i;
            switch (t->op)
            {
               case EXPR_ADD: r.i = (int64_t)((uint64_t)a + (uint64_t)b); break;
               case EXPR_SUB: r.i = (int64_t)((uint64_t)a - (uint64_t)b); break;
               case EXPR_MUL: r.i = (int64_t)((uint64_t)a * (uint64_t)b); break;
               case EXPR_DIV:
                  if (b == 0)
                     r.i = 0;
                  else if (b == -1)
                     r.i = (int64_t)(0 - (uint64_t)a);
                  else
                     r.i = a / b;
                  break;
               case EXPR_POW: r = expr_from_double(mode, pow((double)a, (double)b)); break;
               case EXPR_MOD:
                  r.i = b == 0 || b == -1 ? 0 : a % b;
                  break;
               case EXPR_EQ: r.i = a == b; break;
               case EXPR_NE: r.i = a != b; break;
               case EXPR_LT: r.i = a < b; break;
               case EXPR_LE: r.i = a <= b; break;
               case EXPR_GT: r.i = a > b; break;
               default:      r.i = a >= b; break;
            }
            r.i = expr_wrap(mode, r.i);
         }
         values[n_values - 1] = r;
      }
   }
   if (!n_values)
      return expr_fail(err, err_cap, "nothing to evaluate in expression: ", s, len);
   *out = values[n_values - 1];
   if (reloc == EXPR_RELOC_HI)
      *out = expr_from_addr(mode, expr_hi(expr_to_addr(mode, *out)));
   else if (reloc == EXPR_RELOC_HA)
      *out = expr_from_addr(mode, expr_ha(expr_to_addr(mode, *out)));
   else if (reloc == EXPR_RELOC_LO)
      *out = expr_from_addr(mode, expr_lo(expr_to_addr(mode, *out)));
   return true;
}

static expr_num expr_one(void *user, const char *name, size_t len, bool *error)
{
   expr_num n;
   const enum expr_mode *mode = (const enum expr_mode *)user;
   (void)name;
   (void)len;
   (void)error;
   if (*mode == EXPR_F64)
      n.f = 1.0;
   else
      n.i = 1;
   return n;
}

bool expr_valid(enum expr_mode mode, const char *s, size_t len)
{
   expr_parser p;
   expr_num out;
   char err[8];
   expr_init(&p, mode);
   p.constant_fn = expr_one;
   p.user = &mode;
   return expr_eval(&p, s, len, &out, err, sizeof(err));
}
