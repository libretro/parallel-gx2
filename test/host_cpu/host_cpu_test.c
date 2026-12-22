/* What the host's processor offers (src/Common/host_cpu.c): recorded
 * CPUID leaves decided on as the recompiler needs - a leaf past the
 * processor's last read as nothing, the AVX family only where the OS
 * keeps YMM state, PEXT fast on Intel and on AMD from Zen 3, the brand
 * string - the list of extensions as the log gives it, and on Linux x86
 * this machine's answer against /proc/cpuinfo. C89, as the C89 lane
 * builds it. */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "Common/host_cpu.h"

static int s_failures;

#define CHECK(c) do { if (!(c)) { fprintf(stderr, "%s:%d: %s\n", \
   __FILE__, __LINE__, #c); s_failures++; } } while (0)

#define INTEL_B 0x756E6547u
#define INTEL_D 0x49656E69u
#define INTEL_C 0x6C65746Eu
#define AMD_B   0x68747541u
#define AMD_D   0x69746E65u
#define AMD_C   0x444D4163u

/* a modern processor with everything, the OS keeping YMM state */
static void everything(host_cpu_ids_t *ids, int amd, uint32_t family_eax)
{
   memset(ids, 0, sizeof(*ids));
   ids->leaf0[0] = 0x16;
   ids->leaf0[1] = amd ? AMD_B : INTEL_B;
   ids->leaf0[2] = amd ? AMD_C : INTEL_C;
   ids->leaf0[3] = amd ? AMD_D : INTEL_D;
   ids->leaf1[0] = family_eax;
   ids->leaf1[2] = (1u << 9) | (1u << 19) | (1u << 22) | (1u << 25)
      | (1u << 27) | (1u << 28);
   ids->leaf7[1] = (1u << 5) | (1u << 8);
   ids->ext0[0]  = 0x80000008u;
   ids->ext1[2]  = 1u << 5;
   ids->ext7[3]  = 1u << 8;
   ids->xcr0     = 7;
   memcpy(ids->brand, "  Test CPU @ 1.00GHz", 21);
}

static void test_decode(void)
{
   host_cpu_ids_t ids;
   host_cpu_t c;

   everything(&ids, 0, 0x000906EA);
   host_cpu_decode(&ids, &c);
   CHECK(c.ssse3 && c.sse4_1 && c.movbe && c.aesni && c.avx && c.avx2
         && c.bmi2 && c.lzcnt && c.invariant_tsc && c.fast_pext);
   CHECK(strcmp(c.name, "  Test CPU @ 1.00GHz") == 0);

   /* the OS keeps no YMM state: no AVX, no AVX2, BMI2 still */
   ids.xcr0 = 3;
   host_cpu_decode(&ids, &c);
   CHECK(!c.avx && !c.avx2 && c.bmi2 && c.sse4_1);
   /* nor without OSXSAVE, whatever XCR0 was read as */
   ids.xcr0 = 7;
   ids.leaf1[2] &= ~(1u << 27);
   host_cpu_decode(&ids, &c);
   CHECK(!c.avx && !c.avx2);
   ids.leaf1[2] |= 1u << 27;
   /* AVX2 without AVX is no AVX2 */
   ids.leaf1[2] &= ~(1u << 28);
   host_cpu_decode(&ids, &c);
   CHECK(!c.avx && !c.avx2);

   /* a processor whose last leaf is 6: leaf 7 is not its */
   everything(&ids, 0, 0x000206A7);
   ids.leaf0[0] = 6;
   host_cpu_decode(&ids, &c);
   CHECK(!c.avx2 && !c.bmi2 && !c.fast_pext && c.avx);
   /* no extended leaves past 0x80000004, or none at all */
   everything(&ids, 0, 0x000906EA);
   ids.ext0[0] = 0x80000006u;
   host_cpu_decode(&ids, &c);
   CHECK(c.lzcnt && !c.invariant_tsc && c.name[0] == ' ');
   ids.ext0[0] = 0x80000004u;
   host_cpu_decode(&ids, &c);
   CHECK(c.lzcnt && !c.invariant_tsc && c.name[0] == ' ');
   ids.ext0[0] = 0x80000003u;
   host_cpu_decode(&ids, &c);
   CHECK(c.lzcnt && c.name[0] == '\0');
   ids.ext0[0] = 0x80000000u;
   host_cpu_decode(&ids, &c);
   CHECK(!c.lzcnt && !c.invariant_tsc && c.name[0] == '\0');
   ids.ext0[0] = 0x16; /* an answer from the basic range: none */
   host_cpu_decode(&ids, &c);
   CHECK(!c.lzcnt && !c.invariant_tsc && c.name[0] == '\0');
   /* no leaf 1 */
   everything(&ids, 0, 0x000906EA);
   ids.leaf0[0] = 0;
   host_cpu_decode(&ids, &c);
   CHECK(!c.ssse3 && !c.avx && !c.bmi2 && !c.movbe);

   /* PEXT: AMD from family 0x19, Intel always */
   everything(&ids, 1, 0x00800F82); /* Zen+ 0x17 */
   host_cpu_decode(&ids, &c);
   CHECK(c.bmi2 && !c.fast_pext);
   everything(&ids, 1, 0x00A20F10); /* Zen 3 0x19 */
   host_cpu_decode(&ids, &c);
   CHECK(c.fast_pext);
   everything(&ids, 1, 0x00B40F40); /* Zen 5 0x1A */
   host_cpu_decode(&ids, &c);
   CHECK(c.fast_pext);
   everything(&ids, 1, 0x00A20F10);
   ids.leaf0[1] = 0x12345678u; /* neither */
   host_cpu_decode(&ids, &c);
   CHECK(c.bmi2 && !c.fast_pext);
   everything(&ids, 1, 0x00A20F10);
   ids.leaf7[1] = 1u << 5;
   host_cpu_decode(&ids, &c);
   CHECK(!c.bmi2 && !c.fast_pext);
}

