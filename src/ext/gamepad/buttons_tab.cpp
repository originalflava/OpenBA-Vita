// ============================================================================
// src/ext/gamepad/buttons_tab.cpp -- NOT RETAIL. buttons_tab.h has the contract
// ============================================================================

#include "ext/gamepad/buttons_tab.h"
#include "ext/gamepad/bindings.h"
#include "ext/gamepad/gamepad.h"

#include "ext/registry.h"
#include "ext/ui/find_element.h"

#include "object/External.h"
#include "system/Filename.h"
#include "ui/ButtonElement.h"
#include "ui/ComboElement.h"
#include "ui/ElementDescription.h"
#include "ui/SliderElement.h"
#include "ui/TabElement.h"
#include "ui/TableElement.h"
#include "ui/TextElement.h"

#include <cstdio>

namespace Ext {
namespace Gamepad {

namespace {

// Element ids, far above the dialog's own; the actions' follow the reset button's.
constexpr int32_t kResetId = 0x0DC00100;
constexpr int32_t kFirstActId = kResetId + 1;
constexpr int32_t kColumns = 2;
constexpr int32_t kFirstActRow = 1;

struct Tab {
    UI::TextElement* chord[kActCount] = {};
    UI::SliderElement* pointerSpeed = nullptr;
    UI::SliderElement* cameraSpeed = nullptr;
    UI::ComboElement* swapSticks = nullptr;
    UI::ComboElement* invert = nullptr;
    UI::ComboElement* hints = nullptr;
    UI::ComboElement* touchBuild = nullptr;
    bool open = false;
    Bindings bindings;       // as shown; the pad's own after Apply
    int32_t waiting = -1;    // the action that waits for its chord
};
Tab g_tab;

UI::ElementDescription* Load(const char* path) {
    UI::ElementDescription* d =
        ::Object::ExternalFactory::_singleton->FindOrLoadAs<UI::ElementDescription>(System::Filename(path));
    return ::Object::IsDerivedFromNullSafe(d, UI::ElementDescription::TypeId()) ? d : nullptr;
}

void ShowChords() {
    for (int32_t i = 0; i < kActCount; ++i) {
        if (g_tab.chord[i] == nullptr) continue;
        const std::string text = i == g_tab.waiting ? "Press it now..." : ChordLabel(g_tab.bindings.of[i]);
        g_tab.chord[i]->SetParameter(0, System::String(text.c_str()));
    }
}

void StopWaiting() {
    if (g_tab.waiting < 0) return;
    g_tab.waiting = -1;
    CatchChord(nullptr);
}

void Caught(const Chord* chord) {
    if (!g_tab.open || g_tab.waiting < 0) return;
    if (chord != nullptr) g_tab.bindings.Assign(static_cast<Act>(g_tab.waiting), *chord);
    g_tab.waiting = -1;
    ShowChords();
}

void SetSlider(UI::SliderElement* slider, const char* id, int32_t value) {
    const ValueKey* key = FindValueKey(id);
    if (slider == nullptr || key == nullptr) return;
    slider->_minimum = static_cast<float>(key->minValue);
    slider->_maximum = static_cast<float>(key->maxValue);
    slider->_value = static_cast<float>(value);
}

void SetCombo(UI::ComboElement* combo, int32_t item) {
    if (combo != nullptr) combo->SetCurrentItem(item);
}

void Record(const char* id, int32_t value) {
    const ValueKey* key = FindValueKey(id);
    if (key != nullptr && Value(*key) != value) SetValueAndRecord(*key, value);
}

void RecordCombo(const char* id, const UI::ComboElement* combo) {
    if (combo != nullptr && combo->_currentItem >= 0) Record(id, combo->_currentItem);
}

void ShowDefaults() {
    g_tab.bindings = Bindings::Defaults();
    ShowChords();
    SetSlider(g_tab.pointerSpeed, "gamepad_pointer_speed", 100);
    SetSlider(g_tab.cameraSpeed, "gamepad_camera_speed", 100);
    SetCombo(g_tab.swapSticks, 0);
    SetCombo(g_tab.invert, 0);
}

}  // namespace

void OpenButtonsTab(UI::TabElement* tabs) {
    g_tab = Tab();
    if (!Ext().gamepad) return;
    UI::ElementDescription* button = Load("Dialog/GamepadOptions.rsc:buttonPadTab");
    UI::ElementDescription* content = Load("Dialog/GamepadOptions.rsc:padOptions");
    if (button == nullptr || content == nullptr) {
        std::fprintf(stderr, "[Gamepad] Dialog/GamepadOptions.rsc did not load: no buttons tab\n");
        return;
    }
    UI::Element* page = tabs->AddTab(Object::ExternalPtr<UI::ElementDescription>(button),
                                     Object::ExternalPtr<UI::ElementDescription>(content))
                            .Get();
    UI::TableElement* table = page != nullptr ? FindElement<UI::TableElement>(page, "tablePadOptions") : nullptr;
    if (table == nullptr) return;
    g_tab.open = true;
    g_tab.bindings = CurrentBindings();
    for (int32_t i = 0; i < kActCount; ++i) {
        const int32_t cell = (kFirstActRow + i) * kColumns;
        if (cell + 1 >= table->_children.GetSize()) break;
        UI::Element* label = table->_children[cell];
        UI::Element* bind = table->_children[cell + 1];
        if (::Object::IsDerivedFromNullSafe(label, UI::TextElement::TypeId()))
            static_cast<UI::TextElement*>(label)->SetParameter(0, System::String(Info(static_cast<Act>(i)).label));
        if (bind == nullptr) continue;
        bind->SetElementId(kFirstActId + i);
        g_tab.chord[i] = FindElement<UI::TextElement>(bind, "textPadChord");
    }
    g_tab.pointerSpeed = FindElement<UI::SliderElement>(page, "sliderPadPointer");
    g_tab.cameraSpeed = FindElement<UI::SliderElement>(page, "sliderPadCamera");
    g_tab.swapSticks = FindElement<UI::ComboElement>(page, "comboPadSwapSticks");
    g_tab.invert = FindElement<UI::ComboElement>(page, "comboPadInvert");
    g_tab.hints = FindElement<UI::ComboElement>(page, "comboPadHints");
    g_tab.touchBuild = FindElement<UI::ComboElement>(page, "comboPadTouchBuild");
    if (UI::ButtonElement* reset = FindElement<UI::ButtonElement>(page, "buttonPadReset")) reset->SetElementId(kResetId);
    SetSlider(g_tab.pointerSpeed, "gamepad_pointer_speed", Val().gamepad_pointer_speed);
    SetSlider(g_tab.cameraSpeed, "gamepad_camera_speed", Val().gamepad_camera_speed);
    SetCombo(g_tab.swapSticks, Val().gamepad_swap_sticks);
    SetCombo(g_tab.invert, Val().gamepad_invert_y);
    SetCombo(g_tab.hints, Val().gamepad_hints);
    SetCombo(g_tab.touchBuild, Val().touch_pan_confirm);
    ShowChords();
}

void ApplyButtonsTab() {
    if (!g_tab.open) return;
    StopWaiting();
    ShowChords();
    SetBindings(g_tab.bindings);
    if (g_tab.pointerSpeed != nullptr)
        Record("gamepad_pointer_speed", static_cast<int32_t>(g_tab.pointerSpeed->_value + 0.5f));
    if (g_tab.cameraSpeed != nullptr)
        Record("gamepad_camera_speed", static_cast<int32_t>(g_tab.cameraSpeed->_value + 0.5f));
    RecordCombo("gamepad_swap_sticks", g_tab.swapSticks);
    RecordCombo("gamepad_invert_y", g_tab.invert);
    RecordCombo("gamepad_hints", g_tab.hints);
    RecordCombo("touch_pan_confirm", g_tab.touchBuild);
}

void CloseButtonsTab() {
    StopWaiting();
    g_tab = Tab();
}

bool ButtonsTabClick(int32_t elementId) {
    if (!g_tab.open) return false;
    if (elementId == kResetId) {
        StopWaiting();
        ShowDefaults();
        return true;
    }
    const int32_t act = elementId - kFirstActId;
    if (act < 0 || act >= kActCount) return false;
    g_tab.waiting = act;
    CatchChord(&Caught);
    ShowChords();
    return true;
}

void ShowDefaultsInTab() {
    if (g_tab.open) ShowDefaults();
}

}  // namespace Gamepad
}  // namespace Ext
