// ============================================================================
// src/ext/inspect_badge/inspect_badge.cpp -- NOT RETAIL. ext.inspect_badge (inspect_badge.h has the contract)
// ============================================================================

#include "ext/inspect_badge/inspect_badge.h"

#include "ext/alert_cycle/alert_order.h"      // RankOfMask
#include "ext/alert_cycle/building_words.h"
#include "ext/gamepad/ground.h"
#include "ext/ui/find_element.h"

#include "Component/BuildingState.h"
#include "Component/ResidenceComponent.h"
#include "Component/StateMachineComponent.h"
#include "Component/StorageComponent.h"
#include "Component/WorkComponent.h"
#include "Component/WorkPlaceComponent.h"
#include "Entity/ComponentEntity.h"
#include "Game/GameUpdateLoop.h"
#include "Game/Map.h"
#include "object/External.h"
#include "object/Internal.h"
#include "system/Filename.h"
#include "system/MemoryAllocator.h"
#include "ui/Dialog.h"
#include "ui/DialogInstance.h"
#include "ui/TextElement.h"
#include "ui/UserInterface.h"
#include "video/Device.h"

#include <cstdint>
#include <cstdio>
#include <new>
#include <string>

namespace Ext {
namespace InspectBadge {

namespace {

constexpr int32_t kLookEvery = 6;     // frames between two looks at the map
constexpr int32_t kBelow = 26;        // from the pointer to the sign, layout units
constexpr int32_t kEdge = 4;

class BadgeDialog;
BadgeDialog* g_dialog = nullptr;
int32_t g_wait = 0;

class BadgeDialog final : public UI::DialogInstance {
public:
    BadgeDialog(UI::UserInterface* ui, const UI::Dialog* dialog)
        : UI::DialogInstance(ui, dialog, Object::InternalPtr<UI::DialogInstance>(), nullptr, nullptr, 0) {}
    ~BadgeDialog() override {
        if (g_dialog == this) g_dialog = nullptr;
    }
    void OnOpened() override {
        g_dialog = this;
        SetFlagsOnOff(UI::kDialogFlagNoMouseCapture, 0);
    }
    void OnClosed() override {
        if (g_dialog == this) g_dialog = nullptr;
    }

    void Show(const std::string& name, const std::string& line) {
        if (name != _name) Set("textBadgeName", name);
        if (line != _line) Set("textBadgeLine", line);
        _name = name;
        _line = line;
    }

    // Under the pointer, else above it, whole on the screen.
    void Place(int32_t x, int32_t y, int32_t width, int32_t height) {
        UI::Element* root = _root.Get();
        if (root == nullptr) return;
        int32_t w = 0;
        int32_t h = 0;
        root->GetPaddedSize(w, h);
        int32_t left = x - w / 2;
        int32_t top = y + kBelow;
        if (top + h > height - kEdge) top = y - kBelow - h;
        if (left + w > width - kEdge) left = width - kEdge - w;
        if (left < kEdge) left = kEdge;
        if (left == _upperLeftX && top == _upperLeftY) return;
        SetUpperLeft(left, top, false);
    }

private:
    void Set(const char* element, const std::string& text) {
        UI::TextElement* e = Ext::FindElement<UI::TextElement>(_root.Get(), element);
        if (e != nullptr) e->SetParameter(0, System::String(text.c_str()));
    }

