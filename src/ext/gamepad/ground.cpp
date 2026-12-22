// ============================================================================
// src/ext/gamepad/ground.cpp -- NOT RETAIL. ground.h has the contract
// ============================================================================

#include "ext/gamepad/ground.h"

#include "Entity/ComponentEntity.h"
#include "Game/GameUpdateLoop.h"
#include "Game/Map.h"
#include "Game/PlayerController.h"
#include "Game/WorldGeometry.h"
#include "Player/exe_bodies.h"   // PlayerRay_GetMouseRay_1005a0: the tools' own cursor ray
#include "input/Device.h"
#include "input/Input.h"
#include "system/EnumFlags.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace Ext {
namespace Gamepad {

bool GroundAt(float x, float y, Math::Vector3* hit) {
    GameUpdateLoop* game = GameUpdateLoop::_singleton;
    Input::Device* dev = Input::Device::_singleton;
    if (game == nullptr || dev == nullptr || Input::Configuration::_singleton == nullptr) return false;
    if (game->m_worldGeometry == nullptr || game->m_playerController == nullptr) return false;
    // The ray starts at the cursor: it is put at the point for the call.
    Input::Device::State& mouseX = dev->_mouse[ToUnderlying(Input::Device::MouseInput::X)];
    Input::Device::State& mouseY = dev->_mouse[ToUnderlying(Input::Device::MouseInput::Y)];
    const int16_t keepX = mouseX.value;
    const int16_t keepY = mouseY.value;
    mouseX.value = static_cast<int16_t>(x);
    mouseY.value = static_cast<int16_t>(y);
    float origin[3] = { 0.0f, 0.0f, 0.0f };
    float dir[3] = { 0.0f, 0.0f, 0.0f };
    const bool ray = PlayerRay_GetMouseRay_1005a0(nullptr, origin, dir) != 0;
    mouseX.value = keepX;
    mouseY.value = keepY;
    if (!ray) return false;
    float reach[2] = { 400.0f, 0.0f };
    float at[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
    float distance = 400.0f;
    if (game->m_worldGeometry->TerrainMarch(origin, dir, reach, at, &distance) == 0) return false;
    *hit = Math::Vector3(at[0], at[1], at[2]);
    return true;
}

bool ScreenOf(const Math::Vector3& point, float* x, float* y) {
    GameUpdateLoop* game = GameUpdateLoop::_singleton;
    if (game == nullptr || game->m_playerController == nullptr) return false;
    float screen[2] = { 0.0f, 0.0f };
    if (game->m_playerController->WorldToScreen(&point, screen) == 0) return false;
    *x = screen[0];
    *y = screen[1];
    return true;
}

Math::Vector3 TileBeside(const Math::Vector3& from, int32_t right, int32_t up) {
    GameUpdateLoop* game = GameUpdateLoop::_singleton;
    constexpr float kOffMiddle = 0.25f;
    const float turn = std::round(game->m_playerController->yaw / 90.0f) * 90.0f * 0.01745329252f;
    const float c = std::round(std::cos(turn));
    const float s = std::round(std::sin(turn));
    const float r = static_cast<float>(right);
    const float u = static_cast<float>(up);
    const float half = static_cast<float>(game->m_game->size / 2);
    const float x = std::floor(from.x) + kOffMiddle + c * r - s * u;
    const float y = std::floor(from.y) + kOffMiddle + s * r + c * u;
    float point[3] = { std::clamp(x, -half, half - 1.0f), std::clamp(y, -half, half - 1.0f), from.z };
    point[2] = game->m_worldGeometry->HeightUnderPoint(point, nullptr);
    return Math::Vector3(point[0], point[1], point[2]);
}

}  // namespace Gamepad
}  // namespace Ext
