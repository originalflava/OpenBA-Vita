// ============================================================================
// src/platform/vita/time_vita.cpp -- Platform:: clocks and timers on the PS Vita
// ============================================================================
// The Vita twin of src/platform/posix/time_posix.cpp (src/platform/vita/README.md).
//   PerfCounter / TickCount64  sceKernelGetProcessTimeWide: the process clock in microseconds,
//                              monotonic. The performance counter keeps POSIX's 10 MHz (100 ns per
//                              tick), so every consumer's arithmetic is unchanged.
//   NowFileTime / LocalTimeNow newlib's clock_gettime(CLOCK_REALTIME) and localtime_r, as on POSIX
//                              (vitasdk/newlib sys/vita/clock.c, lcltime_r.c).
//   WaitTimerSleep             an absolute deadline on the process clock, slept with
//                              sceKernelDelayThread: newlib's Vita port has no clock_nanosleep.
// ============================================================================

#include "platform_time.h"

#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>

#include <time.h>

namespace Platform {

namespace {

constexpr int64_t kPerfHz = 10000000;   // 10 MHz: 100 ns per tick, as on POSIX

int64_t ProcessMicros() {
    return static_cast<int64_t>(sceKernelGetProcessTimeWide());
}

}  // namespace

bool PerfCounter(int64_t* ticks) {
    *ticks = ProcessMicros() * 10;
    return true;
}

bool PerfFrequency(int64_t* hz) {
    *hz = kPerfHz;
    return true;
}

uint64_t TickCount64() {
    return static_cast<uint64_t>(ProcessMicros() / 1000);
}

uint64_t NowFileTime() {
    struct timespec ts;
    clock_gettime(CLOCK_REALTIME, &ts);
    return FileTimeFromUnix(static_cast<int64_t>(ts.tv_sec), static_cast<uint32_t>(ts.tv_nsec));
}

void LocalTimeNow(LocalTime* out) {
    struct timespec ts;
    clock_gettime(CLOCK_REALTIME, &ts);
    struct tm tmv;
    const time_t secs = ts.tv_sec;
    localtime_r(&secs, &tmv);
    out->year         = static_cast<uint16_t>(tmv.tm_year + 1900);
    out->month        = static_cast<uint16_t>(tmv.tm_mon + 1);
    out->day          = static_cast<uint16_t>(tmv.tm_mday);
    out->hour         = static_cast<uint16_t>(tmv.tm_hour);
    out->minute       = static_cast<uint16_t>(tmv.tm_min);
    out->second       = static_cast<uint16_t>(tmv.tm_sec);
    out->milliseconds = static_cast<uint16_t>(ts.tv_nsec / 1000000);
}

struct WaitTimerObject {
    int unused;
};

WaitTimerHandle WaitTimerCreate() { return new WaitTimerObject(); }
void WaitTimerDestroy(WaitTimerHandle t) { delete t; }

bool WaitTimerSleep(WaitTimerHandle t, int64_t relative100ns) {
    if (t == nullptr) return false;
    if (relative100ns <= 0) return true;
    const int64_t deadline = ProcessMicros() + relative100ns / 10;
    for (;;) {
        const int64_t left = deadline - ProcessMicros();
        if (left <= 0) break;
        sceKernelDelayThread(static_cast<SceUInt>(left));
    }
    return true;
}

}  // namespace Platform
