#pragma once
// ============================================================================
// src/ext/gamepad/hints.h -- what the buttons do here, in one line at the bottom left (NOT RETAIL, ext.gamepad)
// ============================================================================
// ext.gamepad_hints; 0 = no line, but for a message.

#include <string>

namespace Ext {
namespace Gamepad {

// Once a frame of the town: shows `text`, or takes the line away for "".
void ShowHint(const std::string& text);

}  // namespace Gamepad
}  // namespace Ext
