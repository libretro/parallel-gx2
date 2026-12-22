#ifdef __GNUC__
#define ATTRIBUTE_AVX2 __attribute__((target("avx2")))
#define ATTRIBUTE_SSE41 __attribute__((target("sse4.1")))
#define ATTRIBUTE_AESNI __attribute__((target("aes")))
#else
#define ATTRIBUTE_AVX2
#define ATTRIBUTE_SSE41
#define ATTRIBUTE_AESNI
#endif

#include <cstring>
#include <string>

#include "Common/host_cpu.h"

// What the host's processor offers, over the C (host_cpu.c)
class CPUFeaturesImpl
{
public:
	CPUFeaturesImpl()
	{
		host_cpu_t cpu;
		host_cpu_detect(&cpu);
		x86.ssse3 = cpu.ssse3;
		x86.sse4_1 = cpu.sse4_1;
		x86.avx = cpu.avx;
		x86.avx2 = cpu.avx2;
		x86.lzcnt = cpu.lzcnt;
		x86.movbe = cpu.movbe;
		x86.bmi2 = cpu.bmi2;
		x86.fastPext = cpu.fast_pext;
		x86.aesni = cpu.aesni;
		x86.invariant_tsc = cpu.invariant_tsc;
		memcpy(m_cpuBrandName, cpu.name, sizeof(m_cpuBrandName));
		m_cpuBrandName[sizeof(m_cpuBrandName) - 1] = '\0';
		host_cpu_extensions(&cpu, m_extensions, sizeof(m_extensions));
	}

	std::string GetCPUName() { return m_cpuBrandName; } // empty if not available
	std::string GetCommaSeparatedExtensionList() { return m_extensions; }

	struct
	{
		bool ssse3{ false };
		bool sse4_1{ false };
		bool avx{ false };
		bool avx2{ false };
		bool lzcnt{ false };
		bool movbe{ false };
		bool bmi2{ false };
		bool fastPext{ false }; // use PEXT instead of shifts and masks
		bool aesni{ false };
		bool invariant_tsc{ false };
	}x86;
private:
	char m_cpuBrandName[0x40]{ 0 };
	char m_extensions[0x80]{ 0 };
};

inline CPUFeaturesImpl g_CPUFeatures;
