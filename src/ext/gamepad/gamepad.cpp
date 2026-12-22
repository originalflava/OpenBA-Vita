// ============================================================================
// src/ext/gamepad/gamepad.cpp -- NOT RETAIL. ext.gamepad (gamepad.h has the contract)
// ============================================================================

#include "ext/gamepad/gamepad.h"
#include "ext/gamepad/bindings.h"
#include "ext/gamepad/buttons_tab.h"
#include "ext/gamepad/gamepad_math.h"
#include "ext/gamepad/ground.h"
#include "ext/gamepad/hints.h"
#include "ext/gamepad/targets.h"

#include "ext/alert_cycle/alert_cycle.h"
#include "ext/alert_cycle/building_words.h"
#include "ext/building_finder/building_finder.h"
#include "ext/building_finder/finder_core.h"
#include "ext/inspect_badge/inspect_badge.h"
#include "ext/phone_menu/touch_hold.h"   // ToolTipSize, LayToolTipAt
#include "ext/registry.h"
#include "ext/touch_mode/touch_math.h"   // the camera controls' rates
#include "ext/touch_pan/touch_pan.h"

#include "platform_gamepad.h"

#include "Component/ModelComponent.h"
#include "Dialog/ToolbarDialog.h"
#include "Entity/ComponentEntity.h"   // the tools' InternalPtr<ComponentEntity>
#include "Game/GameUpdateLoop.h"
#include "Game/Map.h"
#include "Game/PlayerController.h"
#include "Game/PlayerToolManager.h"
#include "Game/inputbindings.h"
#include "Player/EditTool.h"
#include "Player/PathTool.h"
#include "Player/PlacementTool.h"
#include "Player/RotationSetting.h"
#include "Player/Tool.h"
#include "input/Device.h"
#include "input/Input.h"
#include "io/Persistence.h"
#include "system/EnumFlags.h"
#include "ui/ButtonElement.h"
#include "ui/ComboDialog.h"
#include "ui/ContainerElement.h"
#include "ui/DialogInstance.h"
#include "ui/ScrollElement.h"
#include "ui/TabElement.h"
#include "ui/ToolTipDialog.h"
#include "ui/UserInterface.h"
#include "video/Device.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

