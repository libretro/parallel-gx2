/* The guest's printf and console lines (guest_printf.h). C89. */

#include <stdio.h>
#include <string.h>

#include <retro_endianness.h>

#include "guest_printf.h"

#define GSPACE ((uint64_t)1 << 32)
/* 0x01 in each byte */
#define GPF_ONES (((uint64_t)0x01010101 << 32) | 0x01010101)

static uint32_t rd32(uint8_t *base, uint32_t a)
{
   if ((uint64_t)a + 4 > GSPACE)
      return 0;
   return retro_get_unaligned_32be(base + a);
}

static uint64_t rd64(uint8_t *base, uint32_t a)
{
   if ((uint64_t)a + 8 > GSPACE)
      return 0;
   return retro_get_unaligned_64be(base + a);
}

uint32_t gva_arg(uint8_t *base, uint32_t va, int type)
{
   uint8_t *v;
   uint8_t g;
   uint8_t f;
   uint32_t over;
   if ((uint64_t)va + GVA_SIZE > GSPACE)
      return 0;
   v    = base + va;
   g    = v[0];
   f    = v[1];
   switch (type)
   {
      case GVA_INT64:
         if (g & 1)
            g = (uint8_t)(g + 1);
         if (g < 8)
         {
            v[0] = (uint8_t)(g + 2);
            return retro_get_unaligned_32be(v + 8) + 4u * g;
         }
         v[0] = g;
         over = (retro_get_unaligned_32be(v + 4) + 7) & ~7u;
         retro_set_unaligned_32be(v + 4, over + 8);
         return over;
      case GVA_DOUBLE:
         if (f < 8)
         {
            v[1] = (uint8_t)(f + 1);
            return retro_get_unaligned_32be(v + 8) + 0x20 + 8u * f;
         }
         over = (retro_get_unaligned_32be(v + 4) + 7) & ~7u;
         retro_set_unaligned_32be(v + 4, over + 8);
         return over;
      default:
         if (g < 8)
         {
            v[0] = (uint8_t)(g + 1);
            return retro_get_unaligned_32be(v + 8) + 4u * g;
         }
         over = retro_get_unaligned_32be(v + 4);
         retro_set_unaligned_32be(v + 4, over + 4);
         return over;
   }
}

static int32_t pad(char *out, int32_t max, int32_t n, char c)
{
   int32_t k;
   if (n > max)
      n = max;
   if (n > 32)
      memset(out, c, (size_t)n);
   else
      for (k = 0; k < n; k++)
         out[k] = c;
   return n;
}

/* %s; precision < 0 is none */
static int32_t put_str(uint8_t *base, char *out, int32_t max, uint32_t addr,
      int32_t width, int32_t prec)
{
   const char *data = "(null)";
   uint64_t avail   = 6;
   uint64_t n;
   const char *z;
   int32_t len;
   int32_t olen     = 0;
   if (max <= 0)
      return 0;
   if (addr)
   {
      data  = (const char*)base + addr;
      avail = GSPACE - addr;
   }
   else if (prec > 6)
      prec = 6;
   n = avail;
   if (prec >= 0 && (uint64_t)prec < n)
      n = (uint64_t)prec;
   if (n > 0x7FFFFFFF)
      n = 0x7FFFFFFF;
   z   = (const char*)memchr(data, 0, (size_t)n);
   len = z ? (int32_t)(z - data) : (int32_t)n;
   if (width > 0)
   {
      int32_t pl = width - len;
      if (pl > max)
         pl = max;
      if (pl > 0)
      {
         pad(out, max, pl, ' ');
         out  += pl;
         max  -= pl;
         olen += pl;
      }
   }
   if (len > max)
      len = max;
   memcpy(out, data, (size_t)len);
   olen += len;
   if (width < 0)
   {
      int32_t pl = -width - len;
      if (pl > max - len)
         pl = max - len;
      if (pl > 0)
         olen += pad(out + len, max - len, pl, ' ');
   }
   return olen;
}

/* %c */
static int32_t put_char(char *out, int32_t max, char c, int32_t width)
{
   int32_t olen = 0;
   if (max <= 0)
      return 0;
   if (width > 0)
   {
      int32_t pl = width - 1;
      if (pl > max)
         pl = max;
      if (pl > 0)
      {
         pad(out, max, pl, ' ');
         out  += pl;
         max  -= pl;
         olen += pl;
      }
   }
   if (max > 0)
   {
      *out = c;
      olen++;
   }
   if (width < 0)
   {
      int32_t pl = -width - 1;
      if (pl > max - 1)
         pl = max - 1;
      if (pl > 0)
         olen += pad(out + 1, max - 1, pl, ' ');
   }
   return olen;
}

