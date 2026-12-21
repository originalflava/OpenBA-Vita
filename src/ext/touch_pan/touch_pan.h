#pragma once
// ============================================================================
// src/ext/touch_pan/touch_pan.h -- ext.touch_pan (class A, live, default OFF)
// ============================================================================
// NOT RETAIL. A touch screen as a plain pointer, plus one gesture: a finger dragged over the map with no
// build tool chosen moves the map under it. A tap there selects, as a click does, when the finger lifts. A
// finger on a dialog, or anywhere while a build tool is chosen or a modal dialog is open, stays the mouse's
// left button from the touch to the lift. Nothing is drawn and no control is added (ext.touch_mode and
// ext.touch_pointer, the phone's, do that); keys and buttons are untouched.
//
// Seams: Platform::Touch::SetSink (SDL's touch-to-mouse is off while the row is on),
// Input::Device::_extAfterUpdate through ext.touch_pointer's writer, and PlayerToolManager::UpdateCamera.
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

}  // namespace TouchPan
}  // namespace Ext
