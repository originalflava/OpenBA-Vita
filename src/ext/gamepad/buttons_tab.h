#pragma once
// ============================================================================
// src/ext/gamepad/buttons_tab.h -- the Options dialog's tab "Vita buttons" (NOT RETAIL, ext.gamepad)
// ============================================================================
// One row an action (bindings.h) with its chord on a button: a click on it waits for the pad's next chord, which is
// swapped with whatever had it. Under them the sticks' speeds, the hint line and the touch building's confirmation.
// Everything but the wait is kept by OK or Apply, as on the other tabs; Cancel leaves it as it was.
// Called by src/ext/enhanced_tab/enhanced_tab.cpp, which has the dialog's own arms. Main thread.

#include <cstdint>

namespace UI { class TabElement; }

namespace Ext {
namespace Gamepad {

// Adds the tab while ext.gamepad is on.
void OpenButtonsTab(UI::TabElement* tabs);
void ApplyButtonsTab();
void CloseButtonsTab();
bool ButtonsTabClick(int32_t elementId);

// The defaults came back by the pad's own way (Select + Start) while the tab may be open.
void ShowDefaultsInTab();

}  // namespace Gamepad
}  // namespace Ext
