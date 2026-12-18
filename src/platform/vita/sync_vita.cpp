// ============================================================================
// src/platform/vita/sync_vita.cpp -- Platform:: locks and events on the PS Vita (NOT RETAIL)
// ============================================================================
// Replaces src/platform/posix/sync_posix.cpp whole (src/platform/vita/README.md). The locks and
// the once flag are the POSIX file's, line for line. The events are this file's own (VitaEvent, below):
// kernel semaphores instead of event_std.cpp's condition variable, and a wait re-reads its events
// every kRecheckMs while it sleeps.
//
// Why: the memfix run (2026-12-17) hung in QUITTING. The core dump had Map::~Map's
// PathfinderThread::DrainQueue -> WaitForFinish asleep in pthread-embedded's condition-variable
// wait, while the pathfinder, its pool workers and the render thread were all parked idle: the
// finished event's wakeup was lost (docs/VITA_LIMITS.md). A re-read finds such an event within
// kRecheckMs; the first few are logged so a run shows whether the lost wakeups are real.
// ============================================================================

#include "platform_sync.h"

#include <psp2/kernel/processmgr.h>  // sceKernelGetProcessTimeWide: the lost-wakeup test's clock
#include <psp2/kernel/threadmgr.h>   // the waiters' semaphores; sceKernelGetThreadInfo: the log's thread name
#include <pthread.h>
#include <sched.h>

#include <atomic>
#include <cstdio>
#include <cstring>
#include <new>
#include <vector>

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
// A wait that finds its event set only at a re-read counts as a lost wakeup when the event was set
// this long before: a Set that lands as the re-read's timeout expires is a race, not a loss.
constexpr uint64_t kMissedAfterUs = 20000;
std::atomic<int> g_missedLogged{ 0 };

// ---- events (the nodrain run, docs/VITA_LIMITS.md) ----
// Kernel semaphores, not pthread-embedded's condition variable. The nodrain run still logged 5 lost
// wakeups through the condition variable (System::Thread::ThreadFunc's start wait, thread.cpp, and
// Audio::Stream::Run's buffer wait, audio_stream_run.cpp), each a 100 ms stall. Here a waiter sleeps on
// a semaphore of its own, registered on every event it waits for; Set signals the registered ones.
// One process-wide mutex guards every event's state, as event_std.cpp's does, so WaitAny's result and
// its auto-reset consumption are WaitForMultipleObjects(.., FALSE, ..)'s (the lowest signalled index).
// The kRecheckMs re-read stays as a net and still logs a wakeup it had to rescue.
struct VitaEvent {
    bool signaled;
    bool manual;
    uint64_t setUs;                // when Set last ran (the lost-wakeup test)
    std::vector<SceUID> waiters;   // the semaphores of the threads waiting on it now
};

pthread_mutex_t g_eventLock = PTHREAD_MUTEX_INITIALIZER;
std::vector<SceUID> g_freeSemas;   // waiter semaphores between waits (count 0)

VitaEvent* Ev(EventHandle e) {
    return reinterpret_cast<VitaEvent*>(e);   // CAST-OK: vita (the handle is this file's object)
}

// Lock held. The lowest signalled event's index, consumed when it is auto-reset; `count` when none.
uint32_t TakeLowest(uint32_t count, const EventHandle* events) {
    for (uint32_t i = 0; i < count; ++i) {
        VitaEvent* ev = Ev(events[i]);
        if (ev->signaled) {
            if (!ev->manual) ev->signaled = false;
            return i;
        }
    }
    return count;
}

// Lock held. A semaphore for one wait: from the pool, else a new one (max count 1: a second Set before
// the waiter runs needs no second count, it re-reads the events).
SceUID AcquireSema() {
    if (!g_freeSemas.empty()) {
        const SceUID s = g_freeSemas.back();
        g_freeSemas.pop_back();
        return s;
    }
    return sceKernelCreateSema("OpenBA event", 0, 0, 1, nullptr);
}

// Lock held. Back to the pool, a Set that came after the wait ended drained first.
void ReleaseSema(SceUID s) {
    sceKernelPollSema(s, 1);
    g_freeSemas.push_back(s);
}

