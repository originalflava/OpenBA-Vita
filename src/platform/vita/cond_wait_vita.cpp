// ============================================================================
// src/platform/vita/cond_wait_vita.cpp -- every untimed condition wait bounded (NOT RETAIL)
// ============================================================================
// No POSIX twin: linked with -Wl,--wrap=pthread_cond_wait (CMakeLists.txt, the Vita link line), so
// every caller in the executable goes through here: std::condition_variable::wait (libstdc++),
// the engine's events (event_std.cpp), the render pipe's handoff, the path workers' pool, the
// derived cache's writer and the rest.
//
// pthread-embedded loses condition-variable wakeups on the Vita: the memfix run (2026-12-17) hung in
// QUITTING with every thread parked idle, and the quitfix run's re-reading event waits rescued 5 lost
// wakeups in 13 minutes (docs/VITA_LIMITS.md). An untimed wait here is a wait of at most kBoundMs that
// then returns 0, which POSIX already allows (a spurious wakeup): every correct caller re-checks its
// predicate and waits again, so a lost wakeup costs kBoundMs instead of a hang.
// ============================================================================

#include <errno.h>
#include <pthread.h>
#include <time.h>

extern "C" {

int __real_pthread_cond_wait(pthread_cond_t* cond, pthread_mutex_t* mutex);

int __wrap_pthread_cond_wait(pthread_cond_t* cond, pthread_mutex_t* mutex) {
    constexpr long kBoundMs = 100;
    struct timespec until;
    if (clock_gettime(CLOCK_REALTIME, &until) != 0) return __real_pthread_cond_wait(cond, mutex);
    until.tv_nsec += kBoundMs * 1000000L;
    if (until.tv_nsec >= 1000000000L) {
        until.tv_sec += 1;
        until.tv_nsec -= 1000000000L;
    }
    const int r = pthread_cond_timedwait(cond, mutex, &until);
    return r == ETIMEDOUT ? 0 : r;
}

}  // extern "C"
