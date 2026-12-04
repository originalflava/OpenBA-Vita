// ============================================================================
// src/platform/vita/thread_vita.cpp -- Platform:: threads on the PS Vita
// ============================================================================
// The Vita twin of src/platform/posix/thread_posix.cpp, over VitaSDK's pthread-embedded (a pthread
// is a sceKernelCreateThread thread). Read the POSIX banner for the model: the start latch that
// stands in for CREATE_SUSPENDED, the shared lifetime, the sequential thread ids. What differs:
//   * No alternate signal stack. A user process gets no POSIX signals (a fault ends the process
//     and the system writes its own core dump), so thread_posix.cpp's sigaltstack has no purpose.
//   * STACK: max(stackSize, 1 MB), not 2 MB. The 2 MB floor is Windows' PE default reserve, which
//     costs nothing on a desktop; here a stack is committed memory taken from the ~365 MB budget.
//     The pathfinder overflowed 0x10000 on Windows (plans/THREADS.md F.3), not 1 MB [H: measure
//     the deepest stack on the device, V2-15b].
//   * Sleeps are sceKernelDelayThread (microseconds).
//   * Placement: every thread runs on newlib's default affinity (the three user cores). Which
//     thread goes where, and the fourth core, are V2-15b (docs/PORTING_VITA_TASKS.md).
// ============================================================================

#include "platform_thread.h"

#include <psp2/kernel/threadmgr.h>

#include <pthread.h>
#include <sched.h>

#include <cstdio>
#include <cstdlib>

namespace Platform {

struct ThreadObject {
    pthread_t thread;
    pthread_mutex_t latchLock;
    pthread_cond_t latchCond;
    bool resumed;
    bool abandoned;      // closed before it was resumed: the entry never runs
    bool joined;
    int refs;            // the handle's share + the running thread's share
    ThreadEntry entry;
    void* arg;
};

namespace {

constexpr uint32_t kMinStack = 1u * 1024u * 1024u;

void Release(ThreadObject* t) {
    if (__atomic_sub_fetch(&t->refs, 1, __ATOMIC_ACQ_REL) == 0) {
        pthread_cond_destroy(&t->latchCond);
        pthread_mutex_destroy(&t->latchLock);
        delete t;
    }
}

void* Trampoline(void* p) {
    ThreadObject* t = static_cast<ThreadObject*>(p);  // CAST-OK: user_data
    pthread_mutex_lock(&t->latchLock);
    while (!t->resumed) pthread_cond_wait(&t->latchCond, &t->latchLock);
    const bool run = !t->abandoned;
    pthread_mutex_unlock(&t->latchLock);
    if (run) t->entry(t->arg);
    Release(t);
    return nullptr;
}

// The process-wide sequential thread id: 1, 2, 3 ... (never 0, never 0xFFFFFFFF,
// which Video::Device+0x88 reserves for "no owner").
uint32_t g_nextThreadId = 1;
thread_local uint32_t t_threadId = 0;

}  // namespace

ThreadHandle ThreadCreateSuspended(ThreadEntry entry, void* arg, uint32_t stackSize) {
    ThreadObject* t = new ThreadObject();
    pthread_mutex_init(&t->latchLock, nullptr);
    pthread_cond_init(&t->latchCond, nullptr);
    t->resumed = false;
    t->abandoned = false;
    t->joined = false;
    t->refs = 2;
    t->entry = entry;
    t->arg = arg;

    pthread_attr_t attr;
    pthread_attr_init(&attr);
    pthread_attr_setstacksize(&attr, stackSize > kMinStack ? stackSize : kMinStack);
    const int rc = pthread_create(&t->thread, &attr, &Trampoline, t);
    pthread_attr_destroy(&attr);
    if (rc != 0) {
        std::fprintf(stderr, "[Platform] pthread_create failed (%d)\n", rc);
        pthread_cond_destroy(&t->latchCond);
        pthread_mutex_destroy(&t->latchLock);
        delete t;
        return nullptr;   // _beginthreadex's failure value
    }
    return t;
}

// SetThreadPriority(NORMAL): a new pthread already runs at the default priority.
bool ThreadSetNormalPriority(ThreadHandle) { return true; }
// NOT RETAIL (CPULIMIT): a no-op, as on Linux (platform_thread.h says why).
bool ThreadSetBelowNormalPriority(ThreadHandle) { return false; }
bool ThreadBackgroundMode(bool) { return false; }   // NOT RETAIL: platform_thread.h

// NOT RETAIL (review F-132): a null handle fails these three calls the way Win32 fails them on a
// null HANDLE (thread_posix.cpp has the detail).
uint32_t ThreadResume(ThreadHandle t) {
    if (t == nullptr) return 0xFFFFFFFFu;   // ResumeThread's failure value
    pthread_mutex_lock(&t->latchLock);
    const uint32_t previous = t->resumed ? 0u : 1u;   // ResumeThread: the previous suspend count
    t->resumed = true;
    pthread_cond_broadcast(&t->latchCond);
    pthread_mutex_unlock(&t->latchLock);
    return previous;
}

uint32_t ThreadJoin(ThreadHandle t) {
    if (t == nullptr) return 0xFFFFFFFFu;   // WAIT_FAILED
    if (!t->joined) {
        pthread_join(t->thread, nullptr);
        t->joined = true;
    }
    return 0;   // WAIT_OBJECT_0
}

bool ThreadClose(ThreadHandle t) {
    if (t == nullptr) return false;         // CloseHandle(NULL) fails
    pthread_mutex_lock(&t->latchLock);
    if (!t->resumed) {
        t->abandoned = true;
        t->resumed = true;
        pthread_cond_broadcast(&t->latchCond);
    }
    pthread_mutex_unlock(&t->latchLock);
    if (!t->joined) pthread_detach(t->thread);
    Release(t);
    return true;
}

bool YieldThread() { return sched_yield() == 0; }

void SleepMs(uint32_t ms) {
    sceKernelDelayThread(static_cast<SceUInt>(ms) * 1000u);
}

uint32_t CurrentThreadId() {
    if (t_threadId == 0) t_threadId = __atomic_fetch_add(&g_nextThreadId, 1u, __ATOMIC_RELAXED);
    return t_threadId;
}

bool DispatchSentMessages() { return false; }   // NOT RETAIL: platform_thread.h (review F-224)

}  // namespace Platform

// libstdc++'s gthr-posix.h decides whether threads exist with __gthread_active_p(): the address
// of a WEAK reference to a proxy symbol. On glibc the proxy is __pthread_key_create; on any other
// C library (newlib here) it is pthread_cancel. A weak reference never pulls an archive member,
// and nothing in the tree calls pthread_cancel, so in the static Vita link it resolved to 0: every
// std::mutex constructor, lock and unlock (and call_once, the static-local guards) silently did
// nothing, while std::condition_variable::wait still called pthread_cond_wait, which then unlocked
// a mutex never initialized. The first device runs died exactly there: a System::Thread worker
// in event_std.cpp's WaitAny, a data abort in pthread_mutex_unlock under pthread_cond_wait, the
// std::mutex still holding the heap's 0 instead of _PTHREAD_MUTEX_INITIALIZER (-1).
// This strong reference links pthread_cancel in, so the weak reference is non-null for
// libstdc++.a and every inline copy alike. It is never called.
extern "C" {
__attribute__((used)) int (*const g_openbaPullPthreadCancel)(pthread_t) = &pthread_cancel;
}