static void test_extensions(void)
{
   host_cpu_ids_t ids;
   host_cpu_t c;
   char s[200];
   everything(&ids, 0, 0x000906EA);
   host_cpu_decode(&ids, &c);
   CHECK(host_cpu_extensions(&c, s, sizeof(s)) == strlen(s));
   CHECK(strcmp(s, "SSSE3, SSE4.1, AVX, AVX2, LZCNT, MOVBE, BMI2, AES-NI, INVARIANT-TSC") == 0);
   c.avx = c.avx2 = c.ssse3 = c.invariant_tsc = false;
   host_cpu_extensions(&c, s, sizeof(s));
   CHECK(strcmp(s, "SSE4.1, LZCNT, MOVBE, BMI2, AES-NI") == 0);
   /* no room: whole names only */
   CHECK(host_cpu_extensions(&c, s, 14) == 13 && strcmp(s, "SSE4.1, LZCNT") == 0);
   CHECK(host_cpu_extensions(&c, s, 13) == 6 && strcmp(s, "SSE4.1") == 0);
   CHECK(host_cpu_extensions(&c, s, 1) == 0 && s[0] == '\0');
   memset(&c, 0, sizeof(c));
   CHECK(host_cpu_extensions(&c, s, sizeof(s)) == 0 && s[0] == '\0');
}

#if defined(__linux__) && (defined(__x86_64__) || defined(__i386__))
static int has_flag(const char *flags, const char *name)
{
   const size_t n = strlen(name);
   const char *p  = flags;
   while ((p = strstr(p, name)))
   {
      if ((p == flags || p[-1] == ' ') && (p[n] == ' ' || p[n] == '\n' || !p[n]))
         return 1;
      p += n;
   }
   return 0;
}

static void test_this_machine(void)
{
   static char line[8192];
   FILE *f = fopen("/proc/cpuinfo", "r");
   host_cpu_t c;
   int found = 0;
   if (!f)
      return;
   while (fgets(line, sizeof(line), f))
      if (!strncmp(line, "flags", 5))
      {
         found = 1;
         break;
      }
   fclose(f);
   if (!found)
      return;
   host_cpu_detect(&c);
   CHECK(c.ssse3 == has_flag(line, "ssse3"));
   CHECK(c.sse4_1 == has_flag(line, "sse4_1"));
   CHECK(c.avx == has_flag(line, "avx"));
   CHECK(c.avx2 == has_flag(line, "avx2"));
   CHECK(c.bmi2 == has_flag(line, "bmi2"));
   CHECK(c.movbe == has_flag(line, "movbe"));
   CHECK(c.aesni == has_flag(line, "aes"));
   CHECK(c.lzcnt == has_flag(line, "abm"));
   CHECK(c.invariant_tsc == (has_flag(line, "constant_tsc") && has_flag(line, "nonstop_tsc")));
   printf("host_cpu_test: this machine: %s\n", c.name);
}
#else
static void test_this_machine(void)
{
   host_cpu_t c;
   host_cpu_detect(&c);
#if !defined(__x86_64__) && !defined(__i386__) && !defined(_M_X64) && !defined(_M_IX86)
   CHECK(!c.ssse3 && !c.avx && !c.bmi2);
#endif
   CHECK(memchr(c.name, '\0', sizeof(c.name)) != NULL);
}
#endif

int main(void)
{
   test_decode();
   test_extensions();
   test_this_machine();
   if (s_failures)
   {
      fprintf(stderr, "host_cpu_test: %d failed\n", s_failures);
      return 1;
   }
   printf("host_cpu_test: all passed\n");
   return 0;
}
