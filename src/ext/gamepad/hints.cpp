// ============================================================================
// src/ext/gamepad/hints.cpp -- NOT RETAIL. hints.h has the contract
// ============================================================================

#include "ext/gamepad/hints.h"

#include "ext/ui/find_element.h"

#include "Entity/ComponentEntity.h"
#include "Game/GameUpdateLoop.h"
#include "object/External.h"
#include "object/Internal.h"
#include "system/Filename.h"
#include "system/MemoryAllocator.h"
#include "ui/Dialog.h"
#include "ui/DialogInstance.h"
#include "ui/TextElement.h"
#include "ui/UserInterface.h"

#include <new>

namespace Ext {
namespace Gamepad {

namespace {

class HintDialog;
HintDialog* g_dialog = nullptr;

class HintDialog final : public UI::DialogInstance {
public:
    HintDialog(UI::UserInterface* ui, const UI::Dialog* dialog)
        : UI::DialogInstance(ui, dialog, Object::InternalPtr<UI::DialogInstance>(), nullptr, nullptr, 0) {}
    ~HintDialog() override {
        if (g_dialog == this) g_dialog = nullptr;
    }
    void OnOpened() override {
        g_dialog = this;
        SetFlagsOnOff(UI::kDialogFlagNoMouseCapture, 0);
    }
    void OnClosed() override {
        if (g_dialog == this) g_dialog = nullptr;
    }
    void Show(const std::string& text) {
        if (text == _shown) return;
        _shown = text;
        for (const char* name : { "textPadHintShade", "textPadHint" }) {
            UI::TextElement* line = Ext::FindElement<UI::TextElement>(_root.Get(), name);
            if (line != nullptr) line->SetParameter(0, System::String(text.c_str()));
        }
    }

private:
    std::string _shown;
};

void Open(UI::UserInterface* ui) {
    const ::Object::External* found =
        ::Object::ExternalFactory::_singleton->FindOrLoad(System::Filename("Dialog/GamepadOptions.rsc:hints"));
    if (!::Object::IsDerivedFromNullSafe(found, UI::Dialog::TypeId())) return;
    void* memory = System::MemoryAllocator::MemAlloc(sizeof(HintDialog), 8);
    if (memory == nullptr) return;
    HintDialog* dialog = ::new (memory) HintDialog(ui, static_cast<const UI::Dialog*>(found));
    Object::InternalPtr<UI::DialogInstance> ref(dialog);
    ui->AddDialog(&ref);   // dispatches OnOpened
}

}  // namespace

void ShowHint(const std::string& text) {
    UI::UserInterface* ui = GameUpdateLoop::_singleton != nullptr ? GameUpdateLoop::_singleton->m_userInterface : nullptr;
    if (ui == nullptr) return;
    if (text.empty()) {
        if (g_dialog == nullptr) return;
        Object::InternalPtr<UI::DialogInstance> ref(g_dialog);
        ui->CloseDialog(&ref);
        return;
    }
    if (g_dialog == nullptr) Open(ui);
    if (g_dialog != nullptr) g_dialog->Show(text);
}

}  // namespace Gamepad
}  // namespace Ext
