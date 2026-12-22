// src/ext/enhanced_tab/color_boost_entry.cpp -- ext.color_boost's row of the Enhanced tab
//
// NOT RETAIL. The combo "Colours" Normal / Subtle boost / Strong boost: Normal = the row off (the stored
// ext.color_boost_level is kept), a boost = the row on with ext.color_boost_level 1 or 2. Live. The drawing is
// the backend's (src/render/common/color_boost/), where ext.scene_scale stretches the 3D view.

#include "ext/enhanced_tab/enhanced_tab.h"
#include "ext/registry.h"

#include "ui/ComboElement.h"

namespace Ext {
namespace EnhancedTab {

namespace {

UI::ComboElement* g_combo = nullptr;

constexpr int kItemCount = 3;

int CurrentItem() {
    const Entry* row = FindEntry("color_boost");
    return row != nullptr && Requested(*row) ? Val().color_boost_level : 0;
}

void Open(UI::Element* page) {
    g_combo = FindElement<UI::ComboElement>(page, "comboColorBoost");
    if (g_combo != nullptr) g_combo->SetCurrentItem(CurrentItem());
}

void Apply() {
    if (g_combo == nullptr) return;
    const Entry* row = FindEntry("color_boost");
    const ValueKey* key = FindValueKey("color_boost_level");
    const int item = g_combo->_currentItem;
    if (row == nullptr || key == nullptr || item < 0 || item >= kItemCount || item == CurrentItem()) return;
    if (item > 0 && Val().color_boost_level != item) SetValueAndRecord(*key, item);
    if (Requested(*row) != (item > 0)) SetAndRecord(*row, item > 0);
}

void Close() { g_combo = nullptr; }

}  // namespace

const Contribution& ColorBoostEntry() {
    static const Contribution c = { "color_boost", Open, Apply, Close, nullptr };
    return c;
}

}  // namespace EnhancedTab
}  // namespace Ext
