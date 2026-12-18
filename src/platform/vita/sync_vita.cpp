// ============================================================================
// src/platform/vita/sync_vita.cpp -- Platform:: locks and events on the PS Vita (NOT RETAIL)
// ============================================================================
// Replaces src/platform/posix/sync_posix.cpp whole (src/platform/vita/README.md). The locks and
// the once flag are the POSIX file's, line for line. The events differ in one way: a wait re-reads
// its events every kRecheckMs while it sleeps (StdEvent::WaitAnyRechecked).
//
// Why: the memfix run (2026-12-17) hung in QUITTING. The core dump had Map::~Map's
// PathfinderThread::DrainQueue -> WaitForFinish asleep in pthread-embedded's condition-variable
// wait, while the pathfinder, its pool workers and the render thread were all parked idle: the
// finished event's wakeup was lost (docs/VITA_LIMITS.md). A re-read finds such an event within
// kRecheckMs; the first few are logged so a run shows whether the lost wakeups are real.
// ============================================================================

#include "platform_sync.h"
#include "event_std.h"

#include <psp2/kernel/threadmgr.h>   // sceKernelGetThreadInfo: the lost-wakeup line's thread name
#include <pthread.h>
#include <sched.h>

#include <atomic>
#include <cstdio>
#include <cstring>
#include <new>

RT_PIN_LAYOUT(sizeof(pthread_mutex_t) <= sizeof(Platform::LockStorage),
              "a pthread_mutex_t must fit the retail 0x28-byte lock slot in place");
RT_PIN_LAYOUT(alignof(pthread_mutex_t) <= alignof(Platform::LockStorage),
              "LockStorage is aligned for a pthread_mutex_t");

namespace Platform {

namespace {

pthread_mutex_t* Mx(LockStorage* lock) {
    return std::launder(reinterpret_cast<pthread_mutex_t*>(lock->bytes));  // CAST-OK: posix
}

// The OnceFlag states besides null: the addresses of these two bytes.
char g_onceRunning;
char g_onceDone;

constexpr uint32_t kRecheckMs = 100;
constexpr int kMissedLogLimit = 8;
std::atomic<int> g_missedLogged{ 0 };

// `caller`: the return address in EventWait / EventWaitAny's caller. The line names the waiting thread
// and that address with WaitWithRecheck's own beside it: caller - self + nm(WaitWithRecheck) is the
// caller's address in the ELF, whatever the module's load base.
uint32_t WaitWithRecheck(uint32_t count, const EventHandle* events, uint32_t timeoutMs, const void* caller) {
    uint32_t missed = 0;
    const uint32_t r = StdEvent::WaitAnyRechecked(count, events, timeoutMs, kRecheckMs, &missed);
    if (missed != 0 && g_missedLogged.fetch_add(1, std::memory_order_relaxed) < kMissedLogLimit) {
        SceKernelThreadInfo info;
        std::memset(&info, 0, sizeof(info));
        info.size = sizeof(info);
        const char* name = sceKernelGetThreadInfo(sceKernelGetThreadId(), &info) >= 0 ? info.name : "?";
        std::fprintf(stderr, "[Vita] event wait: an event was set but its wakeup never came; found by the %u ms "
                             "re-read (first %d logged): thread '%s', %u event(s), timeout %u ms, caller %p "
                             "(WaitWithRecheck at %p)\n",
                     kRecheckMs, kMissedLogLimit, name, count, timeoutMs, caller,
                     reinterpret_cast<const void*>(&WaitWithRecheck));
    }
    return r;
}

}  // namespace

void MutexInit(LockStorage* lock, uint32_t /*spinCount*/) {
    pthread_mutexattr_t attr;
    pthread_mutexattr_init(&attr);
    pthread_mutexattr_settype(&attr, PTHREAD_MUTEX_RECURSIVE);   // CRITICAL_SECTION is recursive
    new (lock->bytes) pthread_mutex_t;
    pthread_mutex_init(Mx(lock), &attr);
    pthread_mutexattr_destroy(&attr);
}
// The primitives the analysis takes on trust (platform_sync.h declares what they acquire / release).
void MutexLock(LockStorage* lock) NO_THREAD_SAFETY_ANALYSIS { pthread_mutex_lock(Mx(lock)); }
void MutexUnlock(LockStorage* lock) NO_THREAD_SAFETY_ANALYSIS { pthread_mutex_unlock(Mx(lock)); }
void MutexDestroy(LockStorage* lock) { pthread_mutex_destroy(Mx(lock)); }

void OnceRun(OnceFlag* flag, void (*fn)()) {
    void* expected = nullptr;
    if (__atomic_compare_exchange_n(&flag->state, &expected, static_cast<void*>(&g_onceRunning),
                                    false, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) {
        fn();
        __atomic_store_n(&flag->state, static_cast<void*>(&g_onceDone), __ATOMIC_RELEASE);
        return;
    }
    while (__atomic_load_n(&flag->state, __ATOMIC_ACQUIRE) != static_cast<void*>(&g_onceDone))
        sched_yield();
}

EventHandle EventCreate(bool manualReset, bool initiallySignaled) {
    return StdEvent::Create(manualReset, initiallySignaled);
}
bool EventSet(EventHandle e)   { return StdEvent::Set(e); }
bool EventReset(EventHandle e) { return StdEvent::Reset(e); }
uint32_t EventWait(EventHandle e, uint32_t timeoutMs) {
    return WaitWithRecheck(1, &e, timeoutMs, __builtin_return_address(0));
}
uint32_t EventWaitAny(uint32_t count, const EventHandle* events, uint32_t timeoutMs) {
    return WaitWithRecheck(count, events, timeoutMs, __builtin_return_address(0));
}
bool EventClose(EventHandle e) { return StdEvent::Close(e); }

}  // namespace Platform
