// ============================================================================
// src/ext/touch_pan/touch_pan.cpp -- NOT RETAIL. ext.touch_pan (touch_pan.h has the contract)
// ============================================================================

#include "ext/touch_pan/touch_pan.h"
#include "ext/touch_pan/touch_pan_math.h"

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
#include "Player/EditTool.h"
#include "Player/PathTool.h"
#include "Player/Tool.h"

#include <chrono>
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

Finger g_finger;
TouchPointer::LatchQueue g_queue;
int16_t g_prev[::Input::Device::kMouseInputCount] = {};
bool g_sinkOn = false;
bool g_owns = false;      // a finger is the last pointer device
float g_dragX = 0.0f;     // not yet given to the camera, shares of the short edge
float g_dragY = 0.0f;
int32_t g_pans = 0;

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

// No build tool: retail's own selection tool, the path display, or none yet (the manager puts the
// selection tool in at its next update).
bool PickingTool() {
    const PlayerToolManager* manager = GameUpdateLoop::_singleton->m_toolManager;
    const Tool* tool = manager != nullptr ? manager->currentTool.Get() : nullptr;
    if (tool == nullptr) return true;
    return tool->IsA(EditTool::TypeId()) || tool->IsA(PathTool::TypeId());
}

// A finger down at engine pixel (x, y) is the map's: a game runs, no build tool is chosen, no modal dialog
// is open and no dialog is under it.
bool OnMap(float x, float y) {
    const GameUpdateLoop* game = GameUpdateLoop::_singleton;
    if (game == nullptr || game->m_userInterface == nullptr || game->m_playerController == nullptr) return false;
    if (!PickingTool()) return false;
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
        if (!g_finger.IsDown()) r = g_finger.Down(e.finger, e.x, e.y, OnMap(e.x, e.y));
        break;
    case Phase::Move:
        r = g_finger.Move(e.finger, e.x, e.y, ShortEdge());
        break;
    case Phase::Up:
    case Phase::Cancel:
        r = g_finger.Up(e.finger, e.x, e.y, e.phase == Phase::Cancel);
        break;
    default:
        break;
    }
    switch (r.act) {
    case Act::Press:
    case Act::Drag:
        Queue(r.x, r.y, true);
        break;
    case Act::Release:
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
        SetInput(dev._mouse[i], v, g_prev[i]);
    }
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
