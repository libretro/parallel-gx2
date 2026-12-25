/* The expression evaluator (src/Cemu/ExpressionParser/expr_eval.c), C89:
 *  - Cemu's own checks of its parser (ExpressionParser_test): hex, signs,
 *    the leading-0 hex, the comparisons, left to right, the relocation
 *    modifiers and their mismatch;
 *  - integers of 32 and 64 bits wrapping as their C++ types, division and
 *    remainder by zero 0;
 *  - errors: empty, unbalanced, unknown operators, constants and modifiers,
 *    numbers that do not parse, too many tokens;
 *  - the constants: thousands set, found, replaced or kept, copied;
 *  - callbacks for constants and functions, and their errors. */

#include <stdio.h>
#include <string.h>

#include "Cemu/ExpressionParser/expr_eval.h"

static int s_failures;
#define CHECK(x) do { if (!(x)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #x); s_failures++; } } while (0)

static double f64(const expr_parser *p, const char *s)
{
   expr_num n;
   char err[256];
   n.f = -12345.0;
   if (!expr_eval(p, s, strlen(s), &n, err, sizeof(err)))
   {
      printf("FAIL: \"%s\": %s\n", s, err);
      s_failures++;
   }
   return n.f;
}

static long long i64(const expr_parser *p, const char *s)
{
   expr_num n;
   char err[256];
   n.i = -12345;
   if (!expr_eval(p, s, strlen(s), &n, err, sizeof(err)))
   {
      printf("FAIL: \"%s\": %s\n", s, err);
      s_failures++;
   }
   return (long long)n.i;
}

static int fails(const expr_parser *p, const char *s)
{
   expr_num n;
   char err[256];
   err[0] = '\0';
   if (expr_eval(p, s, strlen(s), &n, err, sizeof(err)))
      return 0;
   return err[0] != '\0';
}

static expr_num twice_constant(void *user, const char *name, size_t len, bool *error)
{
   expr_num n;
   (void)user;
   n.f = 2.0 * (double)len;
   if (len == 3 && !memcmp(name, "bad", 3))
      *error = true;
   return n;
}

static expr_num plus_function(void *user, const char *name, size_t len, expr_num arg, bool *error)
{
   expr_num n;
   int *calls = (int *)user;
   (*calls)++;
   n.f = arg.f + (double)len;
   if (len == 4 && !memcmp(name, "fail", 4))
      *error = true;
   return n;
}

