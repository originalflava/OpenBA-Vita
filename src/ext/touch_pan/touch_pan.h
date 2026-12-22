#pragma once
// ============================================================================
// src/ext/touch_pan/touch_pan.h -- ext.touch_pan (class A, live, default OFF)
// ============================================================================
// NOT RETAIL. A touch screen as a plain pointer, plus one gesture: a finger dragged over the map with no
// build tool chosen moves the map under it. A tap there selects, as a click does, when the finger lifts. A
// finger on a dialog, or anywhere while a build tool is chosen or a modal dialog is open, stays the mouse's
// left button from the touch to the lift. A single building in hand is the exception: a finger on the map moves
// its ghost (dragged, or tapped to a new place), the ghost stays when the finger lifts, and a tap on it builds.
// With ext.touch_pan_confirm a road or an area is pinned too: the lift builds nothing, a tap on it does, a drag from
// its end moves that end, a touch elsewhere on the map begins a new one and one on a window gives it up.
// Closing a toolbar menu puts its tool down. Nothing is drawn and no control is added (ext.touch_mode and
// ext.touch_pointer, the phone's, do that); keys and buttons are untouched.
//
// Seams: Platform::Touch::SetSink (SDL's touch-to-mouse is off while the row is on),
// Input::Device::_extAfterUpdate through ext.touch_pointer's writer, PlayerToolManager::UpdateCamera and
// ToolbarDialog::OnElementEvent. The toolbar's size (ext.touch_pan_toolbar_scale) is ext.touch_mode's code.
// While ext.touch_pointer is on it has the fingers and this row does nothing.
// Class A: input only, nothing saved. Off by default; the Vita's first run turns it on
// (src/platform/vita/launch_vita.cpp). Main thread.

namespace Input { class Device; }

namespace Ext {
namespace TouchPan {

// After every input poll while ext.touch_pointer is off: writes the finger's pointer state over the mouse's.
void AfterUpdate(::Input::Device& device);

// ext.touch_pointer takes the fingers: let the sink and any press go. Nothing to do when not held.
void LetGo();

// UpdateCamera, once a frame with the row on: the drag since the last call moves the camera's target.
void CameraInput(float yaw);

// ext.gamepad moves the cursor itself: the fingers let go of it until the next touch. Kept while one is down.
void ReleasePointer();
bool PointerIsFinger();

// ext.touch_pan_confirm: a road or an area a finger has drawn waits to be built. ext.gamepad's Cross builds it, its
// Circle gives it up; its sticks move the camera meanwhile.
bool LinePinned();
void AnswerPin(bool build);

// ToolbarDialog::OnElementEvent (EXT SEAM): the player closed the toolbar's open menu with its own button. With
// this row or ext.gamepad on, the tool chosen in it is put down too: a finger has no right button to cancel it.
void ToolbarMenuClosed();

}  // namespace TouchPan
}  // namespace Ext
