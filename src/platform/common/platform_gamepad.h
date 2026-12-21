#pragma once
// ============================================================================
// src/platform/common/platform_gamepad.h -- a console's own buttons and sticks (NOT RETAIL)
// ============================================================================
// ext.gamepad (src/ext/gamepad/) reads the pad through this. Only the PS Vita has a body
// (src/platform/vita/gamepad_vita.cpp); everywhere else Read answers false, as SDL is built without its
// joystick subsystem there. Main thread.
// ============================================================================

#include <cstdint>

namespace Platform {
namespace Gamepad {

// Named by place on the pad, as SDL does: South is the Vita's Cross, East its Circle.
enum Button : uint32_t {
    kUp = 1u << 0,
    kDown = 1u << 1,
    kLeft = 1u << 2,
    kRight = 1u << 3,
    kSouth = 1u << 4,
    kEast = 1u << 5,
    kWest = 1u << 6,
    kNorth = 1u << 7,
    kLeftShoulder = 1u << 8,
    kRightShoulder = 1u << 9,
    kStart = 1u << 10,
    kSelect = 1u << 11,
};

struct State {
    uint32_t down = 0;       // held now
    uint32_t pressed = 0;    // went down since the last Read, also when already let go again
    float leftX = 0.0f;      // -1 .. 1, + right
    float leftY = 0.0f;      // + down
    float rightX = 0.0f;
    float rightY = 0.0f;
};

// The pad now. False: there is none.
bool Read(State* out);

}  // namespace Gamepad
}  // namespace Platform