int main(void)
{
   expr_parser f, d, i32, i64p, copy;
   expr_num v;
   char name[32];
   int k, calls = 0;
   expr_init(&f, EXPR_F64);
   expr_init(&i32, EXPR_I32);
   expr_init(&i64p, EXPR_I64);
   expr_init(&copy, EXPR_F64);

   /* Cemu's own */
   CHECK((long long)f64(&f, "0x100005E0") == 0x100005E0);
   CHECK((long long)f64(&f, "0x10+0x20+0x40") == 0x70);
   CHECK((long long)f64(&f, "0+-3") == -3);
   CHECK((long long)f64(&f, "0x0-3") == -3);
   CHECK((long long)f64(&f, "01C+0x10") == 0x2C);
   CHECK((long long)f64(&f, "+0x10") == 0x10);
   CHECK((long long)f64(&f, "01C++0x10") == 0x2C);
   CHECK((long long)f64(&f, "01C+(+0x10)") == 0x2C);
   CHECK((long long)f64(&f, "(62156250 / 1000) * 30") == 1864687);
   CHECK(i64(&i64p, "(62156250 / 1000) * 30") == 1864680);
   CHECK(f64(&f, "5 > 3") == 1.0 && f64(&f, "5 < -10") == 0.0);
   CHECK(f64(&f, "5 <= 5") == 1.0 && f64(&f, "5 <= 4.999") == 0.0 && f64(&f, "5 <= (4+0.999)") == 0.0);
   CHECK(f64(&f, "5 >= 3") == 1.0 && f64(&f, "5 >= 10") == 0.0 && f64(&f, "10 >= 5") == 1.0);
   CHECK(f64(&f, "5 > 4 > 3 > 2") == 0.0 && f64(&f, "5 > 4 > 3 > -2") == 1.0);
   CHECK(f64(&f, "(5 == 5) > (5 == 6)") == 1.0);
   v.f = 5.0;
   CHECK(expr_set_constant(&f, "test", 4, v, true));
   CHECK(!fails(&f, "test@ha") && !fails(&f, "test+15@lo") && !fails(&f, "test@ha + test@ha"));
   CHECK(fails(&f, "test@ha + test@lo"));
   CHECK(f64(&f, "test+15@lo") == 20.0 && f64(&f, "test+15@hi") == 0.0);
   CHECK(expr_valid(EXPR_F64, "anything@ha + more", 18) && !expr_valid(EXPR_F64, "a@ha + b@lo", 11));

   /* the operators: precedence, ^ to the right, %, == of near doubles */
   CHECK(f64(&f, "2+3*4") == 14.0 && f64(&f, "(2+3)*4") == 20.0 && f64(&f, "2^3^2") == 512.0);
   CHECK(f64(&f, "7.4 % 2.6") == 1.0 && f64(&f, "5 / 0") == 0.0 && f64(&f, "5 % 0.4") == 0.0);
   CHECK(f64(&f, "0.1+0.2 == 0.3") == 1.0 && f64(&f, "1 != 1.5") == 1.0);
   CHECK(f64(&f, "1.5e2") == 150.0 && f64(&f, "-.5") == -0.5);
   CHECK(f64(&f, "0x8000@ha") == 1.0 && f64(&f, "0x12348000@ha") == 0x1235 && f64(&f, "0x12345678@l") == 0x5678);

   /* integers as their C++ types */
   CHECK(i64(&i32, "0x7FFFFFFF + 1") == -2147483647LL - 1);
   CHECK(i64(&i32, "7 / 2") == 3 && i64(&i32, "-7 / 2") == -3 && i64(&i32, "-7 % 3") == -1);
   CHECK(i64(&i32, "7 / 0") == 0 && i64(&i32, "7 % 0") == 0 && i64(&i32, "2^10") == 1024);
   CHECK(i64(&i32, "4.9 + 1") == 5);
   CHECK(i64(&i64p, "0x7FFFFFFF + 1") == 0x80000000LL);
   CHECK(i64(&i64p, "0x12348000@ha") == 0x1235);

   /* errors */
   CHECK(fails(&f, "") && fails(&f, "(1+2") && fails(&f, "1+2)") && fails(&f, "1 = 2") && fails(&f, "1 ! 2"));
   CHECK(fails(&f, "unknown_name") && fails(&f, "1 & 2") && fails(&f, "74@x") && fails(&f, "0x") && fails(&f, "."));
   CHECK(fails(&f, "1 +") && fails(&f, "   ") && fails(&f, "1e999"));
   {
      char big[2048];
      for (k = 0; k < 600; k++)
      {
         big[2 * k] = '1';
         big[2 * k + 1] = '+';
      }
      big[1199] = '\0';
      CHECK(fails(&f, big));
      big[255] = '\0';
      CHECK(f64(&f, big) == 128.0);
   }

   /* the constants: many, found, replaced or kept, copied */
   expr_init(&d, EXPR_F64);
   for (k = 0; k < 5000; k++)
   {
      sprintf(name, "c%d", k);
      v.f = (double)k;
      CHECK(expr_set_constant(&d, name, strlen(name), v, true));
   }
   CHECK(d.count == 5000);
   CHECK(f64(&d, "c4999 - c17") == 4982.0);
   v.f = 1.0;
   CHECK(expr_set_constant(&d, "c17", 3, v, false) && f64(&d, "c17") == 17.0);
   CHECK(expr_set_constant(&d, "c17", 3, v, true) && f64(&d, "c17") == 1.0 && d.count == 5000);
   CHECK(expr_copy(&copy, &d));
   expr_free(&d);
   CHECK(f64(&copy, "c4000 + c17") == 4001.0 && copy.count == 5000);
   CHECK(expr_find_constant(&copy, "c3", 2, &v) && v.f == 3.0 && !expr_find_constant(&copy, "c", 1, &v));

   /* callbacks */
   f.constant_fn = twice_constant;
   f.function_fn = plus_function;
   f.user = &calls;
   CHECK(f64(&f, "abc + test") == 11.0);
   CHECK(fails(&f, "bad + 1"));
   CHECK(f64(&f, "fn(2)") == 4.0 && calls == 1);
   CHECK(fails(&f, "fail(2)"));
   /* a function's call taken past what follows its ')' as Cemu's parser
    * takes it: f(2)+3 is f(5) */
   CHECK(f64(&f, "fn(2)+3") == 7.0);

   expr_free(&f);
   expr_free(&i32);
   expr_free(&i64p);
   expr_free(&copy);
   if (s_failures)
   {
      printf("expr_test: %d failure(s)\n", s_failures);
      return 1;
   }
   printf("expr_test: all passed\n");
   return 0;
}
