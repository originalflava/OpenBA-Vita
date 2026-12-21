// src/ext/touch_pan/enhanced_entry.cpp -- ext.touch_pan's row of the Enhanced tab
//
// NOT RETAIL. The combo "Toolbar size" (ext.touch_pan_toolbar_scale), shown while the toolbar is this row's
// (touch_mode.cpp PanToolbar): the row on, ext.touch_mode and ext.touch_pointer off. Live.

#include "ext/enhanced_tab/enhanced_tab.h"
#include "ext/registry.h"

#include "ui/ComboElement.h"
#include "ui/Element.h"

#include <cstdio>

namespace Ext {
namespace EnhancedTab {

namespace {

UI::ComboElement* g_combo = nullptr;

const ValueKey* Key() { return FindValueKey("touch_pan_toolbar_scale"); }

int CurrentItem() {
    const ValueKey* key = Key();
    for (int i = 0; key != nullptr && i < key->choiceCount; ++i) {
        if (key->choices[i] == Val().touch_pan_toolbar_scale) return i;
    }
    return 0;
}

void Open(UI::Element* page) {
    g_combo = FindElement<UI::ComboElement>(page, "comboToolbarSize");
    if (g_combo == nullptr) return;
    if (!Ext().touch_pan || Ext().touch_mode || Ext().touch_pointer) {
        if (UI::Element* label = FindElement<UI::Element>(page, "textToolbarSize")) label->Hide(true);
        g_combo->Hide(true);
        g_combo = nullptr;
        return;
    }
    g_combo->SetCurrentItem(CurrentItem());
}

void Apply() {
    const ValueKey* key = Key();
    if (g_combo == nullptr || key == nullptr) return;
    const int item = g_combo->_currentItem;
    if (item < 0 || item >= key->choiceCount || item == CurrentItem()) return;
    SetValueAndRecord(*key, key->choices[item]);
    std::fprintf(stderr, "[TouchPan] toolbar size %d %%\n", static_cast<int>(key->choices[item]));
}

void Close() { g_combo = nullptr; }

}  // namespace

const Contribution& ToolbarSizeEntry() {
    static const Contribution c = { "touch_pan", Open, Apply, Close, nullptr };
    return c;
}

}  // namespace EnhancedTab
}  // namespace Ext
