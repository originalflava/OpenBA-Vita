// ============================================================================
// src/platform/vita/thread_stack_vita.cpp -- a real stack for every std::thread (NOT RETAIL)
// ============================================================================
// No POSIX twin: linked with -Wl,--wrap=pthread_create (CMakeLists.txt, the Vita link line), the
// Vita's counterpart of src/platform/android/thread_start_android.cpp.
//
// pthread-embedded gives a thread created without attributes a 32 KB stack, and std::thread (and
// so every std::thread in the tree: the pipeline warm-up, the async GPU create, the derived cache's
// writer, the path workers' pool...) never passes any. 32 KB is not enough for VkVita's SPIR-V to Cg
// translator: the speed run overflowed the pipeline warm-up thread's stack (sp 0x48 bytes under its
// base, a data abort in the printf of emit_function's sb_printf) the first time a shader had no
// cached GXP. Such a thread now gets kDefaultStack; a caller that sets its own attributes
// (Platform::ThreadCreateSuspended: a 1 MB floor, thread_vita.cpp) is left as it asked.
//
// The same place puts a new thread on the two cores the game's own thread does not have, once
// Platform::PinMainThread was called (ext.thread_cores, thread_cores_vita.h).
// ============================================================================

#include "thread_cores_vita.h"

#include <psp2/kernel/cpu.h>
#include <psp2/kernel/threadmgr.h>

#include <pthread.h>

#include <atomic>
#include <cstdio>
#include <new>

extern "C" int __real_pthread_create(pthread_t* thread, const pthread_attr_t* attr, void* (*start)(void*), void* arg);

namespace {

constexpr int kMainCore = SCE_KERNEL_CPU_MASK_USER_0;
constexpr int kOtherCores = SCE_KERNEL_CPU_MASK_USER_1 | SCE_KERNEL_CPU_MASK_USER_2;

std::atomic<bool> g_pinned{ false };

struct PinnedStart {
    void* (*start)(void*);
    void* arg;
};

void* StartOnOtherCores(void* p) {
    PinnedStart* given = static_cast<PinnedStart*>(p);  // CAST-OK: user_data
    const PinnedStart run = *given;
    delete given;
    sceKernelChangeThreadCpuAffinityMask(sceKernelGetThreadId(), kOtherCores);
    return run.start(run.arg);
}

int CreateSized(pthread_t* thread, const pthread_attr_t* attr, void* (*start)(void*), void* arg) {
    constexpr size_t kDefaultStack = 512 * 1024;
    if (attr != nullptr) return __real_pthread_create(thread, attr, start, arg);
    pthread_attr_t sized;
    if (pthread_attr_init(&sized) != 0) return __real_pthread_create(thread, attr, start, arg);
    pthread_attr_setstacksize(&sized, kDefaultStack);
    const int rc = __real_pthread_create(thread, &sized, start, arg);
    pthread_attr_destroy(&sized);
    return rc;
}

}  // namespace

extern "C" int __wrap_pthread_create(pthread_t* thread, const pthread_attr_t* attr, void* (*start)(void*), void* arg) {
    if (!g_pinned.load(std::memory_order_relaxed)) return CreateSized(thread, attr, start, arg);
    PinnedStart* given = new (std::nothrow) PinnedStart{ start, arg };
    if (given == nullptr) return CreateSized(thread, attr, start, arg);
    const int rc = CreateSized(thread, attr, &StartOnOtherCores, given);
    if (rc != 0) delete given;
    return rc;
}

namespace Platform {

void PinMainThread() {
    const int rc = sceKernelChangeThreadCpuAffinityMask(sceKernelGetThreadId(), kMainCore);
    if (rc < 0) {
        std::fprintf(stderr, "[Platform] the main thread stays on every core (0x%08X)\n", static_cast<unsigned>(rc));
        return;
    }
    g_pinned.store(true, std::memory_order_relaxed);
    std::fprintf(stderr, "[Platform] the main thread has core 0, new threads the other two\n");
}

}  // namespace Platform
