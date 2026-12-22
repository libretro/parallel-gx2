/* What the host's processor offers (host_cpu.h) */

#include <string.h>

#if defined(__APPLE__)
#include <sys/types.h>
#include <sys/sysctl.h>
#endif

#if defined(__x86_64__) || defined(__i386__) || defined(_M_X64) || defined(_M_IX86)
#define HOST_CPU_X86
#if defined(_MSC_VER)
#include <intrin.h>
#endif
#endif

#include "host_cpu.h"

#ifdef HOST_CPU_X86
static void host_cpuid(uint32_t leaf, uint32_t sub, uint32_t r[4])
{
#if defined(_MSC_VER)
   int v[4];
#if _MSC_VER >= 1600
   __cpuidex(v, (int)leaf, (int)sub);
#else
   (void)sub;
   __cpuid(v, (int)leaf);
#endif
   r[0] = (uint32_t)v[0];
   r[1] = (uint32_t)v[1];
   r[2] = (uint32_t)v[2];
   r[3] = (uint32_t)v[3];
#elif defined(__GNUC__)
   /* EBX by hand: it may be the PIC register */
#if defined(__x86_64__)
   __asm__ volatile ("mov %%rbx, %%rsi\n\tcpuid\n\txchg %%rbx, %%rsi"
         : "=a"(r[0]), "=S"(r[1]), "=c"(r[2]), "=d"(r[3])
         : "a"(leaf), "c"(sub));
#else
   __asm__ volatile ("mov %%ebx, %%esi\n\tcpuid\n\txchg %%ebx, %%esi"
         : "=a"(r[0]), "=S"(r[1]), "=c"(r[2]), "=d"(r[3])
         : "a"(leaf), "c"(sub));
#endif
#else
   (void)leaf;
   (void)sub;
   memset(r, 0, 4 * sizeof(r[0]));
#endif
}

static uint64_t host_xgetbv(void)
{
#if defined(_MSC_VER) && (_MSC_FULL_VER >= 160040219)
   return (uint64_t)_xgetbv(0);
#elif defined(__GNUC__)
   uint32_t lo, hi;
   /* the instruction's bytes: assemblers that predate it */
   __asm__ volatile (".byte 0x0f, 0x01, 0xd0" : "=a"(lo), "=d"(hi) : "c"(0));
   return ((uint64_t)hi << 32) | lo;
#else
   return 0;
#endif
}
#endif

void host_cpu_read(host_cpu_ids_t *ids)
{
   memset(ids, 0, sizeof(*ids));
#ifdef HOST_CPU_X86
   host_cpuid(0, 0, ids->leaf0);
   if (ids->leaf0[0] >= 1)
   {
      host_cpuid(1, 0, ids->leaf1);
      /* OSXSAVE: XGETBV is there to ask */
      if (ids->leaf1[2] & (1u << 27))
         ids->xcr0 = host_xgetbv();
   }
   if (ids->leaf0[0] >= 7)
      host_cpuid(7, 0, ids->leaf7);
   host_cpuid(0x80000000u, 0, ids->ext0);
   if (ids->ext0[0] >= 0x80000001u)
      host_cpuid(0x80000001u, 0, ids->ext1);
   if (ids->ext0[0] >= 0x80000004u)
   {
      host_cpuid(0x80000002u, 0, ids->brand[0]);
      host_cpuid(0x80000003u, 0, ids->brand[1]);
      host_cpuid(0x80000004u, 0, ids->brand[2]);
   }
   if (ids->ext0[0] >= 0x80000007u)
      host_cpuid(0x80000007u, 0, ids->ext7);
#endif
}

#define BIT(v, n) ((((v) >> (n)) & 1u) != 0)

