/* A draw's indices as the host takes them (latte_indices.h). C89. */

#include <retro_endianness.h>

#include "latte_indices.h"

#if defined(__x86_64__) || defined(_M_X64)
#define LIDX_X86 1
#include <immintrin.h>
#if defined(__GNUC__) || defined(__clang__)
#define LIDX_AVX2  __attribute__((target("avx2")))
#define LIDX_SSE41 __attribute__((target("sse4.1")))
#else
#define LIDX_AVX2
#define LIDX_SSE41
#endif
#elif defined(__aarch64__) || defined(_M_ARM64)
#define LIDX_NEON 1
#include <arm_neon.h>
#endif

#define RD16BE(p) retro_be_to_cpu16(*(const uint16_t*)(p))
#define RD32BE(p) retro_be_to_cpu32(*(const uint32_t*)(p))
#define RD16LE(p) retro_le_to_cpu16(*(const uint16_t*)(p))
#define RD32LE(p) retro_le_to_cpu32(*(const uint32_t*)(p))

static uint32_t auto_max(uint32_t count)
{
   return count ? count - 1 : 0;
}

/* the guest's of one type and endian: a copy, quads, a quad strip, a line
 * loop and a fan; and the largest index but the restart one */
#define LIDX_CONVERTERS(SUF, T, SZ, RD) \
static void copy_##SUF(const uint8_t *in, T *dst, uint32_t count, \
      uint32_t *mx) \
{ \
   uint32_t i; \
   uint32_t m = *mx; \
   for (i = 0; i < count; i++) \
   { \
      T v = (T)RD(in + (size_t)i * SZ); \
      dst[i] = v; \
      if (v > m) \
         m = v; \
   } \
   *mx = m; \
} \
static void quads_##SUF(const uint8_t *in, T *dst, uint32_t count, \
      uint32_t *mx) \
{ \
   uint32_t q; \
   uint32_t m = *mx; \
   for (q = 0; q < count / 4; q++) \
   { \
      const uint8_t *s = in + (size_t)q * 4 * SZ; \
      T i0 = (T)RD(s); \
      T i1 = (T)RD(s + SZ); \
      T i2 = (T)RD(s + 2 * SZ); \
      T i3 = (T)RD(s + 3 * SZ); \
      if (i0 > m) m = i0; \
      if (i1 > m) m = i1; \
      if (i2 > m) m = i2; \
      if (i3 > m) m = i3; \
      dst[0] = i0; dst[1] = i1; dst[2] = i2; \
      dst[3] = i0; dst[4] = i2; dst[5] = i3; \
      dst += 6; \
   } \
   *mx = m; \
} \
static void quad_strip_##SUF(const uint8_t *in, T *dst, uint32_t count, \
      uint32_t *mx) \
{ \
   uint32_t q; \
   uint32_t m = *mx; \
   if (count <= 3) \
      return; \
   for (q = 0; q < (count - 2) / 2; q++) \
   { \
      const uint8_t *s = in + (size_t)q * 2 * SZ; \
      T i0 = (T)RD(s); \
      T i1 = (T)RD(s + SZ); \
      T i2 = (T)RD(s + 2 * SZ); \
      T i3 = (T)RD(s + 3 * SZ); \
      if (i0 > m) m = i0; \
      if (i1 > m) m = i1; \
      if (i2 > m) m = i2; \
      if (i3 > m) m = i3; \
      dst[0] = i0; dst[1] = i1; dst[2] = i2; \
      dst[3] = i2; dst[4] = i1; dst[5] = i3; \
      dst += 6; \
   } \
   *mx = m; \
} \
static void line_loop_##SUF(const uint8_t *in, T *dst, uint32_t count, \
      uint32_t *mx) \
{ \
   if (!count) \
      return; \
   copy_##SUF(in, dst, count, mx); \
   dst[count] = (T)RD(in); \
} \
static void fan_##SUF(const uint8_t *in, T *dst, uint32_t count, \
      uint32_t *mx) \
{ \
   uint32_t i; \
   uint32_t m = *mx; \
   for (i = 0; i < count; i++) \
   { \
      uint32_t j = (i % 2 == 0) ? i / 2 : count - 1 - i / 2; \
      T v = (T)RD(in + (size_t)j * SZ); \
      if (v > m) \
         m = v; \
      dst[i] = v; \
   } \
   *mx = m; \
} \
static uint32_t max_but_##SUF(const uint8_t *in, uint32_t count, \
      uint32_t restart) \
{ \
   uint32_t i; \
   T r = (T)restart; \
   T m = (T)RD(in); \
   for (i = 0; i < count; i++) \
   { \
      T v = (T)RD(in + (size_t)i * SZ); \
      if (v != r && v > m) \
         m = v; \
   } \
   return m; \
}

