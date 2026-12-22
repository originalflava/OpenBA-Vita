#pragma once
// ============================================================================
// src/ext/gamepad/gamepad.h -- ext.gamepad (class A, live, default OFF)
// ============================================================================
// NOT RETAIL. The Vita's buttons and sticks. The game's own interface has no keyboard focus: a control reacts to
// the pointer over it. So the pad moves the game's pointer: the D-pad puts it on the next control of the open
// windows (a frame is drawn around that control), Cross is the left mouse button.
//
// Every button is the player's to choose (bindings.h; the Options' tab "Vita buttons", buttons_tab.h). The defaults:
//
//                 windows and toolbar                         the map
//   D-pad         the next control; left/right on a slider    moves the pointer; a building in hand, tile by tile
//   Cross         the left button                             the left button
//   Circle        the window's own Cancel / Close             puts the tool down, else closes a panel
//   L / R         the previous / next tab                     turns the building in hand; none: zooms out / in
//   Square        -                                           the building's other model; none: the last tool again
//   Triangle      pause (in the town)                         pause; held, L / R change the speed
//   left stick    the pointer, freely                         the map
//   right stick   scrolls                                     turns and zooms
//   Start         the Escape key's own button                 the pause menu
//   Select        back to the map                             the toolbar
//
// The pointer comes back to where it was on the map and on the toolbar. Select + Start held for three seconds put
// the defaults back, whatever the player chose.
//
// A panel the player opens in the town (a click on a building, a toolbar button, a finger's tap) takes the D-pad at
// once; Circle closes it and the D-pad is back where it was, on the map or on the toolbar (gamepad_math.h PanelWatch).
//
// The pad has the pointer from its first input until a finger or a mouse is used. Its cursor is drawn only while the
// pad moves it and for two seconds after (gamepad_math.h CursorTimer), never on a framed control. With no tool in
// hand and no cursor on the map, Cross only shows where it is: it does not click a place the player cannot see.
//
// The framed control's own tooltip stands beside it (PlaceToolTip).
//
// Seams: Input::Device::_extAfterUpdate (after ext.touch_pointer's and ext.touch_pan's writers),
// UI::UserInterface::_extAfterLayout, UI::UserInterface::_extFocusFrame and PlayerToolManager::UpdateCamera.
// Class A: input and one drawn frame, nothing saved. Off by default; the Vita's first run turns it on
// (src/platform/vita/launch_vita.cpp). Main thread.

#include <cstdint>
#include <string>

namespace Input { class Device; }
namespace UI { class DialogInstance; }
namespace Platform { namespace Gamepad { struct State; } }

namespace Ext {
namespace Gamepad {

struct Bindings;
struct Chord;

// Boot only (registry_boot.cpp): installs the two interface seams (null under the faithful profile) and reads the
// player's buttons.
void Sync();

// The player's buttons; SetBindings puts them into the settings too (the caller flushes).
const Bindings& CurrentBindings();
void SetBindings(const Bindings& bindings);

// The next chord pressed goes to `done` instead of the game; null after a few seconds without one. Null `done`:
// no more waiting.
void CatchChord(void (*done)(const Chord* chord));

// After every input poll: reads the pad and, while it has the pointer, writes the mouse's state.
void AfterUpdate(::Input::Device& device);

// UpdateCamera, once a frame with the row on: the sticks on the map. `panX` / `panY` a direction, `panGain` its
// share of the keys' speed, `heldZoom` in steps of retail's zoom (+ in).
void CameraInput(float dt, float& yaw, float& panX, float& panY, float& panGain, float& heldZoom);

// The pad was used last, not a finger or a mouse.
bool HasPointer();

// UI::UserInterface::_extDialogPlace's tooltip arm (ext.phone_menu's Place calls it): true when `dialog` is the
// tooltip of the control the pad is on. At kExtPlaceLayout `rect` is written: the tooltip beside that control,
// where retail puts it over the control's middle. kExtPlaceUpperLeft keeps retail's bounds.
bool PlaceToolTip(int32_t point, const UI::DialogInstance* dialog, int32_t width, int32_t height, int32_t* rect);

// That line in the place of the hints for a few seconds (src/diag/bench.cpp).
void Announce(const std::string& what);

// Harness (src/diag/pad_script.cpp): reads this instead of the platform's pad. Null = the platform's.
void SetSource(bool (*read)(Platform::Gamepad::State* out));

}  // namespace Gamepad
}  // namespace Ext
