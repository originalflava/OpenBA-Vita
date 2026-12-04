// ============================================================================
// src/platform/vita/display_size_vita.cpp -- the display's physical size on the PS Vita
// ============================================================================
// NOT RETAIL (platform_display_size.h). Replaces src/platform/posix/display_size_posix.cpp. Every
// Vita has a 5-inch 16:9 screen (960x544 pixels, the PCH-1000 OLED and the PCH-2000 LCD alike), so
// the answer is a constant: 5 in diagonal at 960:544 is 4.35 x 2.47 in. The first-run seed that asks
// (the phone UI scale, as on Android) sizes text for a hand-held screen from it.
// ============================================================================

#include "platform_display_size.h"

namespace Platform {
namespace Display {

bool PhysicalScreenInches(float* widthInches, float* heightInches) {
    *widthInches = 4.35f;
    *heightInches = 2.47f;
    return true;
}

}  // namespace Display
}  // namespace Platform