void Unregister(uint32_t count, const EventHandle* events, SceUID s) {
    for (uint32_t i = 0; i < count; ++i) {
        std::vector<SceUID>& w = Ev(events[i])->waiters;
        for (size_t k = 0; k < w.size(); ++k) {
            if (w[k] == s) {
                w[k] = w.back();
                w.pop_back();
                break;
            }
        }
    }
}

uint32_t WaitAnyVita(uint32_t count, const EventHandle* events, uint32_t timeoutMs, uint32_t* missed) {
    if (count == 0) return kWaitFailed;
    const uint64_t start = sceKernelGetProcessTimeWide();
    const uint64_t deadline = start + static_cast<uint64_t>(timeoutMs) * 1000u;
    pthread_mutex_lock(&g_eventLock);
    SceUID sema = -1;
    uint32_t result = kWaitTimeout;
    for (;;) {
        const uint32_t i = TakeLowest(count, events);
        if (i < count) {
            result = i;
            break;
        }
        if (timeoutMs == 0) break;
        const uint64_t now = sceKernelGetProcessTimeWide();
        if (timeoutMs != kInfinite && now >= deadline) break;
        if (sema < 0) {
            sema = AcquireSema();
            if (sema < 0) {
                result = kWaitFailed;
                break;
            }
        }
        for (uint32_t k = 0; k < count; ++k)
            Ev(events[k])->waiters.push_back(sema);
        pthread_mutex_unlock(&g_eventLock);
        uint64_t sliceUs = static_cast<uint64_t>(kRecheckMs) * 1000u;
        if (timeoutMs != kInfinite && deadline - now < sliceUs) sliceUs = deadline - now;
        SceUInt slice = static_cast<SceUInt>(sliceUs);
        const int woke = sceKernelWaitSema(sema, 1, &slice);
        pthread_mutex_lock(&g_eventLock);
        Unregister(count, events, sema);
        if (woke < 0) {
            // The re-read's slice ran out: an event found set now, set well before, lost its wakeup.
            const uint64_t at = sceKernelGetProcessTimeWide();
            for (uint32_t k = 0; k < count; ++k) {
                const VitaEvent* ev = Ev(events[k]);
                if (ev->signaled && at - ev->setUs > kMissedAfterUs) {
                    ++*missed;
                    break;
                }
            }
        }
    }
    if (sema >= 0) ReleaseSema(sema);
    pthread_mutex_unlock(&g_eventLock);
    return result;
}

// `caller`: the return address in EventWait / EventWaitAny's caller. The line names the waiting thread
// and that address with WaitWithRecheck's own beside it: caller - self + nm(WaitWithRecheck) is the
// caller's address in the ELF, whatever the module's load base.
uint32_t WaitWithRecheck(uint32_t count, const EventHandle* events, uint32_t timeoutMs, const void* caller) {
    uint32_t missed = 0;
    const uint32_t r = WaitAnyVita(count, events, timeoutMs, &missed);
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
    VitaEvent* ev = new VitaEvent{ initiallySignaled, manualReset, 0, {} };
    return reinterpret_cast<EventHandle>(ev);   // CAST-OK: vita (an opaque handle, as Win32's HANDLE)
}
bool EventSet(EventHandle e) {
    pthread_mutex_lock(&g_eventLock);
    VitaEvent* ev = Ev(e);
    ev->signaled = true;
    ev->setUs = sceKernelGetProcessTimeWide();
    for (const SceUID s : ev->waiters)
        sceKernelSignalSema(s, 1);   // at its max of 1 already: that waiter is waking anyway
    pthread_mutex_unlock(&g_eventLock);
    return true;
}
bool EventReset(EventHandle e) {
    pthread_mutex_lock(&g_eventLock);
    Ev(e)->signaled = false;
    pthread_mutex_unlock(&g_eventLock);
    return true;
}
uint32_t EventWait(EventHandle e, uint32_t timeoutMs) {
    return WaitWithRecheck(1, &e, timeoutMs, __builtin_return_address(0));
}
uint32_t EventWaitAny(uint32_t count, const EventHandle* events, uint32_t timeoutMs) {
    return WaitWithRecheck(count, events, timeoutMs, __builtin_return_address(0));
}
bool EventClose(EventHandle e) {
    pthread_mutex_lock(&g_eventLock);
    delete Ev(e);
    pthread_mutex_unlock(&g_eventLock);
    return true;
}

}  // namespace Platform
