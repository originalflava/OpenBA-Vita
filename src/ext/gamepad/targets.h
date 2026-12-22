#pragma once
// src/ext/gamepad/targets.h -- the controls of the open windows, for ext.gamepad (gamepad.h).
//
// NOT RETAIL. A walk over the element trees of every dialog the mouse can reach now, as UserInterface::Update
// hands the mouse on: from the front down to the first modal one. Pointers live for the call that made them.

#include "ext/gamepad/gamepad_math.h"

#include <cstdint>
#include <vector>

namespace UI {
class ButtonElement;
class ContainerElement;
class DialogInstance;
class Element;
class TabElement;
class UserInterface;
}  // namespace UI

namespace Ext {
namespace Gamepad {

enum class Kind : int32_t { Button, Row, Slider };

struct Target {
    Kind kind = Kind::Button;
    UI::DialogInstance* dialog = nullptr;
    UI::ButtonElement* button = nullptr;    // Kind::Button
    UI::ContainerElement* list = nullptr;   // the scrolling container around it
    bool title = false;                     // on the window's title bar (its close button, its name to edit)
    Rect window;                            // that container's visible part, layout units
    float scale = 1.0f;                     // the dialog's own scale (_extDialogScale)
};

struct Scan {
    std::vector<Spot> spots;                // spots[i] is where targets[i] is, in layout units
    std::vector<Target> targets;
    std::vector<UI::DialogInstance*> dialogs;   // front first
    UI::DialogInstance* modal = nullptr;    // the one that stops the mouse, or null
    UI::TabElement* tabs = nullptr;         // the frontmost tab strip
    float tabScale = 1.0f;
};

void Collect(const UI::UserInterface* ui, Scan& out);

// The rectangle the mouse is tested against (Element::Update: the border's when there is one), layout units.
Rect HitRect(const UI::Element* element, float scale);

// The button a dialog is left with: the one Escape presses, else its Cancel, No, Close or OK. Null: none.
UI::ButtonElement* BackButton(const Scan& scan, const UI::DialogInstance* dialog);

// Tab `index` of `tabs`, or null.
UI::Element* TabButton(const UI::TabElement* tabs, int32_t index);

}  // namespace Gamepad
}  // namespace Ext
