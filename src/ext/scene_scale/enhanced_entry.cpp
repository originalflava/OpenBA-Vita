// src/ext/scene_scale/enhanced_entry.cpp -- ext.scene_scale's row of the Enhanced tab
//
// NOT RETAIL. The combo "3D resolution": Full = the row off, 75 %, 67 % and 50 % = the row on with
// ext.scene_scale_percent 75 / 67 / 50. Live: the next frame's scene has the new size.

#include "ext/enhanced_tab/enhanced_tab.h"
#include "ext/registry.h"

#include "ui/ComboElement.h"

#include <cstdio>

namespace Ext {
namespace EnhancedTab {

namespace {

UI::ComboElement* g_combo = nullptr;

constexpr int32_t kPercents[] = { 100, 75, 67, 50 };
constexpr int kItemCount = static_cast<int>(sizeof(kPercents) / sizeof(kPercents[0]));

int CurrentItem() {
    const Entry* row = FindEntry("scene_scale");
    if (row == nullptr || !Requested(*row)) return 0;
    for (int item = 1; item < kItemCount; ++item) {
        if (Val().scene_scale_percent == kPercents[item]) return item;
    }
    return 1;
}

void Open(UI::Element* page) {
    g_combo = FindElement<UI::ComboElement>(page, "comboSceneScale");
    if (g_combo != nullptr) g_combo->SetCurrentItem(CurrentItem());
    std::fprintf(stderr, "[SceneScale] combo=%p item=%d\n", static_cast<void*>(g_combo), CurrentItem());
}

void Apply() {
    if (g_combo == nullptr) return;
    const Entry* row = FindEntry("scene_scale");
    const ValueKey* key = FindValueKey("scene_scale_percent");
    const int item = g_combo->_currentItem;
    if (row == nullptr || key == nullptr || item < 0 || item >= kItemCount || item == CurrentItem()) return;
    if (item > 0 && Val().scene_scale_percent != kPercents[item]) SetValueAndRecord(*key, kPercents[item]);
    if (Requested(*row) != (item > 0)) SetAndRecord(*row, item > 0);
    std::fprintf(stderr, "[SceneScale] Apply: item=%d (%d %%)\n", item, static_cast<int>(kPercents[item]));
}

void Close() { g_combo = nullptr; }

}  // namespace

const Contribution& SceneScaleEntry() {
    static const Contribution c = { "scene_scale", Open, Apply, Close, nullptr };
    return c;
}

}  // namespace EnhancedTab
}  // namespace Ext