namespace Ext {
namespace Gamepad {

namespace {

namespace Pad = Platform::Gamepad;
using Device = ::Input::Device;

constexpr int32_t kMouseX = ToUnderlying(Device::MouseInput::X);
constexpr int32_t kMouseY = ToUnderlying(Device::MouseInput::Y);
constexpr int32_t kMouseDx = ToUnderlying(Device::MouseInput::DeltaX);
constexpr int32_t kMouseDy = ToUnderlying(Device::MouseInput::DeltaY);
constexpr int32_t kMouseLeft = ToUnderlying(Device::MouseInput::Left);
constexpr int32_t kMouseWheel = ToUnderlying(Device::MouseInput::Wheel);

// Speeds, in the screen's short edge a second.
constexpr float kStickPointer = 1.5f;      // the left stick's pointer at full tilt
constexpr float kMapPointer = 0.55f;       // the D-pad held on the map
constexpr float kMapPointerStep = 0.03f;   // one press of it, in short edges (16 px on the Vita)
constexpr float kMapHoldDelay = 0.25f;     // seconds from the press to the steady move
constexpr float kMapFaster = 2.0f;         // the held pointer gains this many times its speed ...
constexpr float kMapFasterIn = 1.5f;       // ... in so many seconds
constexpr float kTilesSlow = 7.0f;         // a building in hand: tiles a second at first, and after kMapFasterIn
constexpr float kTilesFast = 24.0f;
constexpr float kScreenEdge = 0.14f;       // so near the screen's edge the map moves instead of the pointer
constexpr float kZoomHoldDelay = 0.3f;     // a shorter press is one step of zoom
constexpr double kMessageShows = 4.0;
constexpr double kCatchWaits = 6.0;        // the buttons tab: how long it waits for a chord
constexpr float kScrollEvery = 0.12f;      // seconds between two wheel steps
constexpr float kScrollTilt = 0.5f;
constexpr int32_t kRowMargin = 6;          // kept free above and below a row scrolled into view, layout units
constexpr int32_t kLabelGap = 8;           // between a control and its tooltip, the frame's 3 included, layout units
constexpr double kEdgeLife = 0.5;         // a press no window took in this time (a loading screen) is dropped
constexpr double kPanelSettles = 1.0;      // a panel's first layouts
constexpr double kOpensWithin = 1.5;      // a window that comes this soon after a click is the one it opened

struct Step {
    float x;
    float y;
    bool left;
};

struct Remembered {
    const void* window;   // compared, never read
    float x;
    float y;
};

bool (*g_source)(Pad::State* out) = nullptr;
bool g_active = false;        // the pad has the pointer
Pad::State g_pad;             // the last read
Bindings g_bindings = Bindings::Defaults();
Resolver g_resolver;
ResetHold g_reset;
Catcher g_catcher;
void (*g_onChord)(const Chord* chord) = nullptr;   // the buttons tab waits for a chord
double g_catchUntil = 0.0;
uint32_t g_down = 0;          // the actions held now, 1 << Act
uint32_t g_pressed = 0;       // the actions the windows have not seen yet
double g_pressedAt = 0.0;
double g_lastPoll = 0.0;
double g_lastLayout = 0.0;
float g_x = 0.0f;             // the pointer, engine pixels
float g_y = 0.0f;
std::vector<Step> g_steps;    // pointer states to show, one per poll, before the pad's own
int16_t g_prev[Device::kMouseInputCount] = {};
int16_t g_rawX = 0;           // the platform's own pointer, to notice a mouse
int16_t g_rawY = 0;
bool g_rawKnown = false;      // false right after a finger wrote over it
bool g_windows = true;        // the pad works on windows (false: on the map)
bool g_toolbar = false;       // the player asked for the toolbar and panels (Select)
bool g_toolBefore = false;
bool g_onSlider = false;
bool g_snapped = false;       // the pointer was put on a control: the frame shows it, the cursor is hidden
CursorTimer g_cursor;         // the cursor off a control: hidden a little after its last move
bool g_crossShows = false;    // Cross went down with no cursor on the map: no click until it is let go
float g_scrollWait = 0.0f;
float g_mapHeld = 0.0f;
float g_tileWait = 0.0f;
float g_zoomHeld = 0.0f;
float g_zoomSteps = 0.0f;     // not yet given to the camera, + in
Point g_mapAt;                // where the pointer last was on the map, engine pixels
bool g_mapKnown = false;
Point g_barAt;                // ... and on the toolbar
bool g_barKnown = false;
ComponentDescription* g_lastTool = nullptr;   // the town's last building or tool (its toolbar template)
std::string g_message;
double g_messageUntil = 0.0;
Repeat g_repeat;
const void* g_scope = nullptr;   // the window the D-pad works in, compared, never read
std::vector<Remembered> g_remembered;
PanelWatch g_watch;                   // the town's windows
const UI::UserInterface* g_watched = nullptr;
std::vector<const void*> g_open;      // this frame's, for g_watch
std::vector<const void*> g_entered;   // the panels the D-pad went into by itself, the last one last; compared only
bool g_fromToolbar = false;           // ... from the toolbar: closing the last goes back there, not to the map
double g_enteredAt = -10.0;           // when the last one was entered, while it settles
double g_clickAt = -10.0;            // the last left press, a finger's or the pad's

struct Frame {
    const UI::UserInterface* ui = nullptr;
    bool on = false;
    Rect rect;
};
Frame g_frame;

double Now() {
    using Clock = std::chrono::steady_clock;
    static const Clock::time_point start = Clock::now();
    return std::chrono::duration<double>(Clock::now() - start).count();
}

void ScreenSize(float& w, float& h) {
    const Video::Device* dev = Video::Device::_singleton;
    w = dev != nullptr ? static_cast<float>(dev->backBufferWidth) : 1.0f;
    h = dev != nullptr ? static_cast<float>(dev->backBufferHeight) : 1.0f;
}

float ShortEdge() {
    float w = 0.0f;
    float h = 0.0f;
    ScreenSize(w, h);
    return w < h ? w : h;
}

void MovePointer(float x, float y) {
    float w = 0.0f;
    float h = 0.0f;
    ScreenSize(w, h);
    g_x = std::clamp(x, 0.0f, w - 1.0f);
    g_y = std::clamp(y, 0.0f, h - 1.0f);
}

// Back to the map: where the pointer was on it, else the middle.
void PointerToMap() {
    float w = 0.0f;
    float h = 0.0f;
    ScreenSize(w, h);
    if (g_mapKnown) MovePointer(static_cast<float>(g_mapAt.x), static_cast<float>(g_mapAt.y));
    else MovePointer(0.5f * w, 0.5f * h);
    g_snapped = false;
}

void Click(float x, float y) {
    MovePointer(x, y);
    g_steps.push_back({ g_x, g_y, false });
    g_steps.push_back({ g_x, g_y, true });
    g_steps.push_back({ g_x, g_y, false });
}

constexpr uint32_t Bit(Act act) { return 1u << static_cast<int32_t>(act); }
constexpr uint32_t kDirs = Bit(Act::Up) | Bit(Act::Down) | Bit(Act::Left) | Bit(Act::Right);

Dir DirOf(uint32_t acts) {
    if ((acts & Bit(Act::Up)) != 0) return Dir::Up;
    if ((acts & Bit(Act::Down)) != 0) return Dir::Down;
    if ((acts & Bit(Act::Left)) != 0) return Dir::Left;
    if ((acts & Bit(Act::Right)) != 0) return Dir::Right;
    return Dir::None;
}

int32_t Axis(uint32_t acts, Act minus, Act plus) {
    return ((acts & Bit(plus)) != 0 ? 1 : 0) - ((acts & Bit(minus)) != 0 ? 1 : 0);
}

void SetInput(Device::State& st, int16_t value, int16_t& prev) {
    st.pressed = prev == 0 && value != 0;
    st.released = prev != 0 && value == 0;
    st.value = value;
    st.normalized = static_cast<float>(value) / 32767.0f;
    if (value == 0) {
        st.holdTicks = 0;
        st.repeat = false;
    }
    prev = value;
}

// The input the KeyMap binds `action` to (its first bound slot), pressed until the next poll.
void PressAction(GameKey action) {
    Device* dev = Device::_singleton;
    const ::Input::KeyMap* km = ::Input::Configuration::_singleton != nullptr
                                    ? ::Input::Configuration::_singleton->_keyMap
                                    : nullptr;
    if (dev == nullptr || km == nullptr) return;
    const int32_t id = ToUnderlying(action);
    for (int32_t slot = 0; slot < 2; ++slot) {
        const int32_t device = static_cast<int8_t>(km->GetDeviceForId(id, slot));
        const int32_t input = km->GetInputForId(id, slot);
        if (device != ToUnderlying(Device::InputDevice::Keyboard) || input < 0 ||
            input >= Device::kKeyboardInputCount) {
            continue;
        }
        dev->_keyboard[input].pressed = true;
        return;
    }
}

// ---- the game's tool -----------------------------------------------------------------------------------

PlayerToolManager* ToolManager() {
    return GameUpdateLoop::_singleton != nullptr ? GameUpdateLoop::_singleton->m_toolManager : nullptr;
}

Tool* BuildTool() {
    const PlayerToolManager* manager = ToolManager();
    Tool* tool = manager != nullptr ? manager->currentTool.Get() : nullptr;
    if (tool == nullptr || tool->IsA(EditTool::TypeId()) || tool->IsA(PathTool::TypeId())) return nullptr;
    return tool;
}

// PlayerToolManager::UpdateHotkeys' right click: a drag in progress ends first, then the tool goes.
bool PutToolDown() {
    PlayerToolManager* manager = ToolManager();
    Tool* tool = BuildTool();
    if (tool == nullptr || manager->tutorialRestricted != 0) return false;
    if (tool->OnCancel() == 0) manager->SelectTool(nullptr);
    return true;
}

// Engine pixel (x, y) lies on the toolbar or one of its menus.
bool OnToolbar(float x, float y) {
    const GameUpdateLoop* game = GameUpdateLoop::_singleton;
    const UI::UserInterface* ui = game != nullptr ? game->m_userInterface : nullptr;
    if (ui == nullptr) return false;
    const ::Object::InternalPtr<UI::DialogInstance> hit = ui->GetFirstContainedDialog(
        static_cast<int32_t>(x * ui->_uiScale), static_cast<int32_t>(y * ui->_uiScale));
    return ::Object::IsDerivedFromNullSafe(hit.Get(), ToolbarDialog::TypeId());
}

// The D-pad on the map: the pointer stops at the toolbar, where a building in hand would vanish and Cross would
// press a button. It slides along the edge.
void MoveOnMap(float dx, float dy) {
    const float x = g_x;
    const float y = g_y;
    const float tries[3][2] = { { dx, dy }, { dx, 0.0f }, { 0.0f, dy } };
    for (const float(&t)[2] : tries) {
        MovePointer(x + t[0], y + t[1]);
        if (!OnToolbar(g_x, g_y)) return;
    }
    MovePointer(x, y);
}

// The D-pad with a building in hand: exactly one tile of the map. Near the screen's edge, and before the toolbar,
// the map comes to the pointer instead.
void MoveOneTile(int32_t right, int32_t up) {
    Math::Vector3 at(0.0f, 0.0f, 0.0f);
    if (!GroundAt(g_x, g_y, &at)) return;
    const Math::Vector3 here = TileBeside(at, 0, 0);
    const Math::Vector3 to = TileBeside(at, right, up);
    float x = 0.0f;
    float y = 0.0f;
    if (!ScreenOf(to, &x, &y)) return;
    float w = 0.0f;
    float h = 0.0f;
    ScreenSize(w, h);
    const bool leaves = (x < kScreenEdge * w && x < g_x) || (x > (1.0f - kScreenEdge) * w && x > g_x) ||
                        (y < kScreenEdge * h && y < g_y) || (y > (1.0f - kScreenEdge) * h && y > g_y);
    if (!leaves && !OnToolbar(x, y)) {
        MovePointer(std::round(x), std::round(y));
        return;
    }
    PlayerController* pc = GameUpdateLoop::_singleton->m_playerController;
    pc->target.x += to.x - here.x;
    pc->target.y += to.y - here.y;
}

// The map under the D-pad, this poll.
void DPadOnMap(uint32_t pressed, float dt, double now) {
    const bool step = (pressed & kDirs) != 0;
    if (!step && (g_down & kDirs) == 0) {
        g_mapHeld = 0.0f;
        return;
    }
    const uint32_t acts = step ? pressed : g_down;
    const int32_t right = Axis(acts, Act::Left, Act::Right);
    const int32_t down = Axis(acts, Act::Up, Act::Down);
    g_mapHeld = step ? 0.0f : g_mapHeld + dt;
    const float faster = std::clamp((g_mapHeld - kMapHoldDelay) / kMapFasterIn, 0.0f, 1.0f);
    const float speed = static_cast<float>(Val().gamepad_pointer_speed) * 0.01f;
    if (BuildTool() != nullptr) {
        g_tileWait -= dt;
        const bool next = !step && g_mapHeld > kMapHoldDelay && g_tileWait <= 0.0f;
        if (!step && !next) return;
        g_tileWait = 1.0f / ((kTilesSlow + (kTilesFast - kTilesSlow) * faster) * speed);
        MoveOneTile(right, -down);
    } else {
        float by = 0.0f;
        if (step) by = kMapPointerStep;
        else if (g_mapHeld > kMapHoldDelay) by = kMapPointer * (1.0f + kMapFaster * faster) * speed * dt;
        if (by == 0.0f) return;
        by *= ShortEdge();
        MoveOnMap(static_cast<float>(right) * by, static_cast<float>(down) * by);
    }
    g_cursor.Show(now);
}

// ---- the windows ---------------------------------------------------------------------------------------

int32_t SpotUnderPointer(const Scan& scan, float uiScale) {
    const int32_t x = static_cast<int32_t>(g_x * uiScale);
    const int32_t y = static_cast<int32_t>(g_y * uiScale);
    int32_t best = -1;
    int64_t bestArea = 0;
    for (size_t i = 0; i < scan.spots.size(); ++i) {
        const Spot& s = scan.spots[i];
        if (!s.visible || !s.rect.Contains(x, y)) continue;
        const int64_t area = static_cast<int64_t>(s.rect.right - s.rect.left) * (s.rect.bottom - s.rect.top);
        if (best >= 0 && area >= bestArea) continue;
        best = static_cast<int32_t>(i);
        bestArea = area;
    }
    return best;
}

// Scrolls spot `i`'s list until it shows; the spot's rectangle moves with it.
void ShowSpot(Scan& scan, int32_t i) {
    Spot& s = scan.spots[static_cast<size_t>(i)];
    const Target& t = scan.targets[static_cast<size_t>(i)];
    if (t.list == nullptr || t.list->_children.GetSize() < 2 || t.list->_children[1] == nullptr) return;
    UI::ScrollElement* bar = static_cast<UI::ScrollElement*>(t.list->_children[1]);
    const int32_t want = ScrollToShow(s.rect, t.window, kRowMargin);
    if (want == 0) return;
    const float before = bar->_currentValue;
    const float after = std::clamp(before + static_cast<float>(want) / t.scale, 0.0f, std::max(bar->_maxValue, 0.0f));
    bar->_currentValue = after;
    t.list->_wheelImpulse = 0;
    const int32_t moved = static_cast<int32_t>(
        static_cast<float>(static_cast<int32_t>(after) - static_cast<int32_t>(before)) * t.scale);
    s.rect.top -= moved;
    s.rect.bottom -= moved;
}

void PointAt(Scan& scan, int32_t i, float uiScale) {
    if (i < 0) return;
    ShowSpot(scan, i);
    const Rect& r = scan.spots[static_cast<size_t>(i)].rect;
    MovePointer((static_cast<float>(r.CentreX()) + 0.5f) / uiScale, (static_cast<float>(r.CentreY()) + 0.5f) / uiScale);
    g_snapped = true;
}

void ClickElement(const UI::Element* e, float scale, float uiScale) {
    const Rect r = HitRect(e, scale);
    Click((static_cast<float>(r.CentreX()) + 0.5f) / uiScale, (static_cast<float>(r.CentreY()) + 0.5f) / uiScale);
    g_snapped = true;
}

ToolbarDialog* Toolbar(const Scan& scan) {
    for (UI::DialogInstance* d : scan.dialogs) {
        if (!::Object::IsDerivedFromNullSafe(d, ToolbarDialog::TypeId()) || d->_parent.Get() != nullptr) continue;
        return static_cast<ToolbarDialog*>(d);
    }
    return nullptr;
}

// The first control of `dialog`.
int32_t FirstOf(const Scan& scan, const UI::DialogInstance* dialog) {
    std::vector<Spot> own;
    std::vector<int32_t> index;
    for (size_t i = 0; i < scan.spots.size(); ++i) {
        if (scan.targets[i].dialog != dialog) continue;
        own.push_back(scan.spots[i]);
        index.push_back(static_cast<int32_t>(i));
    }
    const int32_t first = First(own);
    return first >= 0 ? index[static_cast<size_t>(first)] : -1;
}

// Where the D-pad stands when a panel opens: its first control below the title bar, or the title bar's own.
int32_t FirstInPanel(const Scan& scan, const UI::DialogInstance* panel) {
    std::vector<Spot> own;
    std::vector<int32_t> index;
    for (size_t i = 0; i < scan.spots.size(); ++i) {
        if (scan.targets[i].dialog != panel || scan.targets[i].title) continue;
        own.push_back(scan.spots[i]);
        index.push_back(static_cast<int32_t>(i));
    }
    const int32_t first = First(own);
    return first >= 0 ? index[static_cast<size_t>(first)] : FirstOf(scan, panel);
}

// In a panel the D-pad entered, that panel's own controls come before anything beside it.
int32_t NextSpot(const Scan& scan, int32_t at, Dir dir) {
    if (!g_entered.empty()) {
        std::vector<Spot> own = scan.spots;
        const UI::DialogInstance* here = scan.targets[static_cast<size_t>(at)].dialog;
        for (size_t i = 0; i < own.size(); ++i) {
            if (scan.targets[i].dialog != here) own[i].visible = false;
        }
        const int32_t next = Next(own, at, dir);
        if (next >= 0) return next;
    }
    return Next(scan.spots, at, dir);
}

bool CloseToolbarMenu(const Scan& scan) {
    ToolbarDialog* bar = Toolbar(scan);
    if (bar == nullptr || bar->subDialog.Get() == nullptr) return false;
    bar->CloseSubDialog();
    return true;
}

// The panel the D-pad stands in, else the frontmost.
bool ClosePanel(const Scan& scan, float uiScale) {
    std::vector<UI::DialogInstance*> order = scan.dialogs;
    const int32_t under = g_windows ? SpotUnderPointer(scan, uiScale) : -1;
    if (under >= 0) order.insert(order.begin(), scan.targets[static_cast<size_t>(under)].dialog);
    for (UI::DialogInstance* d : order) {
        if (::Object::IsDerivedFromNullSafe(d, ToolbarDialog::TypeId())) continue;
        const UI::ButtonElement* back = BackButton(scan, d);
        if (back == nullptr) continue;
        ClickElement(back, UI::UserInterface::_extDialogScale != nullptr ? UI::UserInterface::_extDialogScale(d) : 1.0f,
                     uiScale);
        return true;
    }
    return false;
}

// Circle over the game with no window in the way.
void BackInGame(Scan& scan, float uiScale) {
    const int32_t under = SpotUnderPointer(scan, uiScale);
    const bool onBar = g_toolbar && under >= 0 &&
                       ::Object::IsDerivedFromNullSafe(scan.targets[static_cast<size_t>(under)].dialog,
                                                       ToolbarDialog::TypeId());
    if (PutToolDown()) return;
    if (onBar && CloseToolbarMenu(scan)) {
        PointAt(scan, FirstOf(scan, Toolbar(scan)), uiScale);
        return;
    }
    if (ClosePanel(scan, uiScale)) {
        if (!g_toolbar) {
            PointerToMap();
            g_steps.push_back({ g_x, g_y, false });
        }
        return;
    }
    if (CloseToolbarMenu(scan)) return;
    if (!g_toolbar) return;
    g_toolbar = false;
    PointerToMap();
}

// Circle on a window that holds the mouse.
void BackInWindow(const Scan& scan, float uiScale) {
    if (scan.dialogs.empty()) return;
    UI::DialogInstance* front = scan.modal != nullptr ? scan.modal : scan.dialogs.front();
    if (::Object::IsDerivedFromNullSafe(front, UI::ComboDialog::TypeId())) {
        // The open list closes on a press anywhere outside it.
        const Rect r = HitRect(front->_root.Get(), 1.0f);
        Click(static_cast<float>(r.left > 4 ? r.left - 3 : r.right + 3) / uiScale,
              static_cast<float>(r.CentreY()) / uiScale);
        return;
    }
    const UI::ButtonElement* back = BackButton(scan, front);
    if (back == nullptr) return;
    if (back->_keyIndex == ToUnderlying(GameKey::Cancel)) {
        PressAction(GameKey::Cancel);
        return;
    }
    ClickElement(back, UI::UserInterface::_extDialogScale != nullptr ? UI::UserInterface::_extDialogScale(front) : 1.0f,
                 uiScale);
}

void NextTab(const Scan& scan, int32_t by, float uiScale) {
    if (scan.tabs == nullptr) return;
    const int32_t n = scan.tabs->_tabCount;
    for (int32_t i = 1; i < n; ++i) {
        const UI::Element* button = TabButton(scan.tabs, (scan.tabs->_activeTab + by * i + n * i) % n);
        if (button == nullptr || !button->IsVisible() || !button->IsEnabled()) continue;
        ClickElement(button, scan.tabScale, uiScale);
        return;
    }
}

// A slider moves by one of its steps for a press beside its thumb.
void NudgeSlider(const Rect& r, bool right, float uiScale) {
    const float x = static_cast<float>(right ? r.right - 2 : r.left + 2) / uiScale;
    const float y = static_cast<float>(r.CentreY()) / uiScale;
    Click(x, y);
    MovePointer((static_cast<float>(r.CentreX()) + 0.5f) / uiScale, y);
}

// The window in front changed: its pointer is kept for when it comes back, the new one's is put on its first
// control (or back where it was).
void EnterScope(Scan& scan, const void* scope, float uiScale) {
    if (scope == g_scope) return;
    g_remembered.erase(std::remove_if(g_remembered.begin(), g_remembered.end(),
                                      [](const Remembered& r) { return r.window == g_scope; }),
                       g_remembered.end());
    if (g_remembered.size() >= 8) g_remembered.erase(g_remembered.begin());
    g_remembered.push_back({ g_scope, g_x, g_y });
    g_scope = scope;
    for (const Remembered& r : g_remembered) {
        if (r.window != scope) continue;
        MovePointer(r.x, r.y);
        break;
    }
    if (SpotUnderPointer(scan, uiScale) < 0) PointAt(scan, First(scan.spots), uiScale);
}

// The town's windows are watched whoever has the pointer: a panel a finger opened is the D-pad's too.
void Watch(const UI::UserInterface* ui, double now) {
    const Device* dev = Device::_singleton;
    if (dev != nullptr && dev->_mouse[kMouseLeft].value != 0) g_clickAt = now;
    const GameUpdateLoop* game = GameUpdateLoop::_singleton;
    if (game == nullptr || game->m_userInterface != ui) {
        g_watched = nullptr;
        g_entered.clear();
        return;
    }
    if (g_watched != ui) {
        g_watch.Clear();
        g_entered.clear();
        g_mapKnown = false;
        g_barKnown = false;
        g_lastTool = nullptr;
    }
    g_watched = ui;
    g_open.clear();
    for (auto* node = ui->_dialogs._tail; node != nullptr; node = node->prev) {
        if (node->element != nullptr) g_open.push_back(node->element);
    }
    g_watch.Seen(g_open, now - g_clickAt < kOpensWithin);
}

UI::DialogInstance* InScan(const Scan& scan, const void* window) {
    for (UI::DialogInstance* d : scan.dialogs) {
        if (d == window) return d;
    }
    return nullptr;
}

// The town, no window in the way: into a panel that was just opened, and out of the ones that closed. Returns the
// window to put the pointer in, or null.
const UI::DialogInstance* FollowPanels(const Scan& scan, bool tool, double now) {
    const UI::DialogInstance* go = nullptr;
    const size_t before = g_entered.size();
    g_entered.erase(std::remove_if(g_entered.begin(), g_entered.end(),
                                   [&scan](const void* w) { return InScan(scan, w) == nullptr; }),
                    g_entered.end());
    if (g_entered.size() != before && g_toolbar) {
        if (!g_entered.empty()) {
            go = InScan(scan, g_entered.back());
        } else if (g_fromToolbar) {
            go = Toolbar(scan);
        } else {
            g_toolbar = false;
        }
    }
    for (UI::DialogInstance* d : scan.dialogs) {
        if (tool || !g_watch.Fresh(d) || ::Object::IsDerivedFromNullSafe(d, ToolbarDialog::TypeId())) continue;
        if (BackButton(scan, d) == nullptr) continue;
        if (g_entered.empty()) g_fromToolbar = g_toolbar;
        g_entered.push_back(d);
        g_toolbar = true;
        g_watch.SettleAll();
        go = d;
        break;
    }
    if (now - g_clickAt > kOpensWithin) g_watch.SettleAll();
    return go;
}

// On to the toolbar: the button the pointer left it from while it still shows, else the first.
void EnterToolbar(Scan& scan, float uiScale) {
    if (g_barKnown) {
        MovePointer(static_cast<float>(g_barAt.x), static_cast<float>(g_barAt.y));
        const int32_t at = SpotUnderPointer(scan, uiScale);
        if (at >= 0 && ::Object::IsDerivedFromNullSafe(scan.targets[static_cast<size_t>(at)].dialog,
                                                       ToolbarDialog::TypeId())) {
            g_snapped = true;
            return;
        }
    }
    PointAt(scan, FirstOf(scan, Toolbar(scan)), uiScale);
}

// The buttons that work the same on the map and over the town's panels.
void TownButtons(const Scan& scan, uint32_t pressed) {
    if ((pressed & Bit(Act::Pause)) != 0) PressAction(GameKey::TogglePause);
    ToolbarDialog* bar = Toolbar(scan);
    if (bar == nullptr) return;
    if ((pressed & Bit(Act::Slower)) != 0) bar->ChangeSpeed(-1);
    if ((pressed & Bit(Act::Faster)) != 0) bar->ChangeSpeed(1);
}

void Say(const std::string& what, double now) {
    g_message = what;
    g_messageUntil = now + kMessageShows;
}

// Another building like the one under the pointer, turned as it is.
std::string CopyBuilding() {
    Math::Vector3 at(0.0f, 0.0f, 0.0f);
    PlayerToolManager* manager = ToolManager();
    if (manager == nullptr || manager->tutorialRestricted != 0 || !GroundAt(g_x, g_y, &at)) return std::string();
    const int32_t size = GameUpdateLoop::_singleton->m_game->size;
    const int32_t col = static_cast<int32_t>(at.x + static_cast<float>(size >> 1));
    const int32_t row = static_cast<int32_t>(at.y + static_cast<float>(size >> 1));
    const ComponentEntity* building =
        col >= 0 && row >= 0 && col < size && row < size ? AlertCycle::BuildingAt(size * row + col) : nullptr;
    if (building == nullptr) return "No building here to copy";
    const ModelComponent* model = building->FindComponent<ModelComponent>();
    const float yaw = model != nullptr ? model->yaw : 0.0f;
    std::string said = AlertCycle::NameOf(*building) + " cannot be copied";
    BuildingFinder::AcquireItems();
    for (const BuildingFinder::Item& item : BuildingFinder::Items()) {
        if (item.tmpl != building->_description) continue;
        said = BuildingFinder::StartPlacing(item);
        break;
    }
    BuildingFinder::ReleaseItems();
    Tool* tool = manager->currentTool.Get();
    if (tool != nullptr && tool->IsA(PlacementTool::TypeId()) && manager->activeToolGroup == building->_description) {
        RotationSetting* setting = static_cast<PlacementTool*>(tool)->rotationIBP;
        if (setting != nullptr) setting->rotation = static_cast<int32_t>(std::lround(yaw / 90.0f)) & 3;
    }
    return said;
}

// The quick ways to a building or a trouble, on the map.
void QuickButtons(UI::UserInterface* ui, uint32_t pressed, double now) {
    if ((pressed & Bit(Act::CopyBuilding)) != 0) {
        Say(CopyBuilding(), now);
        g_cursor.Show(now);
    }
    if ((pressed & Bit(Act::Favorites)) != 0) {
        if (Ext().building_finder) {
            BuildingFinder::OpenFavoritesWindow(ui);
            g_clickAt = now;   // the D-pad goes into it, as into a window a click opened
        } else {
            Say("Turn on Find Buildings in the Extensions first", now);
        }
    }
    if ((pressed & Bit(Act::NextAlert)) != 0) {
        if (!Ext().alert_cycle) {
            Say("Turn on Next alert in the Extensions first", now);
            return;
        }
        Say(AlertCycle::Next(), now);
        float w = 0.0f;
        float h = 0.0f;
        ScreenSize(w, h);
        MovePointer(0.5f * w, 0.5f * h);
        g_cursor.Show(now);
    }
}

// UI::UserInterface::_extAfterLayout: the windows are laid out and the mouse is about to be read.
void AfterLayout(UI::UserInterface* ui) {
    g_frame = Frame();
    const double now = Now();
    if (Ext().gamepad) Watch(ui, now);
    const float dt = static_cast<float>(std::min(now - g_lastLayout, 0.25));
    g_lastLayout = now;
    if (Ext().gamepad && BuildTool() != nullptr) g_lastTool = ToolManager()->activeToolGroup;
    if (!Ext().gamepad || !g_active) return;
    Scan scan;
    Collect(ui, scan);
    if (scan.dialogs.empty()) return;
    const float uiScale = ui->_uiScale > 0.0f ? ui->_uiScale : 1.0f;
    const uint32_t pressed = now - g_pressedAt < kEdgeLife ? g_pressed : 0;
    g_pressed = 0;

    const GameUpdateLoop* game = GameUpdateLoop::_singleton;
    const bool town = game != nullptr && game->m_userInterface == ui;
    const bool inGame = town && scan.modal == nullptr;
    // A list or a question over a panel comes back to that panel.
    if (!town || (!inGame && g_entered.empty())) g_toolbar = false;
    const bool tool = inGame && BuildTool() != nullptr;
    if (tool && !g_toolBefore) {
        // A tool was just chosen: on to the map with it.
        g_toolbar = false;
        g_entered.clear();
        if (g_windows) PointerToMap();
        g_cursor.Show(now);
    }
    if (inGame) g_toolBefore = tool;

    const UI::DialogInstance* panel = inGame ? FollowPanels(scan, tool, now) : nullptr;
    if (inGame && (pressed & Bit(Act::Toolbar)) != 0) {
        g_toolbar = !g_toolbar;
        g_entered.clear();
        panel = nullptr;
        if (g_toolbar) EnterToolbar(scan, uiScale);
        else PointerToMap();
    }
    const bool wasWindows = g_windows;
    g_windows = !inGame || g_toolbar;
    if (!g_windows && wasWindows) PointerToMap();
    const void* scope = scan.modal != nullptr ? static_cast<const void*>(scan.modal)
                                              : (inGame ? nullptr : static_cast<const void*>(scan.dialogs.front()));
    if (g_windows) EnterScope(scan, scope, uiScale);
    else g_scope = scope;
    // A panel's first layouts still move it and turn its buttons on and off: until the player does something the
    // pointer is put on its first control again whenever nothing is left under it.
    if (panel != nullptr) g_enteredAt = now;
    if (pressed != 0 || now - g_enteredAt > kPanelSettles || !g_windows) g_enteredAt = -10.0;
    if (panel == nullptr && g_enteredAt > 0.0 && !g_entered.empty() && g_steps.empty() &&
        SpotUnderPointer(scan, uiScale) < 0) {
        panel = InScan(scan, g_entered.back());
    }
    if (panel != nullptr) PointAt(scan, FirstInPanel(scan, panel), uiScale);

    if (inGame) TownButtons(scan, pressed);
    if ((pressed & Bit(Act::Menu)) != 0) {
        const UI::ButtonElement* back = inGame ? nullptr : BackButton(scan, scan.dialogs.front());
        if (inGame || (back != nullptr && back->_keyIndex == ToUnderlying(GameKey::Cancel)))
            PressAction(GameKey::Cancel);
    }
    if ((pressed & Bit(Act::Back)) != 0) {
        if (inGame) BackInGame(scan, uiScale);
        else BackInWindow(scan, uiScale);
    }

    const Dir dir = g_repeat.Step(g_windows ? DirOf(pressed) : Dir::None, g_windows ? DirOf(g_down) : Dir::None, dt);
    if (g_windows) {
        if ((pressed & Bit(Act::PrevTab)) != 0) NextTab(scan, -1, uiScale);
        if ((pressed & Bit(Act::NextTab)) != 0) NextTab(scan, 1, uiScale);
        // The press that brought the pad back to a panel a finger opened only shows where it is.
        if (dir != Dir::None && g_steps.empty() && panel == nullptr) {
            const int32_t at = SpotUnderPointer(scan, uiScale);
            const bool sideways = dir == Dir::Left || dir == Dir::Right;
            if (at < 0) {
                PointAt(scan, Nearest(scan.spots, static_cast<int32_t>(g_x * uiScale), static_cast<int32_t>(g_y * uiScale)),
                        uiScale);
            } else if (sideways && scan.targets[static_cast<size_t>(at)].kind == Kind::Slider) {
                NudgeSlider(scan.spots[static_cast<size_t>(at)].rect, dir == Dir::Right, uiScale);
            } else {
                PointAt(scan, NextSpot(scan, at, dir), uiScale);
            }
        }
    } else if (tool && BuildTool() != nullptr) {
        if ((pressed & Bit(Act::TurnLeft)) != 0) PressAction(GameKey::StructureLeft);
        if ((pressed & Bit(Act::TurnRight)) != 0) PressAction(GameKey::StructureRight);
        if ((pressed & Bit(Act::OtherModel)) != 0) PressAction(GameKey::StructureType);
    } else if (!tool && (pressed & Bit(Act::LastTool)) != 0 && g_lastTool != nullptr) {
        PlayerToolManager* manager = ToolManager();
        if (manager->tutorialRestricted == 0) manager->SelectTool(g_lastTool);
    }
    if (!g_windows) QuickButtons(ui, pressed, now);

    const int32_t at = g_windows ? SpotUnderPointer(scan, uiScale) : -1;
    if (inGame && at >= 0 && ::Object::IsDerivedFromNullSafe(scan.targets[static_cast<size_t>(at)].dialog,
                                                             ToolbarDialog::TypeId())) {
        g_barAt = { static_cast<int32_t>(g_x), static_cast<int32_t>(g_y) };
        g_barKnown = true;
    }
    g_onSlider = at >= 0 && scan.targets[static_cast<size_t>(at)].kind == Kind::Slider;
    g_frame.ui = ui;
    g_frame.on = at >= 0;
    if (at >= 0) g_frame.rect = scan.spots[static_cast<size_t>(at)].rect;

    // This frame's hover already sees the pointer where it went.
    if (Device* dev = Device::_singleton; dev != nullptr && g_steps.empty()) {
        dev->_mouse[kMouseX].value = static_cast<int16_t>(g_x);
        dev->_mouse[kMouseY].value = static_cast<int16_t>(g_y);
    }
}

// UI::UserInterface::_extFocusFrame.
bool FocusFrame(const UI::UserInterface* ui, int32_t* rect, bool* cursor) {
    if (!Ext().gamepad || !g_active || g_frame.ui != ui) return false;
    *cursor = !(g_frame.on && g_snapped) && g_cursor.Shown(Now());
    if (!g_frame.on) return false;
    rect[0] = g_frame.rect.left;
    rect[1] = g_frame.rect.top;
    rect[2] = g_frame.rect.right;
    rect[3] = g_frame.rect.bottom;
    return true;
}

void LetGo() {
    if (!g_active) return;
    g_active = false;
    g_steps.clear();
    g_pressed = 0;
    g_down = 0;
    g_resolver.Clear();
    g_toolbar = false;
    g_entered.clear();
}

// The pointer is over the town itself: a game runs, no window holds the mouse and none is under it. `free`: the
// first two alone.
bool OverMap(float x, float y, bool* free) {
    *free = false;
    const GameUpdateLoop* game = GameUpdateLoop::_singleton;
    const UI::UserInterface* ui = game != nullptr ? game->m_userInterface : nullptr;
    if (ui == nullptr || game->m_playerController == nullptr) return false;
    for (auto* node = ui->_dialogs._tail; node != nullptr; node = node->prev) {
        if (node->element != nullptr && (node->element->_flags & UI::kDialogFlagModal) != 0) return false;
    }
    *free = true;
    return ui->GetFirstContainedDialog(static_cast<int32_t>(x * ui->_uiScale), static_cast<int32_t>(y * ui->_uiScale))
               .Get() == nullptr;
}

void TakePointer(const Device& dev) {
    g_active = true;
    g_x = static_cast<float>(dev._mouse[kMouseX].value);
    g_y = static_cast<float>(dev._mouse[kMouseY].value);
    for (int32_t i = 0; i < Device::kMouseInputCount; ++i) g_prev[i] = dev._mouse[i].value;
    g_steps.clear();
    g_snapped = false;
    g_cursor.Hide();
    g_crossShows = false;
    g_toolbar = false;
    // A finger or a mouse left it somewhere: it stays there on the map, and goes back to its own place from a panel.
    bool town = false;
    const bool onMap = OverMap(g_x, g_y, &town);
    g_windows = !town;
    if (town && !onMap) PointerToMap();
    g_scope = nullptr;
    static bool s_said = false;
    if (!s_said) std::fprintf(stderr, "[Gamepad] the pad has the pointer\n");
    s_said = true;
}

constexpr const char* kBindSection = "pad.";

void LoadBindings() {
    const ::IO::Persistence* p = ::IO::Persistence::_singleton;
    g_bindings = Bindings::Defaults();
    if (p == nullptr) return;
    for (int32_t i = 0; i < kActCount; ++i) {
        const ActInfo& act = Info(static_cast<Act>(i));
        const System::String key = System::String::Format("%s%s", kBindSection, act.id);
        const RtIo::SettingsNode* node = p->_settingsMap.Find(key._data);
        const char* text = node != nullptr ? node->element.value._data : nullptr;
        if (text != nullptr && !ParseChord(text, &g_bindings.of[i]))
            std::fprintf(stderr, "[Gamepad] settings.cfg: pad.%s=%s is no button\n", act.id, text);
    }
}

void StoreBindings() {
    ::IO::Persistence* p = ::IO::Persistence::_singleton;
    if (p == nullptr) return;
    for (int32_t i = 0; i < kActCount; ++i) {
        const ActInfo& act = Info(static_cast<Act>(i));
        p->Set(kBindSection, act.id, 0);   // the node; its text follows, as Set has no text of its own
        const System::String key = System::String::Format("%s%s", kBindSection, act.id);
        p->_settingsMap.Find(key._data)->element.value = System::String(ChordText(g_bindings.of[i]).c_str());
    }
}

// Select + Start: everything the buttons tab can change about the pad's feel, and at once in settings.cfg.
void BackToDefaults(double now) {
    SetBindings(Bindings::Defaults());
    for (const char* id : { "gamepad_pointer_speed", "gamepad_camera_speed" }) SetValueAndRecord(*FindValueKey(id), 100);
    for (const char* id : { "gamepad_invert_y", "gamepad_swap_sticks" }) SetValueAndRecord(*FindValueKey(id), 0);
    PersistSettings();
    ShowDefaultsInTab();
    Say("The buttons are back to their defaults", now);
    std::fprintf(stderr, "[Gamepad] Select + Start: default buttons\n");
}

// The pad belongs to the buttons tab until a chord is whole.
void FeedCatcher(Pad::State& pad, float dt, double now) {
    Chord chord;
    const bool whole = g_catcher.Step(pad.down, pad.pressed, dt, &chord);
    pad.down = 0;
    pad.pressed = 0;
    if (!whole && now < g_catchUntil) return;
    void (*tell)(const Chord*) = g_onChord;
    g_onChord = nullptr;
    tell(whole ? &chord : nullptr);
}

// Select and Start held together mean the defaults: the second of them does nothing of its own.
void WatchReset(Pad::State& pad, float dt, double now) {
    if (g_reset.Step(pad.down, dt)) BackToDefaults(now);
    constexpr uint32_t kBoth = Pad::kSelect | Pad::kStart;
    if ((pad.down & kBoth) != kBoth) return;
    for (const Chord& c : g_bindings.of) {
        if ((c.button | c.with) == kBoth) return;
    }
    pad.pressed &= ~kBoth;
}

// The zoom buttons on the map: one step a press, a steady zoom when held.
void ZoomButtons(uint32_t pressed, float dt) {
    const int32_t in = Axis(pressed, Act::ZoomOut, Act::ZoomIn);
    if (in != 0) {
        g_zoomSteps += static_cast<float>(in);
        g_zoomHeld = 0.0f;
        return;
    }
    const int32_t held = Axis(g_down, Act::ZoomOut, Act::ZoomIn);
    g_zoomHeld = held != 0 ? g_zoomHeld + dt : 0.0f;
    if (g_zoomHeld > kZoomHoldDelay) g_zoomSteps += static_cast<float>(held) * TouchMode::kZoomStepsPerSecond * dt;
}

}  // namespace

const Bindings& CurrentBindings() {
    return g_bindings;
}

void SetBindings(const Bindings& bindings) {
    g_bindings = bindings;
    g_resolver.Clear();
    StoreBindings();
}

void CatchChord(void (*done)(const Chord* chord)) {
    g_onChord = done;
    g_catcher.Start();
    g_catchUntil = Now() + kCatchWaits;
}

void SetSource(bool (*read)(Pad::State* out)) {
    g_source = read;
}

void Sync() {
    const bool faithful = CurrentProfile() == Profile::Faithful;
    UI::UserInterface::_extAfterLayout = faithful ? nullptr : &AfterLayout;
    UI::UserInterface::_extFocusFrame = faithful ? nullptr : &FocusFrame;
    LoadBindings();
}

void AfterUpdate(Device& dev) {
    if (!Ext().gamepad) {
        LetGo();
        return;
    }
    const double now = Now();
    const float dt = static_cast<float>(std::min(now - g_lastPoll, 0.25));
    g_lastPoll = now;
    Pad::State pad;
    if (!(g_source != nullptr ? g_source(&pad) : Pad::Read(&pad))) {
        LetGo();
        return;
    }
    if (g_onChord != nullptr) FeedCatcher(pad, dt, now);
    else WatchReset(pad, dt, now);
    if (Val().gamepad_swap_sticks != 0) {
        std::swap(pad.leftX, pad.rightX);
        std::swap(pad.leftY, pad.rightY);
    }
    g_pad = pad;
    float lx = 0.0f;
    float ly = 0.0f;
    float rx = 0.0f;
    float ry = 0.0f;
    Stick(pad.leftX, pad.leftY, lx, ly);
    Stick(pad.rightX, pad.rightY, rx, ry);
    const bool used = pad.pressed != 0 || lx != 0.0f || ly != 0.0f || rx != 0.0f || ry != 0.0f;

    // A line a finger has drawn waits for its answer: the pad gives it without taking the pointer.
    if (TouchPan::LinePinned()) {
        const Resolver::Out acts = g_resolver.Step(g_bindings, pad.down, pad.pressed, kInHand, dt);
        if ((acts.pressed & Bit(Act::Press)) != 0) TouchPan::AnswerPin(true);
        else if ((acts.pressed & Bit(Act::Back)) != 0) TouchPan::AnswerPin(false);
        g_down = 0;
        return;
    }

    // The last device used has the pointer: a finger down keeps it, and a mouse that moves takes it back.
    const bool finger = TouchPan::PointerIsFinger();
    if (used) TouchPan::ReleasePointer();
    const int16_t rawX = dev._mouse[kMouseX].value;
    const int16_t rawY = dev._mouse[kMouseY].value;
    const bool mouseMoved = g_rawKnown && !finger && (std::abs(rawX - g_rawX) > 2 || std::abs(rawY - g_rawY) > 2);
    g_rawKnown = !finger;
    g_rawX = rawX;
    g_rawY = rawY;
    if (TouchPan::PointerIsFinger() || (mouseMoved && !used)) {
        LetGo();
        return;
    }
    if (used && !g_active) {
        TakePointer(dev);
        // The D-pad goes on in the panel a finger opened; the sticks and the other buttons are for the map.
        constexpr uint32_t kPadDirs = Pad::kUp | Pad::kDown | Pad::kLeft | Pad::kRight;
        if ((pad.pressed & kPadDirs) == 0) g_watch.SettleAll();
    }
    if (!g_active) return;
    uint32_t place = kInWindow;
    if (!g_windows) place = BuildTool() != nullptr ? kInHand : kOnMap;
    const Resolver::Out acts = g_resolver.Step(g_bindings, pad.down, pad.pressed, place, dt);
    g_down = acts.down;
    if (acts.pressed != 0) {
        g_pressed |= acts.pressed;
        g_pressedAt = now;
    }

    int16_t wheel = 0;
    if (g_windows) {
        if (lx != 0.0f || ly != 0.0f) {
            const float speed =
                kStickPointer * static_cast<float>(Val().gamepad_pointer_speed) * 0.01f * ShortEdge() * dt;
            MovePointer(g_x + lx * speed, g_y + ly * speed);
            g_snapped = false;
            g_cursor.Show(now);
        }
        g_scrollWait -= dt;
        if (std::abs(ry) < kScrollTilt * kScrollTilt) {
            g_scrollWait = 0.0f;
        } else if (g_scrollWait <= 0.0f) {
            g_scrollWait = kScrollEvery;
            wheel = ry < 0.0f ? 1 : -1;
        }
    } else {
        // The map moves under a cursor nobody sees: ext.inspect_badge looks at the middle of the screen then.
        if (Ext().inspect_badge && (lx != 0.0f || ly != 0.0f) && !g_cursor.Shown(now) && BuildTool() == nullptr) {
            float w = 0.0f;
            float h = 0.0f;
            ScreenSize(w, h);
            MovePointer(0.5f * w, 0.5f * h);
        }
        DPadOnMap(acts.pressed, dt, now);
        ZoomButtons(acts.pressed, dt);
        g_mapAt = { static_cast<int32_t>(g_x), static_cast<int32_t>(g_y) };
        g_mapKnown = true;
    }

    // Cross is the left button for as long as it is held; a press that already ended gets its two polls.
    bool left = (g_down & Bit(Act::Press)) != 0;
    const bool crossPressed = (acts.pressed & Bit(Act::Press)) != 0;
    // Over a building ext.inspect_badge names, the player can see what Cross will open.
    if (crossPressed)
        g_crossShows = !g_windows && !g_cursor.Shown(now) && BuildTool() == nullptr && !InspectBadge::Showing();
    if ((left || crossPressed) && !g_windows) g_cursor.Show(now);
    const bool noClick = g_onSlider || g_crossShows;
    if (noClick) left = false;
    if (!left && !noClick && crossPressed) {
        g_steps.push_back({ g_x, g_y, true });
        g_steps.push_back({ g_x, g_y, false });
    }
    Step s{ g_x, g_y, left };
    if (!g_steps.empty()) {
        s = g_steps.front();
        g_steps.erase(g_steps.begin());
    }
    const int16_t x = static_cast<int16_t>(s.x);
    const int16_t y = static_cast<int16_t>(s.y);
    const int16_t dx = static_cast<int16_t>(x - g_prev[kMouseX]);
    const int16_t dy = static_cast<int16_t>(g_prev[kMouseY] - y);
    for (int32_t i = 0; i < Device::kMouseInputCount; ++i) {
        int16_t v = 0;
        if (i == kMouseX) v = x;
        if (i == kMouseY) v = y;
        if (i == kMouseDx) v = dx;
        if (i == kMouseDy) v = dy;
        if (i == kMouseLeft) v = s.left ? Device::kFullScale : 0;
        if (i == kMouseWheel) v = wheel;
        SetInput(dev._mouse[i], v, g_prev[i]);
    }
}

bool HasPointer() {
    return g_active;
}

bool PlaceToolTip(int32_t point, const UI::DialogInstance* dialog, int32_t width, int32_t height, int32_t* rect) {
    if (point != UI::UserInterface::kExtPlaceLayout && point != UI::UserInterface::kExtPlaceUpperLeft) return false;
    if (!Ext().gamepad || !g_active || !g_snapped || !g_frame.on || dialog == nullptr) return false;
    const UI::UserInterface* ui = dialog->_ui;
    if (ui == nullptr || ui != g_frame.ui || dialog != ui->_toolTipDialog) return false;
    // SetUpperLeft runs every frame with the pointer's place: retail's clamp, and no move of the laid-out tooltip.
    if (point == UI::UserInterface::kExtPlaceUpperLeft) return true;
    int32_t w = 0;
    int32_t h = 0;
    PhoneMenu::ToolTipSize(dialog, w, h);
    Rect screen;
    screen.right = width;
    screen.bottom = height;
    const Point at = PlaceLabel(g_frame.rect, w, h, kLabelGap, screen);
    PhoneMenu::LayToolTipAt(dialog, at.x, at.y, width, height, rect);
    return true;
}

void Announce(const std::string& what) {
    Say(what, Now());
}

void CameraInput(float dt, float& yaw, float& panX, float& panY, float& panGain, float& heldZoom) {
    const double now = Now();
    InspectBadge::Frame(Ext().inspect_badge && g_active && !g_windows && BuildTool() == nullptr, g_x, g_y);
    if (now < g_messageUntil) {
        ShowHint(g_message);
    } else if (TouchPan::LinePinned()) {
        const std::string build = ChordLabel(g_bindings.of[ToUnderlying(Act::Press)]);
        const std::string drop = ChordLabel(g_bindings.of[ToUnderlying(Act::Back)]);
        ShowHint("Tap it again or " + build + ": build    " + drop + ": cancel");
    } else if (!g_active || Val().gamepad_hints == 0) {
        ShowHint("");
    } else {
        uint32_t place = kInWindow;
        if (!g_windows) place = BuildTool() != nullptr ? kInHand : kOnMap;
        const std::string lead = LeadLine(g_bindings, g_pad.down, place);
        ShowHint(lead.empty() ? HintLine(g_bindings, place, g_toolbar) : lead);
    }
    if (!TouchPan::LinePinned() && (!g_active || g_windows)) return;
    float x = 0.0f;
    float y = 0.0f;
    Stick(g_pad.leftX, g_pad.leftY, x, y);
    const float rate = static_cast<float>(Val().gamepad_camera_speed) * 0.01f;
    const float speed = std::sqrt(x * x + y * y);
    if (speed > 0.0f && panX == 0.0f && panY == 0.0f) {
        panX = x / speed;
        panY = y / speed;
        panGain = speed * rate;
    }
    Stick(g_pad.rightX, g_pad.rightY, x, y);
    x += static_cast<float>(Axis(g_down, Act::ViewLeft, Act::ViewRight));
    if (Val().gamepad_invert_y != 0) y = -y;
    yaw += x * rate * dt * TouchMode::kRotateDegPerSecond;
    heldZoom -= y * rate * dt * TouchMode::kZoomStepsPerSecond;
    heldZoom += g_zoomSteps;
    g_zoomSteps = 0.0f;
}

}  // namespace Gamepad
}  // namespace Ext