    std::string _name;
    std::string _line;
};

void Close() {
    if (g_dialog == nullptr) return;
    UI::UserInterface* ui = GameUpdateLoop::_singleton != nullptr ? GameUpdateLoop::_singleton->m_userInterface : nullptr;
    if (ui == nullptr) return;
    Object::InternalPtr<UI::DialogInstance> ref(g_dialog);
    ui->CloseDialog(&ref);
}

void Open(UI::UserInterface* ui) {
    const ::Object::External* found =
        ::Object::ExternalFactory::_singleton->FindOrLoad(System::Filename("Dialog/InspectBadge.rsc"));
    if (!::Object::IsDerivedFromNullSafe(found, UI::Dialog::TypeId())) return;
    void* memory = System::MemoryAllocator::MemAlloc(sizeof(BadgeDialog), 8);
    if (memory == nullptr) return;
    BadgeDialog* dialog = ::new (memory) BadgeDialog(ui, static_cast<const UI::Dialog*>(found));
    Object::InternalPtr<UI::DialogInstance> ref(dialog);
    ui->AddDialog(&ref);   // dispatches OnOpened
}

void Add(std::string& line, const std::string& what) {
    line += (line.empty() ? "" : "  -  ") + what;
}

// Null for a building with no trade of its own: a barn has the component only for those who build it.
const WorkPlaceComponent* JobsOf(const ComponentEntity& building) {
    const WorkPlaceComponent* work = building.FindComponent<WorkPlaceComponent>();
    return work != nullptr && work->profession != nullptr ? work : nullptr;
}

// What works there, how full it is, and what it lacks.
std::string LineOf(const ComponentEntity& building) {
    std::string line;
    if (const StateMachineComponent* sm = building.FindComponent<StateMachineComponent>()) {
        const int8_t state = static_cast<int8_t>(sm->stateMachine.currentInput);
        if (state == StateByte(BuildingState::ClearSite) || state == StateByte(BuildingState::GatherMaterials) ||
            state == StateByte(BuildingState::Construct)) {
            return "being built";
        }
        if (state >= StateByte(BuildingState::Demolish) && state <= StateByte(BuildingState::Collapse))
            return "being taken down";
        if (state == StateByte(BuildingState::Rubble)) return "in ruins";
    }
    if (const ResidenceComponent* home = building.FindComponent<ResidenceComponent>()) {
        const uint32_t people = home->CountResidents();
        Add(line, people == 0 ? "empty" : std::to_string(people) + (people == 1 ? " person" : " people"));
    } else if (const WorkPlaceComponent* work = JobsOf(building)) {
        // The most it takes is worked out by the game when it is first asked: until then the workers alone.
        const WorkComponent* most = building.FindComponent<WorkComponent>();
        std::string workers = std::to_string(work->workers.GetSize());
        if (most != nullptr && most->workState > 0) workers += " of " + std::to_string(most->workState);
        if (!work->isAccepting) Add(line, "closed");
        else Add(line, workers + " workers");
    }
    const StorageComponent* store = building.FindComponent<StorageComponent>();
    if (store != nullptr && store->capacity > 0) {
        const int64_t percent = static_cast<int64_t>(store->QueryCount()) * 100 / store->capacity;
        Add(line, std::to_string(percent) + "% full");
    }
    const char* trouble = nullptr;
    if (AlertCycle::RankOfMask(AlertCycle::IconOf(building), &trouble) >= 0) Add(line, trouble);
    return line;
}

const ComponentEntity* Under(float x, float y) {
    Math::Vector3 at(0.0f, 0.0f, 0.0f);
    if (!Gamepad::GroundAt(x, y, &at)) return nullptr;
    const int32_t size = GameUpdateLoop::_singleton->m_game->size;
    const int32_t col = static_cast<int32_t>(at.x + static_cast<float>(size >> 1));
    const int32_t row = static_cast<int32_t>(at.y + static_cast<float>(size >> 1));
    if (col < 0 || row < 0 || col >= size || row >= size) return nullptr;
    return AlertCycle::BuildingAt(size * row + col);
}

}  // namespace

bool Showing() {
    return g_dialog != nullptr;
}

void Frame(bool look, float x, float y) {
    const GameUpdateLoop* game = GameUpdateLoop::_singleton;
    UI::UserInterface* ui = game != nullptr ? game->m_userInterface : nullptr;
    const Video::Device* screen = Video::Device::_singleton;
    if (!look || ui == nullptr || game->m_game == nullptr || screen == nullptr) {
        Close();
        g_wait = 0;
        return;
    }
    if (--g_wait <= 0) {
        g_wait = kLookEvery;
        const ComponentEntity* building = Under(x, y);
        if (building == nullptr) {
            Close();
            return;
        }
        if (g_dialog == nullptr) Open(ui);
        if (g_dialog != nullptr) g_dialog->Show(AlertCycle::NameOf(*building), LineOf(*building));
    }
    if (g_dialog == nullptr) return;
    const float scale = ui->_uiScale;
    g_dialog->Place(static_cast<int32_t>(x * scale), static_cast<int32_t>(y * scale),
                    static_cast<int32_t>(static_cast<float>(screen->backBufferWidth) * scale),
                    static_cast<int32_t>(static_cast<float>(screen->backBufferHeight) * scale));
}

}  // namespace InspectBadge
}  // namespace Ext
