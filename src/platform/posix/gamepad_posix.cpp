// src/platform/posix/gamepad_posix.cpp -- Platform::Gamepad (platform_gamepad.h): no pad is read on this platform.

#include "platform_gamepad.h"

namespace Platform {
namespace Gamepad {

bool Read(State* /*out*/) {
    return false;
}

}  // namespace Gamepad
}  // namespace Platform