LIDX_CONVERTERS(u16be, uint16_t, 2, RD16BE)
LIDX_CONVERTERS(u32be, uint32_t, 4, RD32BE)
LIDX_CONVERTERS(u16le, uint16_t, 2, RD16LE)
LIDX_CONVERTERS(u32le, uint32_t, 4, RD32LE)

/* the ones made for none */
#define LIDX_GENERATORS(SUF, T) \
static void gen_quads_##SUF(T *dst, uint32_t count) \
{ \
   uint32_t q; \
   for (q = 0; q < count / 4; q++) \
   { \
      T b = (T)(q * 4); \
      dst[0] = b; dst[1] = (T)(b + 1); dst[2] = (T)(b + 2); \
      dst[3] = b; dst[4] = (T)(b + 2); dst[5] = (T)(b + 3); \
      dst += 6; \
   } \
} \
static void gen_quad_strip_##SUF(T *dst, uint32_t count) \
{ \
   uint32_t q; \
   if (count <= 3) \
      return; \
   for (q = 0; q < (count - 2) / 2; q++) \
   { \
      T b = (T)(q * 2); \
      dst[0] = b; dst[1] = (T)(b + 1); dst[2] = (T)(b + 2); \
      dst[3] = (T)(b + 2); dst[4] = (T)(b + 1); dst[5] = (T)(b + 3); \
      dst += 6; \
   } \
} \
static void gen_line_loop_##SUF(T *dst, uint32_t count) \
{ \
   uint32_t i; \
   if (!count) \
      return; \
   for (i = 0; i < count; i++) \
      dst[i] = (T)i; \
   dst[count] = 0; \
} \
static void gen_fan_##SUF(T *dst, uint32_t count) \
{ \
   uint32_t i; \
   for (i = 0; i < count; i++) \
   { \
      T v = (T)i; \
      dst[i] = (v % 2 == 0) ? (T)(v / 2) : (T)(count - 1 - v / 2); \
   } \
}

LIDX_GENERATORS(u16, uint16_t)
LIDX_GENERATORS(u32, uint32_t)

#ifdef LIDX_X86
LIDX_AVX2
static void copy_u16be_avx2(const uint8_t *in, uint16_t *dst, uint32_t count,
      uint32_t *mx)
{
   uint32_t n = count >> 4;
   uint32_t i;
   if (n)
   {
      const __m256i swap = _mm256_set_epi8(30, 31, 28, 29, 26, 27, 24, 25,
            22, 23, 20, 21, 18, 19, 16, 17, 14, 15, 12, 13, 10, 11, 8, 9,
            6, 7, 4, 5, 2, 3, 0, 1);
      __m256i m = _mm256_setzero_si256();
      __m128i h;
      uint16_t lanes[8];
      for (i = 0; i < n; i++)
      {
         __m256i v = _mm256_loadu_si256((const __m256i*)(in + (size_t)i * 32));
         v = _mm256_shuffle_epi8(v, swap);
         _mm256_storeu_si256((__m256i*)(dst + (size_t)i * 16), v);
         m = _mm256_max_epu16(v, m);
      }
      h = _mm_max_epu16(_mm256_castsi256_si128(m), _mm256_extracti128_si256(m, 1));
      _mm_storeu_si128((__m128i*)lanes, h);
      for (i = 0; i < 8; i++)
         if (lanes[i] > *mx)
            *mx = lanes[i];
   }
   i = n << 4;
   copy_u16be(in + (size_t)i * 2, dst + i, count - i, mx);
}

LIDX_SSE41
static void copy_u16be_sse41(const uint8_t *in, uint16_t *dst,
      uint32_t count, uint32_t *mx)
{
   uint32_t n = count >> 3;
   uint32_t i;
   if (n)
   {
      const __m128i swap = _mm_set_epi8(14, 15, 12, 13, 10, 11, 8, 9, 6, 7,
            4, 5, 2, 3, 0, 1);
      __m128i m = _mm_setzero_si128();
      uint16_t lanes[8];
      for (i = 0; i < n; i++)
      {
         __m128i v = _mm_loadu_si128((const __m128i*)(in + (size_t)i * 16));
         v = _mm_shuffle_epi8(v, swap);
         m = _mm_max_epu16(m, v);
         _mm_storeu_si128((__m128i*)(dst + (size_t)i * 8), v);
      }
      _mm_storeu_si128((__m128i*)lanes, m);
      for (i = 0; i < 8; i++)
         if (lanes[i] > *mx)
            *mx = lanes[i];
   }
   i = n << 3;
   copy_u16be(in + (size_t)i * 2, dst + i, count - i, mx);
}