void host_cpu_decode(const host_cpu_ids_t *ids, host_cpu_t *out)
{
   const uint32_t max     = ids->leaf0[0];
   /* an answer outside the extended range is below every check here */
   const uint32_t ext_max = ids->ext0[0];
   uint32_t family;
   bool intel, amd, ymm;
   memset(out, 0, sizeof(*out));

   if (max >= 1)
   {
      const uint32_t c = ids->leaf1[2];
      out->ssse3  = BIT(c, 9);
      out->sse4_1 = BIT(c, 19);
      out->movbe  = BIT(c, 22);
      out->aesni  = BIT(c, 25);
      /* the OS saves XMM and YMM state: XCR0 bits 1 and 2 */
      ymm      = BIT(c, 27) && (ids->xcr0 & 6u) == 6u;
      out->avx = BIT(c, 28) && ymm;
      if (max >= 7)
      {
         out->avx2 = BIT(ids->leaf7[1], 5) && out->avx;
         out->bmi2 = BIT(ids->leaf7[1], 8);
      }
   }
   if (ext_max >= 0x80000001u)
      out->lzcnt = BIT(ids->ext1[2], 5);
   if (ext_max >= 0x80000007u)
      out->invariant_tsc = BIT(ids->ext7[3], 8);

   /* PEXT is microcoded, and slow, on AMD before Zen 3 */
   family = (ids->leaf1[0] >> 8) & 0xF;
   if (family == 0xF)
      family += (ids->leaf1[0] >> 20) & 0xFF;
   intel = ids->leaf0[1] == 0x756E6547u && ids->leaf0[3] == 0x49656E69u
      && ids->leaf0[2] == 0x6C65746Eu; /* GenuineIntel */
   amd   = ids->leaf0[1] == 0x68747541u && ids->leaf0[3] == 0x69746E65u
      && ids->leaf0[2] == 0x444D4163u; /* AuthenticAMD */
   out->fast_pext = out->bmi2 && (intel || (amd && family >= 0x19));

   if (ext_max >= 0x80000004u)
   {
      int i, j;
      for (i = 0; i < 3; i++)
         for (j = 0; j < 4; j++)
         {
            const uint32_t w = ids->brand[i][j];
            char *p          = out->name + i * 16 + j * 4;
            p[0] = (char)(w & 0xFF);
            p[1] = (char)((w >> 8) & 0xFF);
            p[2] = (char)((w >> 16) & 0xFF);
            p[3] = (char)(w >> 24);
         }
      out->name[48] = '\0';
   }
}

void host_cpu_detect(host_cpu_t *out)
{
   host_cpu_ids_t ids;
   host_cpu_read(&ids);
   host_cpu_decode(&ids, out);
#if defined(__APPLE__)
   {
      /* the system's name, Apple silicon's too */
      char name[sizeof(out->name)];
      size_t len = sizeof(name);
      if (sysctlbyname("machdep.cpu.brand_string", name, &len, NULL, 0) == 0 && len > 0)
      {
         name[sizeof(name) - 1] = '\0';
         memcpy(out->name, name, sizeof(name));
      }
   }
#endif
}

size_t host_cpu_extensions(const host_cpu_t *cpu, char *out, size_t size)
{
   static const char *const names[] = { "SSSE3", "SSE4.1", "AVX", "AVX2",
      "LZCNT", "MOVBE", "BMI2", "AES-NI", "INVARIANT-TSC" };
   bool has[9];
   size_t len = 0;
   int i;
   has[0] = cpu->ssse3;
   has[1] = cpu->sse4_1;
   has[2] = cpu->avx;
   has[3] = cpu->avx2;
   has[4] = cpu->lzcnt;
   has[5] = cpu->movbe;
   has[6] = cpu->bmi2;
   has[7] = cpu->aesni;
   has[8] = cpu->invariant_tsc;
   if (!size)
      return 0;
   out[0] = '\0';
   for (i = 0; i < 9; i++)
   {
      size_t n;
      if (!has[i])
         continue;
      n = strlen(names[i]);
      if (len + (len ? 2 : 0) + n + 1 > size)
         break;
      if (len)
      {
         out[len++] = ',';
         out[len++] = ' ';
      }
      memcpy(out + len, names[i], n + 1);
      len += n;
   }
   return len;
}