/* the integers; precision < 0 is none */
static int32_t put_int(char *out, int32_t max, bool neg, uint64_t value,
      bool hex, bool upper, bool alt, int32_t width, int32_t prec, char padc)
{
   static const char lower_digits[] = "0123456789abcdef";
   static const char upper_digits[] = "0123456789ABCDEF";
   const char *digits = upper ? upper_digits : lower_digits;
   char buf[24];
   int32_t count = 0;
   int32_t zeroes = 0;
   int32_t numlen;
   int32_t olen = 0;
   int32_t n;
   int32_t k;
   bool zero_pad;
   bool prefix = false;
   uint64_t v = value;
   if (max <= 0)
      return 0;
   if (hex)
   {
      do
      {
         buf[count++] = digits[v & 0xF];
         v >>= 4;
      } while (v);
   }
   else
   {
      do
      {
         buf[count++] = (char)('0' + (int)(v % 10));
         v /= 10;
      } while (v);
   }
   /* "%.0d" of 0 */
   if (prec == 0 && !neg && !value)
      count = 0;
   if (prec > count)
      zeroes = prec - count;
   numlen = count + zeroes;
   if (neg)
      numlen++;
   if (hex && alt && max >= 2 && value)
      numlen += 2;
   /* zeroes from the width go between the sign and the number */
   zero_pad = width > 0 && padc == '0' && prec < 0;
   if (width > 0 && !zero_pad)
   {
      n = width - numlen;
      if (n > max)
         n = max;
      if (n > 0)
      {
         pad(out, max, n, ' ');
         out  += n;
         max  -= n;
         olen += n;
      }
   }
   if (neg && max > 0)
   {
      *out++ = '-';
      max--;
      olen++;
   }
   if (hex && alt && max >= 2 && value)
   {
      out[0] = '0';
      out[1] = upper ? 'X' : 'x';
      out   += 2;
      max   -= 2;
      olen  += 2;
      prefix = true;
   }
   if (zero_pad)
   {
      n = width - (count + (neg ? 1 : 0));
      if (prefix)
         n -= 2;
      if (n > max)
         n = max;
      if (n > 0)
      {
         pad(out, max, n, '0');
         out  += n;
         max  -= n;
         olen += n;
      }
   }
   else if (zeroes > 0)
   {
      n = zeroes;
      if (n > max)
         n = max;
      if (n > 0)
      {
         pad(out, max, n, '0');
         out  += n;
         max  -= n;
         olen += n;
      }
   }
   n = count;
   if (n > max)
      n = max;
   for (k = 0; k < n; k++)
      out[k] = buf[count - 1 - k];
   out  += n;
   max  -= n;
   olen += n;
   if (width < 0)
   {
      n = -width - numlen;
      if (n > max)
         n = max;
      if (n > 0)
         olen += pad(out, max, n, ' ');
   }
   return olen;
}

#define GPF_LEFT  1
#define GPF_PLUS  2
#define GPF_SPACE 4
#define GPF_ALT   8
#define GPF_ZERO  16

/* %f, %g, %G: the host's digits, the width put on here */
static int32_t put_float(char *out, int32_t max, double d, char conv,
      unsigned flags, int32_t width, int32_t prec)
{
   char tmp[GPRINTF_FLOAT_PREC_MAX + 400];
   char f[16];
   int32_t len;
   int32_t fl = 0;
   int32_t olen = 0;
   int32_t n;
   int32_t lead = 0;
   bool left = (flags & GPF_LEFT) != 0 || width < 0;
   if (width < 0)
      width = -width;
   f[fl++] = '%';
   if (flags & GPF_PLUS)
      f[fl++] = '+';
   if (flags & GPF_SPACE)
      f[fl++] = ' ';
   if (flags & GPF_ALT)
      f[fl++] = '#';
   if (prec >= 0)
   {
      if (prec > GPRINTF_FLOAT_PREC_MAX)
         prec = GPRINTF_FLOAT_PREC_MAX;
      f[fl++] = '.';
      f[fl++] = '*';
   }
   f[fl++] = conv;
   f[fl]   = '\0';
   if (prec >= 0)
      len = (int32_t)sprintf(tmp, f, (int)prec, d);
   else
      len = (int32_t)sprintf(tmp, f, d);
   if (len < 0)
      len = 0;
   n = width - len;
   if (n > 0 && !left && (flags & GPF_ZERO))
   {
      /* the zeroes after the sign, a number's only */
      if (tmp[0] == '-' || tmp[0] == '+' || tmp[0] == ' ')
         lead = 1;
      if (tmp[lead] >= '0' && tmp[lead] <= '9')
      {
         if (lead && max > 0)
         {
            *out++ = tmp[0];
            max--;
            olen++;
         }
         n = pad(out, max, n, '0');
         out  += n;
         max  -= n;
         olen += n;
         n     = 0;
      }
      else
         lead = 0;
   }
   if (n > 0 && !left)
   {
      n = pad(out, max, n, ' ');
      out  += n;
      max  -= n;
      olen += n;
      n     = 0;
   }
   len -= lead;
   if (len > max)
      len = max;
   memcpy(out, tmp + lead, (size_t)len);
   out  += len;
   max  -= len;
   olen += len;
   if (n > 0)
      olen += pad(out, max, n, ' ');
   return olen;
}

