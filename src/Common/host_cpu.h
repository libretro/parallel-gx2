#ifndef COMMON_HOST_CPU_H
#define COMMON_HOST_CPU_H

/* What the host's processor offers the recompiler, read once at start.
 * C89.
 *
 * Read in two steps so the decision can be checked on any machine: the
 * CPUID leaves and XCR0 are read as they are (host_cpu_read), then decided
 * on (host_cpu_decode), which only looks at a leaf the processor says it
 * has and only reports the AVX family where the OS keeps its state. */

#include <stddef.h>
#include <stdint.h>

#include <boolean.h>
#include <retro_common_api.h>

RETRO_BEGIN_DECLS

typedef struct host_cpu_ids
{
   uint32_t leaf0[4];    /* EAX EBX ECX EDX */
   uint32_t leaf1[4];
   uint32_t leaf7[4];    /* sub-leaf 0 */
   uint32_t ext0[4];     /* 0x80000000 */
   uint32_t ext1[4];
   uint32_t ext7[4];
   uint32_t brand[3][4]; /* 0x80000002..4 */
   uint64_t xcr0;        /* 0 where OSXSAVE is not set */
} host_cpu_ids_t;

typedef struct host_cpu
{
   bool ssse3;
   bool sse4_1;
   bool avx;
   bool avx2;
   bool lzcnt;
   bool movbe;
   bool bmi2;
   bool fast_pext;      /* PEXT rather than shifts and masks */
   bool aesni;
   bool invariant_tsc;
   char name[0x40];     /* empty if not known */
} host_cpu_t;

/* zero for every leaf on a processor that is not x86 */
void host_cpu_read(host_cpu_ids_t *ids);
void host_cpu_decode(const host_cpu_ids_t *ids, host_cpu_t *out);
/* both, and on Apple the name the system gives */
void host_cpu_detect(host_cpu_t *out);

/* "SSSE3, SSE4.1, ..." into out; its length */
size_t host_cpu_extensions(const host_cpu_t *cpu, char *out, size_t size);

RETRO_END_DECLS

#endif