LIDX_AVX2
static void copy_u32be_avx2(const uint8_t *in, uint32_t *dst, uint32_t count,
      uint32_t *mx)
{
   uint32_t n = count >> 3;
   uint32_t i;
   if (n)
   {
      const __m256i swap = _mm256_set_epi8(28, 29, 30, 31, 24, 25, 26, 27,
            20, 21, 22, 23, 16, 17, 18, 19, 12, 13, 14, 15, 8, 9, 10, 11,
            4, 5, 6, 7, 0, 1, 2, 3);
      __m256i m = _mm256_setzero_si256();
      __m128i h;
      uint32_t lanes[4];
      for (i = 0; i < n; i++)
      {
         __m256i v = _mm256_loadu_si256((const __m256i*)(in + (size_t)i * 32));
         v = _mm256_shuffle_epi8(v, swap);
         _mm256_storeu_si256((__m256i*)(dst + (size_t)i * 8), v);
         m = _mm256_max_epu32(v, m);
      }
      h = _mm_max_epu32(_mm256_castsi256_si128(m), _mm256_extracti128_si256(m, 1));
      _mm_storeu_si128((__m128i*)lanes, h);
      for (i = 0; i < 4; i++)
         if (lanes[i] > *mx)
            *mx = lanes[i];
   }
   i = n << 3;
   copy_u32be(in + (size_t)i * 4, dst + i, count - i, mx);
}
#endif

#ifdef LIDX_NEON
static void copy_u16be_neon(const uint8_t *in, uint16_t *dst, uint32_t count,
      uint32_t *mx)
{
   uint32_t n = count >> 3;
   uint32_t i;
   if (n)
   {
      uint16x8_t m = vdupq_n_u16(0);
      uint32_t v;
      for (i = 0; i < n; i++)
      {
         uint16x8_t t = vld1q_u16((const uint16_t*)(in + (size_t)i * 16));
         t = vreinterpretq_u16_u8(vrev16q_u8(vreinterpretq_u8_u16(t)));
         m = vmaxq_u16(m, t);
         vst1q_u16(dst + (size_t)i * 8, t);
      }
      v = vmaxvq_u16(m);
      if (v > *mx)
         *mx = v;
   }
   i = n << 3;
   copy_u16be(in + (size_t)i * 2, dst + i, count - i, mx);
}

static void copy_u32be_neon(const uint8_t *in, uint32_t *dst, uint32_t count,
      uint32_t *mx)
{
   uint32_t n = count >> 2;
   uint32_t i;
   if (n)
   {
      uint32x4_t m = vdupq_n_u32(0);
      uint32_t v;
      for (i = 0; i < n; i++)
      {
         uint32x4_t t = vld1q_u32((const uint32_t*)(in + (size_t)i * 16));
         t = vreinterpretq_u32_u8(vrev32q_u8(vreinterpretq_u8_u32(t)));
         m = vmaxq_u32(m, t);
         vst1q_u32(dst + (size_t)i * 4, t);
      }
      v = vmaxvq_u32(m);
      if (v > *mx)
         *mx = v;
   }
   i = n << 2;
   copy_u32be(in + (size_t)i * 4, dst + i, count - i, mx);
}
#endif

static uint32_t index_size(uint32_t type)
{
   switch (type)
   {
      case LIDX_U16_LE:
      case LIDX_U16_BE:
         return 2;
      case LIDX_U32_LE:
      case LIDX_U32_BE:
         return 4;
      default:
         return 0;
   }
}

uint64_t lidx_output_size(uint32_t prim, uint32_t type, uint32_t count,
      int fan_strip)
{
   uint64_t n;
   uint32_t w = type == LIDX_AUTO ? 0 : index_size(type);
   switch (prim)
   {
      case LIDX_QUADS:
         n = (uint64_t)(count / 4) * 6;
         break;
      case LIDX_QUAD_STRIP:
         if (count <= 3)
            return 0;
         n = (uint64_t)((count - 2) / 2) * 6;
         break;
      case LIDX_LINE_LOOP:
         n = (uint64_t)count + 1;
         /* as many as the loop's: one more past 0xFFFF is 32-bit */
         if (type == LIDX_AUTO)
            return n * (n <= 0xFFFF ? 2 : 4);
         break;
      case LIDX_TRIANGLE_FAN:
         if (!fan_strip)
            return (uint64_t)count * w;
         n = count;
         break;
      default:
         return (uint64_t)count * w;
   }
   if (type == LIDX_AUTO)
      return n * (count <= 0xFFFF ? 2 : 4);
   return n * w;
}

