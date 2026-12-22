// ============================================================================
// src/ext/touch_pan/touch_pan.cpp -- NOT RETAIL. ext.touch_pan (touch_pan.h has the contract)
// ============================================================================

#include "ext/touch_pan/touch_pan.h"
#include "ext/touch_pan/touch_pan_math.h"

#include "ext/gamepad/ground.h"
#include "ext/registry.h"
#include "ext/touch_mode/touch_math.h"               // FingerDragToWorld
#include "ext/touch_pointer/touch_pointer_math.h"    // LatchQueue, PointerState

#include "platform_touch.h"

#include "input/Device.h"
#include "ui/DialogInstance.h"
#include "ui/Element.h"
#include "ui/UserInterface.h"
#include "video/Device.h"
#include "Game/GameUpdateLoop.h"
#include "Game/PlayerController.h"
#include "Game/PlayerToolManager.h"
#include "Entity/ComponentEntity.h"   // the tools' InternalPtr<ComponentEntity>
#include "Player/DragTool.h"
#include "Player/EditTool.h"
#include "math/Math.h"
#include "Player/PathTool.h"
#include "Player/PlacementTool.h"
#include "Player/Tool.h"

#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>

namespace Ext {
namespace TouchPan {

namespace {

constexpr int32_t kMouseX = ToUnderlying(::Input::Device::MouseInput::X);
constexpr int32_t kMouseY = ToUnderlying(::Input::Device::MouseInput::Y);
constexpr int32_t kMouseDx = ToUnderlying(::Input::Device::MouseInput::DeltaX);
constexpr int32_t kMouseDy = ToUnderlying(::Input::Device::MouseInput::DeltaY);
constexpr int32_t kMouseLeft = ToUnderlying(::Input::Device::MouseInput::Left);
constexpr int32_t kMouseRight = ToUnderlying(::Input::Device::MouseInput::Right);

Finger g_finger;
TouchPointer::LatchQueue g_queue;
int16_t g_prev[::Input::Device::kMouseInputCount] = {};
bool g_sinkOn = false;
bool g_owns = false;      // a finger is the last pointer device
float g_dragX = 0.0f;     // not yet given to the camera, shares of the short edge
float g_dragY = 0.0f;
int32_t g_pans = 0;
LiftPoint g_lift;

// The pinned line (touch_pan_math.h Pin): the button stays down for the tool while it is on. Its two ends are places
// on the ground, so a camera that moves does not change the line.
Pin g_pin;
Math::Vector3 g_pinStart(0.0f, 0.0f, 0.0f);
Math::Vector3 g_pinEnd(0.0f, 0.0f, 0.0f);
int32_t g_pinIdle = 0;                   // polls the tool has had no line of its own
constexpr int32_t kPinIdlePolls = 10;    // more: there was no ground under it, or the tool is gone

double Now() {
    using Clock = std::chrono::steady_clock;
    static const Clock::time_point start = Clock::now();
    return std::chrono::duration<double>(Clock::now() - start).count();
}

float ShortEdge() {
    const Video::Device* dev = Video::Device::_singleton;
    if (dev == nullptr) return 1.0f;
    const int32_t s = dev->backBufferWidth < dev->backBufferHeight ? dev->backBufferWidth : dev->backBufferHeight;
    return s > 0 ? static_cast<float>(s) : 1.0f;
}

Tool* CurrentTool() {
    const PlayerToolManager* manager = GameUpdateLoop::_singleton->m_toolManager;
    return manager != nullptr ? manager->currentTool.Get() : nullptr;
}

// What the current tool makes of a finger on the map. No build tool is retail's own selection tool, the path
// display, or none yet (the manager puts the selection tool in at its next update); the single-building tool
// has a ghost; every other tool draws a line or an area with the button held.
Under ToolUnder() {
    const Tool* tool = CurrentTool();
    if (tool == nullptr || tool->IsA(EditTool::TypeId()) || tool->IsA(PathTool::TypeId())) return Under::Map;
    if (tool->IsA(PlacementTool::TypeId())) return Under::Ghost;
    return Val().touch_pan_confirm != 0 && tool->IsDerivedFrom(DragTool::TypeId()) ? Under::Line : Under::Button;
}

const DragTool* CurrentLine() {
    const Tool* tool = CurrentTool();
    return tool != nullptr && tool->IsDerivedFrom(DragTool::TypeId()) ? static_cast<const DragTool*>(tool) : nullptr;
}

// A finger down at engine pixel (x, y) is on the map: a game runs, no modal dialog is open and no dialog is
// under it.
bool OnMap(float x, float y) {
    const GameUpdateLoop* game = GameUpdateLoop::_singleton;
    if (game == nullptr || game->m_userInterface == nullptr || game->m_playerController == nullptr) return false;
    const UI::UserInterface* ui = game->m_userInterface;
    for (auto* node = ui->_dialogs._tail; node != nullptr; node = node->prev) {
        const UI::DialogInstance* open = node->element;
        if (open != nullptr && (open->_flags & UI::kDialogFlagModal) != 0) return false;
    }
    const int32_t lx = static_cast<int32_t>(x * ui->_uiScale);
    const int32_t ly = static_cast<int32_t>(y * ui->_uiScale);
    const Object::InternalPtr<UI::DialogInstance> hit = ui->GetFirstContainedDialog(lx, ly);
    if (hit.Get() == nullptr) return true;
    const UI::Element* root = hit.Get()->_root.Get();
    return root != nullptr && !root->IsVisible();
}

// Half the diagonal of the building in hand on the screen, in engine pixels (its flat footprint, a tile = one
// world unit); -1 when the cursor has no ghost: it is over a dialog or off the map.
float GhostHalfDiagonal(float cursorX, float cursorY) {
    Tool* tool = CurrentTool();
    if (tool == nullptr || !tool->IsA(PlacementTool::TypeId()) || !OnMap(cursorX, cursorY)) return -1.0f;
    int startCol = 0;
    int startRow = 0;
    int endCol = 0;
    int endRow = 0;
    Math::Vector3 centre(0.0f, 0.0f, 0.0f);
    float yaw[2] = {0.0f, 0.0f};
    if (static_cast<PlacementTool*>(tool)->GetPlacement(&startCol, &startRow, &endCol, &endRow, &centre, yaw) == 0)
        return -1.0f;
    const float w = static_cast<float>(endCol - startCol + 1);
    const float h = static_cast<float>(endRow - startRow + 1);
    // The world a drag over the short edge crosses at this distance (the map drag's own rule).
    float edgeX = 0.0f;
    float edgeY = 0.0f;
    TouchMode::FingerDragToWorld(1.0f, 0.0f, 0.0f, GameUpdateLoop::_singleton->m_playerController->distance, edgeX,
                                 edgeY);
    const float worldPerEdge = std::sqrt(edgeX * edgeX + edgeY * edgeY);
    if (worldPerEdge <= 0.0f) return 0.0f;
    return 0.5f * std::sqrt(w * w + h * h) / worldPerEdge * ShortEdge();
}

TouchPointer::PointerState StateAt(float x, float y, bool left, bool right) {
    TouchPointer::PointerState s;
    s.x = x;
    s.y = y;
    s.left = left;
    s.right = right;
    return s;
}

// The tool's own cancel is the right button; without a line of its own it would put the tool down.
void GiveUpPin() {
    if (!g_pin.on) return;
    g_pin.on = false;
    const DragTool* line = CurrentLine();
    if (line != nullptr && line->dragState != DragState::Idle)
        g_queue.Append(StateAt(g_pin.endX, g_pin.endY, true, true));
    g_queue.Append(StateAt(g_pin.endX, g_pin.endY, false, false));
}

// Letting the button go builds the line; one tile alone wants a second click (DragTool::OnKey).
void BuildPin() {
    if (!g_pin.on) return;
    g_pin.on = false;
    const DragTool* line = CurrentLine();
    const bool oneTile = line != nullptr && line->startCell == line->endCell;
    g_queue.Append(StateAt(g_pin.endX, g_pin.endY, false, false));
    if (!oneTile) return;
    g_queue.Append(StateAt(g_pin.endX, g_pin.endY, true, false));
    g_queue.Append(StateAt(g_pin.endX, g_pin.endY, false, false));
}

void StartLine(float x, float y) {
    g_pin.startX = x;
    g_pin.startY = y;
    g_queue.Append(StateAt(x, y, false, false), true);
    g_queue.Append(StateAt(x, y, true, false));
}

void HoldPin(float x, float y) {
    g_pin.on = true;
    g_pin.endX = x;
    g_pin.endY = y;
    g_pinIdle = 0;
    if (!Gamepad::GroundAt(g_pin.startX, g_pin.startY, &g_pinStart)) g_pin.on = false;
    if (!Gamepad::GroundAt(x, y, &g_pinEnd)) g_pin.on = false;
    // No ground under an end: the button goes up, and the tool says so itself.
    g_queue.Push(StateAt(x, y, g_pin.on, false));
}

// Once a poll: the cursor stays on the line's end while the camera moves.
void KeepPin() {
    if (!g_pin.on || g_finger.IsDown() || !g_queue.Empty()) return;
    const DragTool* line = CurrentLine();
    g_pinIdle = line != nullptr && line->dragState != DragState::Idle ? 0 : g_pinIdle + 1;
    if (g_pinIdle > kPinIdlePolls) {
        GiveUpPin();
        return;
    }
    Gamepad::ScreenOf(g_pinStart, &g_pin.startX, &g_pin.startY);
    if (Gamepad::ScreenOf(g_pinEnd, &g_pin.endX, &g_pin.endY)) g_queue.Push(StateAt(g_pin.endX, g_pin.endY, true, false));
}

Result FingerDown(const Platform::Touch::Event& e) {
    const Under under = OnMap(e.x, e.y) ? ToolUnder() : Under::Button;
    if (g_pin.on && under == Under::Line) return g_finger.DownOnPin(e.finger, e.x, e.y, g_pin, ShortEdge());
    GiveUpPin();   // a window or another tool has the finger now
    if (under != Under::Ghost) return g_finger.Down(e.finger, e.x, e.y, under);
    float gx = 0.0f;
    float gy = 0.0f;
    if (const ::Input::Device* dev = ::Input::Device::_singleton) {
        gx = static_cast<float>(dev->_mouse[kMouseX].value);
        gy = static_cast<float>(dev->_mouse[kMouseY].value);
    }
    const float half = GhostHalfDiagonal(gx, gy);
    const bool on = half >= 0.0f && OnGhost(e.x, e.y, gx, gy, half, ShortEdge());
    return g_finger.Down(e.finger, e.x, e.y, under, on, gx, gy);
}

void Queue(float x, float y, bool left) {
    TouchPointer::PointerState s;
    s.x = x;
    s.y = y;
    s.left = left;
    g_queue.Push(s);
}

void OnFinger(const Platform::Touch::Event& e) {
    using Platform::Touch::Phase;
    if (e.phase == Phase::MouseActivity) {
        if (!g_finger.IsDown() && g_queue.Empty()) g_owns = false;
        return;
    }
    Result r;
    switch (e.phase) {
    case Phase::Down:
        if (!g_owns) {
            // The pointer taken over where it is, buttons up.
            TouchPointer::PointerState s;
            if (const ::Input::Device* dev = ::Input::Device::_singleton) {
                s.x = static_cast<float>(dev->_mouse[kMouseX].value);
                s.y = static_cast<float>(dev->_mouse[kMouseY].value);
            }
            g_queue.Reset(s);
            g_owns = true;
        }
        if (!g_finger.IsDown()) {
            r = FingerDown(e);
            g_lift.Clear();
            g_lift.Add(Now(), e.x, e.y);
        }
        break;
    case Phase::Move:
        r = g_finger.Move(e.finger, e.x, e.y, ShortEdge());
        if (g_finger.Is(e.finger)) g_lift.Add(Now(), e.x, e.y);
        break;
    case Phase::Up:
    case Phase::Cancel: {
        float x = e.x;
        float y = e.y;
        if (g_finger.Is(e.finger)) g_lift.At(Now(), ShortEdge(), x, y);
        r = g_finger.Up(e.finger, x, y, e.phase == Phase::Cancel);
        break;
    }
    default:
        break;
    }
    switch (r.act) {
    case Act::Restart:
        GiveUpPin();
        StartLine(r.x, r.y);
        if (!g_finger.IsDown()) HoldPin(r.x, r.y);
        break;
    case Act::Hold:
        HoldPin(r.x, r.y);
        break;
    case Act::Commit:
        BuildPin();
        break;
    case Act::Press:
        g_pin.startX = r.x;
        g_pin.startY = r.y;
        Queue(r.x, r.y, true);
        break;
    case Act::Drag:
        Queue(r.x, r.y, true);
        break;
    case Act::Release:
    case Act::Aim:
        Queue(r.x, r.y, false);
        break;
    case Act::Tap:
        // Three polls: the cursor there first, so the interface knows the pointer is on the map, then the click.
        // Appended, so a release still waiting keeps its own place.
        {
            TouchPointer::PointerState hover;
            hover.x = r.x;
            hover.y = r.y;
            g_queue.Append(hover);
        }
        Queue(r.x, r.y, true);
        Queue(r.x, r.y, false);
        break;
    case Act::PanStart:
        ++g_pans;
        if (g_pans == 1) std::fprintf(stderr, "[TouchPan] the first pan starts at %.1f s\n", Now());
        break;
    case Act::Pan:
        g_dragX += r.dragX;
        g_dragY += r.dragY;
        break;
    case Act::PanEnd:
    case Act::None:
        break;
    }
}

void SetInput(::Input::Device::State& st, int16_t value, int16_t& prev) {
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

}  // namespace

void LetGo() {
    if (!g_sinkOn) return;
    g_sinkOn = false;
    Platform::Touch::SetSink(nullptr);
    g_finger.Drop();
    g_pin.on = false;
    g_queue.Reset(TouchPointer::PointerState());
    g_owns = false;
    g_dragX = 0.0f;
    g_dragY = 0.0f;
    std::fprintf(stderr, "[TouchPan] fingers released\n");
}

void AfterUpdate(::Input::Device& dev) {
    if (!Ext().touch_pan) {
        LetGo();
        return;
    }
    if (!g_sinkOn) {
        g_sinkOn = true;
        Now();   // the log's seconds count from here
        Platform::Touch::SetSink(&OnFinger);
        std::fprintf(stderr, "[TouchPan] fingers taken: a drag on the map moves it\n");
    }
    if (!g_owns) return;
    KeepPin();
    const TouchPointer::PointerState s = g_queue.Pop();
    const int16_t x = static_cast<int16_t>(s.x);
    const int16_t y = static_cast<int16_t>(s.y);
    const int16_t dx = static_cast<int16_t>(x - g_prev[kMouseX]);
    const int16_t dy = static_cast<int16_t>(g_prev[kMouseY] - y);
    for (int32_t i = 0; i < ::Input::Device::kMouseInputCount; ++i) {
        int16_t v = 0;
        if (i == kMouseX) v = x;
        if (i == kMouseY) v = y;
        if (i == kMouseDx) v = dx;
        if (i == kMouseDy) v = dy;
        if (i == kMouseLeft) v = s.left ? ::Input::Device::kFullScale : 0;
        if (i == kMouseRight) v = s.right ? ::Input::Device::kFullScale : 0;
        SetInput(dev._mouse[i], v, g_prev[i]);
    }
}

void ReleasePointer() {
    if (g_owns && !g_pin.on && !g_finger.IsDown() && g_queue.Empty()) g_owns = false;
}

bool LinePinned() {
    return g_pin.on && !g_finger.IsDown();
}

void AnswerPin(bool build) {
    if (!LinePinned()) return;
    if (build) BuildPin();
    else GiveUpPin();
}

bool PointerIsFinger() {
    return g_owns;
}

void ToolbarMenuClosed() {
    if (!Ext().touch_pan && !Ext().gamepad) return;
    PlayerToolManager* manager = GameUpdateLoop::_singleton != nullptr ? GameUpdateLoop::_singleton->m_toolManager
                                                                       : nullptr;
    if (manager == nullptr || manager->tutorialRestricted != 0) return;
    if (ToolUnder() == Under::Map) return;
    manager->SelectTool(nullptr);
}

void CameraInput(float yaw) {
    if (g_dragX == 0.0f && g_dragY == 0.0f) return;
    PlayerController* pc = GameUpdateLoop::_singleton != nullptr ? GameUpdateLoop::_singleton->m_playerController
                                                                 : nullptr;
    if (pc != nullptr) {
        float dx = 0.0f;
        float dy = 0.0f;
        TouchMode::FingerDragToWorld(g_dragX, g_dragY, yaw, pc->distance, dx, dy);
        pc->target.x += dx;
        pc->target.y += dy;
    }
    g_dragX = 0.0f;
    g_dragY = 0.0f;
}

}  // namespace TouchPan
}  // namespace Ext
