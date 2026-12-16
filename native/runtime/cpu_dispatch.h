#pragma once
// Resolve once on the control thread; no ISA probing in audio callbacks.
#include <cstddef>
#if defined(_MSC_VER) && (defined(_M_X64) || defined(_M_IX86))
#include <intrin.h>
#endif
namespace skell::runtime {
struct CpuFeatures {bool avx2=false,avx512=false;};
inline CpuFeatures cpu_features() noexcept {
#if defined(_MSC_VER) && (defined(_M_X64) || defined(_M_IX86))
    int regs[4]{};__cpuid(regs,0);if(regs[0]<7)return {};
    __cpuidex(regs,1,0);
    const unsigned ecx=static_cast<unsigned>(regs[2]);
    if((ecx&0x18000000u)!=0x18000000u)return {};
    const auto state=_xgetbv(0);
    if((state&6)!=6)return {};
    __cpuidex(regs,7,0);
    const unsigned ebx=static_cast<unsigned>(regs[1]);
    const bool avx2=(ebx&(1u<<5))!=0;
    return {avx2,avx2&&(ebx&(1u<<16))!=0&&(state&0xe6)==0xe6};
#elif (defined(__GNUC__) || defined(__clang__)) && (defined(__x86_64__) || defined(__i386__))
    __builtin_cpu_init();
    const bool a=__builtin_cpu_supports("avx2")!=0;
    return {a,a&&__builtin_cpu_supports("avx512f")!=0};
#else
    return {};
#endif
}
// AVX-512 is deliberately opt-in for a workload: wide vectors can reduce
// frequency or lose on memory-bound loops. Portable remains the fallback.
template<class Kernel>
Kernel select_kernel(CpuFeatures cpu,Kernel portable,Kernel avx2,Kernel avx512,
                     bool prefer_wide=false) noexcept {
    if(prefer_wide&&cpu.avx512&&avx512)return avx512;
    if(cpu.avx2&&avx2)return avx2;
    return portable;
}
}