static int32_t field_digits(const char *s, uint64_t *i, uint64_t lim)
{
   int32_t v = 0;
   while (*i < lim && s[*i] >= '0' && s[*i] <= '9')
   {
      if (v <= GPRINTF_FIELD_MAX / 10)
         v = v * 10 + (s[*i] - '0');
      if (v > GPRINTF_FIELD_MAX)
         v = GPRINTF_FIELD_MAX;
      (*i)++;
   }
   return v;
}

static int32_t field_arg(uint8_t *base, uint32_t va)
{
   int32_t v = (int32_t)rd32(base, gva_arg(base, va, GVA_INT32));
   if (v > GPRINTF_FIELD_MAX)
      v = GPRINTF_FIELD_MAX;
   if (v < -GPRINTF_FIELD_MAX)
      v = -GPRINTF_FIELD_MAX;
   return v;
}

int32_t gprintf_format(uint8_t *base, uint32_t fmt, char *out, int32_t max,
      uint32_t va)
{
   const char *s = (const char*)base + fmt;
   uint64_t lim  = GSPACE - fmt;
   uint64_t i    = 0;
   int32_t w     = 0;
   if (max <= 0)
      return 0;
   if (!fmt)
      lim = 0;
#define FC(k) ((i + (k)) < lim ? s[i + (k)] : '\0')
   while (FC(0))
   {
      unsigned flags = 0;
      char padc      = ' ';
      int32_t width;
      int32_t prec   = -1;
      char c0;
      char c1;
      char c2;
      if (s[i] != '%')
      {
         /* the run of text up to the next specifier */
         uint64_t n = lim - i;
         uint64_t k = 0;
         if (w >= max)
            break;
         if (n > (uint64_t)(max - w))
            n = (uint64_t)(max - w);
         /* eight bytes at a time while none is 0 or '%' */
         while (k + 8 <= n)
         {
            uint64_t v;
            uint64_t x;
            memcpy(&v, s + i + k, 8);
            x = v ^ (GPF_ONES * '%');
            if (((v - GPF_ONES) & ~v & (GPF_ONES << 7))
                  | ((x - GPF_ONES) & ~x & (GPF_ONES << 7)))
               break;
            memcpy(out + w + k, &v, 8);
            k += 8;
         }
         while (k < n && s[i + k] && s[i + k] != '%')
         {
            out[w + k] = s[i + k];
            k++;
         }
         w += (int32_t)k;
         i += k;
         continue;
      }
      i++;
      if (FC(0) == '%')
      {
         if (w >= max)
            break;
         out[w++] = '%';
         i++;
         continue;
      }
      if (FC(0) == '-')
      {
         flags |= GPF_LEFT;
         i++;
      }
      if (FC(0) == '+')
      {
         flags |= GPF_PLUS;
         i++;
      }
      if (FC(0) == ' ')
      {
         flags |= GPF_SPACE;
         i++;
      }
      if (FC(0) == '#')
      {
         flags |= GPF_ALT;
         i++;
      }
      if (FC(0) == '0')
      {
         flags |= GPF_ZERO;
         padc = '0';
         i++;
      }
      if (FC(0) == '*')
      {
         i++;
         width = field_arg(base, va);
         if ((flags & GPF_LEFT) && width > 0)
            width = -width;
      }
      else
      {
         width = field_digits(s, &i, lim);
         if (flags & GPF_LEFT)
            width = -width;
      }
      if (FC(0) == '.')
      {
         i++;
         if (FC(0) == '*')
         {
            prec = field_arg(base, va);
            if (prec < 0)
               prec = -1;
            i++;
         }
         else
            prec = field_digits(s, &i, lim);
      }
      c0 = FC(0);
      c1 = c0 ? FC(1) : '\0';
      c2 = c1 ? FC(2) : '\0';
      if (c0 == 'l' && c1 == 'l' && (c2 == 'd' || c2 == 'i'))
      {
         int64_t v = (int64_t)rd64(base, gva_arg(base, va, GVA_INT64));
         i += 3;
         if (v >= 0)
            w += put_int(out + w, max - w, false, (uint64_t)v, false, false,
                  false, width, prec, padc);
         else
            w += put_int(out + w, max - w, true, ~(uint64_t)v + 1, false,
                  false, false, width, prec, padc);
      }
      else if (c0 == 'l' && c1 == 'l' && c2 == 'u')
      {
         uint64_t v = rd64(base, gva_arg(base, va, GVA_INT64));
         i += 3;
         w += put_int(out + w, max - w, false, v, false, false, false,
               width, prec, padc);
      }
      else if (c0 == 'd' || c0 == 'i'
            || (c0 == 'l' && (c1 == 'd' || c1 == 'i')))
      {
         int32_t v = (int32_t)rd32(base, gva_arg(base, va, GVA_INT32));
         i += (c0 == 'l') ? 2 : 1;
         w += put_int(out + w, max - w, v < 0,
               v < 0 ? (uint64_t)(-(int64_t)v) : (uint64_t)v, false, false,
               false, width, prec, padc);
      }
      else if (c0 == 'u' || (c0 == 'l' && c1 == 'u'))
      {
         uint32_t v = rd32(base, gva_arg(base, va, GVA_INT32));
         i += (c0 == 'l') ? 2 : 1;
         w += put_int(out + w, max - w, false, v, false, false, false,
               width, prec, padc);
      }
      else if (c0 == 'l' && c1 == 'l' && (c2 == 'x' || c2 == 'X'))
      {
         uint64_t v = rd64(base, gva_arg(base, va, GVA_INT64));
         i += 3;
         w += put_int(out + w, max - w, false, v, true, c2 == 'X',
               (flags & GPF_ALT) != 0, width, prec, padc);
      }
      else if (c0 == 'x' || c0 == 'X')
      {
         uint32_t v = rd32(base, gva_arg(base, va, GVA_INT32));
         i++;
         w += put_int(out + w, max - w, false, v, true, c0 == 'X',
               (flags & GPF_ALT) != 0, width, prec, padc);
      }
      else if (c0 == 'p')
      {
         uint32_t v = rd32(base, gva_arg(base, va, GVA_INT32));
         i++;
         if (prec < 0)
            prec = 8;
         w += put_int(out + w, max - w, false, v, true, false, true,
               width, prec, padc);
      }
      else if (c0 == 's')
      {
         uint32_t a = rd32(base, gva_arg(base, va, GVA_INT32));
         i++;
         w += put_str(base, out + w, max - w, a, width, prec);
      }
      else if (c0 == 'c')
      {
         char c = (char)rd32(base, gva_arg(base, va, GVA_INT32));
         i++;
         w += put_char(out + w, max - w, c, width);
      }
      else if (c0 == 'f' || c0 == 'g' || c0 == 'G'
            || (c0 == 'l' && c1 == 'f'))
      {
         uint64_t bits = rd64(base, gva_arg(base, va, GVA_DOUBLE));
         double d;
         memcpy(&d, &bits, sizeof(d));
         i += (c0 == 'l') ? 2 : 1;
         w += put_float(out + w, max - w, d, c0 == 'l' ? 'f' : c0, flags,
               width, prec);
      }
      else
         break;
   }
#undef FC
   if (w > max - 1)
      w = max - 1;
   out[w] = '\0';
   return w;
}

void gconsole_write(gconsole_line_t *l, const char *msg, uint32_t len,
      gconsole_flush_t flush, void *ctx)
{
   while (len)
   {
      char c = *msg++;
      len--;
      if (c == '\r')
         continue;
      if (c == '\n')
      {
         flush(ctx, l->line, l->len);
         l->len = 0;
         continue;
      }
      l->line[l->len++] = c;
      if (l->len >= GCONSOLE_LINE)
      {
         flush(ctx, l->line, l->len);
         l->len = 0;
      }
   }
}