void lidx_decode(const void *in, uint32_t type, uint32_t count,
      uint32_t prim, int fan_strip, uint32_t restart, int simd, void *out,
      lidx_result_t *r)
{
   const uint8_t *src = (const uint8_t*)in;
   uint32_t mx        = 0;
   int wide           = count > 0xFFFF;
   r->out_size        = type == LIDX_AUTO ? 0 : index_size(type);
   r->out_count       = count;
   if (prim == LIDX_QUADS || prim == LIDX_QUAD_STRIP || prim == LIDX_LINE_LOOP
         || (prim == LIDX_TRIANGLE_FAN && fan_strip))
   {
      if (type == LIDX_AUTO)
      {
         r->out_size = wide ? 4 : 2;
         mx          = auto_max(count);
         switch (prim)
         {
            case LIDX_QUADS:
               if (wide) gen_quads_u32((uint32_t*)out, count);
               else      gen_quads_u16((uint16_t*)out, count);
               break;
            case LIDX_QUAD_STRIP:
               if (wide) gen_quad_strip_u32((uint32_t*)out, count);
               else      gen_quad_strip_u16((uint16_t*)out, count);
               break;
            case LIDX_LINE_LOOP:
               if (wide) gen_line_loop_u32((uint32_t*)out, count);
               else      gen_line_loop_u16((uint16_t*)out, count);
               break;
            default:
               if (wide) gen_fan_u32((uint32_t*)out, count);
               else      gen_fan_u16((uint16_t*)out, count);
               break;
         }
      }
      else
      {
#define LIDX_TURN(F) \
         switch (type) \
         { \
            case LIDX_U16_BE: F##_u16be(src, (uint16_t*)out, count, &mx); break; \
            case LIDX_U32_BE: F##_u32be(src, (uint32_t*)out, count, &mx); break; \
            case LIDX_U16_LE: F##_u16le(src, (uint16_t*)out, count, &mx); break; \
            case LIDX_U32_LE: F##_u32le(src, (uint32_t*)out, count, &mx); break; \
            default: break; \
         }
         switch (prim)
         {
            case LIDX_QUADS:      LIDX_TURN(quads) break;
            case LIDX_QUAD_STRIP: LIDX_TURN(quad_strip) break;
            case LIDX_LINE_LOOP:  LIDX_TURN(line_loop) break;
            default:              LIDX_TURN(fan) break;
         }
#undef LIDX_TURN
      }
      if (prim == LIDX_QUADS)
         r->out_count = count / 4 * 6;
      else if (prim == LIDX_QUAD_STRIP)
         r->out_count = count >= 2 ? (count - 2) / 2 * 6 : 0;
      else if (prim == LIDX_LINE_LOOP)
         r->out_count = count + 1;
   }
   else
   {
      switch (type)
      {
         case LIDX_U16_BE:
#ifdef LIDX_X86
            if (simd >= LIDX_SIMD_AVX2)
               copy_u16be_avx2(src, (uint16_t*)out, count, &mx);
            else if (simd >= LIDX_SIMD_SSE41)
               copy_u16be_sse41(src, (uint16_t*)out, count, &mx);
            else
#elif defined(LIDX_NEON)
            if (simd >= 0)
               copy_u16be_neon(src, (uint16_t*)out, count, &mx);
            else
#endif
               copy_u16be(src, (uint16_t*)out, count, &mx);
            break;
         case LIDX_U32_BE:
#ifdef LIDX_X86
            if (simd >= LIDX_SIMD_AVX2)
               copy_u32be_avx2(src, (uint32_t*)out, count, &mx);
            else
#elif defined(LIDX_NEON)
            if (simd >= 0)
               copy_u32be_neon(src, (uint32_t*)out, count, &mx);
            else
#endif
               copy_u32be(src, (uint32_t*)out, count, &mx);
            break;
         case LIDX_U16_LE:
            copy_u16le(src, (uint16_t*)out, count, &mx);
            break;
         case LIDX_U32_LE:
            copy_u32le(src, (uint32_t*)out, count, &mx);
            break;
         default:
            break;
      }
   }
   /* the largest found the restart one: looked for again without it */
   if (mx == restart && count && type != LIDX_AUTO)
   {
      switch (type)
      {
         case LIDX_U16_BE: mx = max_but_u16be(src, count, restart); break;
         case LIDX_U32_BE: mx = max_but_u32be(src, count, restart); break;
         case LIDX_U16_LE: mx = max_but_u16le(src, count, restart); break;
         case LIDX_U32_LE: mx = max_but_u32le(src, count, restart); break;
         default: break;
      }
   }
   r->index_max = mx;
}
