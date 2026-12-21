// ============================================================================
// src/platform/vita/gamepad_vita.cpp -- Platform::Gamepad over sceCtrl (platform_gamepad.h)
// ============================================================================
// The system samples the buttons once a display refresh and keeps the last 64 samples. At 10 to 25 frames a
// second a short press begins and ends between two of our reads, so every sample since the last read is looked
// at, not only the newest one. SDL's own joystick driver reads the newest alone; it is not started.
// ============================================================================

#include "platform_gamepad.h"

#include <psp2/ctrl.h>

#include <algorithm>
#include <cstdint>

namespace Platform {
namespace Gamepad {

namespace {

constexpr int kSamples = 64;   // the system's ring

struct Map {
    uint32_t vita;
    uint32_t button;
};
constexpr Map kMap[] = {
    { SCE_CTRL_UP, kUp },           { SCE_CTRL_DOWN, kDown },
    { SCE_CTRL_LEFT, kLeft },       { SCE_CTRL_RIGHT, kRight },
    { SCE_CTRL_CROSS, kSouth },     { SCE_CTRL_CIRCLE, kEast },
    { SCE_CTRL_SQUARE, kWest },     { SCE_CTRL_TRIANGLE, kNorth },
    { SCE_CTRL_LTRIGGER, kLeftShoulder }, { SCE_CTRL_RTRIGGER, kRightShoulder },
    { SCE_CTRL_L1, kLeftShoulder }, { SCE_CTRL_R1, kRightShoulder },
    { SCE_CTRL_START, kStart },     { SCE_CTRL_SELECT, kSelect },
};

uint32_t Buttons(uint32_t vita) {
    uint32_t b = 0;
    for (const Map& m : kMap) {
        if ((vita & m.vita) != 0) b |= m.button;
    }
    return b;
}

float Axis(uint8_t v) {
    const float f = (static_cast<float>(v) - 127.5f) / 127.5f;
    return f < -1.0f ? -1.0f : (f > 1.0f ? 1.0f : f);
}

}  // namespace

bool Read(State* out) {
    static bool s_analog = false;
    static uint64_t s_last = 0;
    static uint32_t s_down = 0;
    if (!s_analog) {
        s_analog = true;
        sceCtrlSetSamplingMode(SCE_CTRL_MODE_ANALOG);
    }
    static SceCtrlData s_data[kSamples];
    const int n = sceCtrlPeekBufferPositive(0, s_data, kSamples);
    if (n <= 0) return false;
    std::sort(s_data, s_data + n, [](const SceCtrlData& a, const SceCtrlData& b) { return a.timeStamp < b.timeStamp; });
    uint32_t pressed = 0;
    uint32_t down = s_down;
    for (int i = 0; i < n; ++i) {
        if (s_data[i].timeStamp <= s_last) continue;
        const uint32_t now = Buttons(s_data[i].buttons);
        // The first read of all: what is held already is no press.
        if (s_last != 0) pressed |= now & ~down;
        down = now;
        if (s_last == 0 && i < n - 1) continue;
        s_last = s_data[i].timeStamp;
    }
    s_down = down;
    const SceCtrlData& newest = s_data[n - 1];
    out->down = down;
    out->pressed = pressed;
    out->leftX = Axis(newest.lx);
    out->leftY = Axis(newest.ly);
    out->rightX = Axis(newest.rx);
    out->rightY = Axis(newest.ry);
    return true;
}

}  // namespace Gamepad
}  // namespace Platform
