// ============================================================================
// src/platform/vita/cpu_vita.cpp -- Platform:: CPU affinity / topology on the PS Vita
// ============================================================================
// The Vita twin of src/platform/posix/cpu_posix.cpp (block CPULIMIT, platform_cpu.h). NOT RETAIL.
// The Vita has four Cortex-A9 cores. A game owns three (SCE_KERNEL_CPU_MASK_USER_0..2); the fourth
// (SCE_KERNEL_CPU_MASK_SYSTEM) is the system's, lent to a game only in some configurations and
// never assumed (docs/PORTING_VITA_DESIGN.md §9; the probe that would find it is task V2-15b). So
// this twin reports CPUs 0-2, homogeneous, one thread per core:
//   CpuAffinity             process = system = 0b111
//   CpuSetProcessAffinity   false: sys.cpu_limit is not applied here. Linux's mask is per process
//                           and inherited; a Vita thread's mask is set per thread at creation
//                           (sceKernelCreateThread), and which engine thread runs where is a
//                           decision of V2-15b, not of a settings key. Cpu::Boot logs the refusal
//                           and stays unrestricted (src/platform/common/cpu/topology.cpp).
//   CpuPhysicalCores        the bits of the mask: every core is a physical core
//   CpuCoreCapacity         false: no capacity table (the cores are identical)
// ============================================================================

#include "platform_cpu.h"

namespace Platform {

namespace {

constexpr uint64_t kUserCores = 0x7;   // CPUs 0, 1, 2: SCE_KERNEL_CPU_MASK_USER_0 | _1 | _2

}  // namespace

bool CpuAffinity(uint64_t* processMask, uint64_t* systemMask) {
    *processMask = kUserCores;
    *systemMask = kUserCores;
    return true;
}

bool CpuSetProcessAffinity(uint64_t /*mask*/) {
    return false;
}

bool CpuCoreCapacity(int /*cpu*/, int* /*capacity*/) {
    return false;
}

bool CpuPhysicalCores(uint64_t mask, int* cores, const char** reason) {
    int n = 0;
    for (int i = 0; i < 64; ++i) {
        if ((mask >> i) & 1u) ++n;
    }
    if (n == 0) {
        *reason = "no-core-in-mask";
        return false;
    }
    *cores = n;
    return true;
}

}  // namespace Platform
