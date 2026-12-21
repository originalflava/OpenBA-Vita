#pragma once
// ============================================================================
// src/ext/touch_pan/touch_pan_math.h -- ext.touch_pan's one finger (pure, unit-tested)
// ============================================================================
// NOT RETAIL. The finger that touched first is followed, the others are ignored. On the map it is a pan
// once it has moved past the slop, and a tap when it lifts before that. With a building in hand (its ghost
// under the cursor) it moves the ghost, and only a tap on the ghost clicks. Anywhere else it is the mouse's
// left button. Coordinates are client engine pixels (the cursor's unit).

#include <cstdint>

namespace Ext {
namespace TouchPan {

// How far a finger on the map moves from its first point before it pans, as a share of the screen's short
// edge (12 px on the Vita's 544): under it the lift is a tap.
constexpr float kPanSlopFraction = 0.022f;

// The least distance from the ghost's cursor that still counts as on it, as a share of the short edge
// (44 px on the Vita's 544, about 5 mm: a fingertip).
constexpr float kGhostReachFraction = 0.08f;

// What a finger came down on.
enum class Under : int32_t {
    Button,   // a dialog, or a tool that takes the held button (roads, areas): the left button
    Map,      // the map, nothing in hand
    Ghost,    // the map, a building in hand
};

// A finger at x, y is on the ghost: within the building's own half diagonal on the screen, or a fingertip.
inline bool OnGhost(float x, float y, float ghostX, float ghostY, float halfDiagonal, float shortEdge) {
    float reach = kGhostReachFraction * shortEdge;
    if (halfDiagonal > reach) reach = halfDiagonal;
    const float dx = x - ghostX;
    const float dy = y - ghostY;
    return dx * dx + dy * dy <= reach * reach;
}

enum class Act : int32_t {
    None,
    Press,      // the left button goes down at x, y
    Drag,       // still down, moved to x, y
    Release,    // up at x, y
    Tap,        // a click at x, y (where the finger came down)
    PanStart,   // the slop was passed
    Pan,        // the map follows by dragX, dragY
    PanEnd,
    Aim,        // the cursor (and the ghost under it) goes to x, y, no button
};

struct Result {
    Act act = Act::None;
    float x = 0.0f;
    float y = 0.0f;
    float dragX = 0.0f;   // shares of the short edge, + right
    float dragY = 0.0f;   // + down
};

class Finger {
public:
    bool IsDown() const { return _role != Role::Up; }
    void Drop() { _role = Role::Up; }

    // `Under::Ghost`: (ghostX, ghostY) is the cursor the ghost stands under, `onGhost` whether the finger is on it.
    Result Down(uint64_t id, float x, float y, Under under, bool onGhost = false, float ghostX = 0.0f,
                float ghostY = 0.0f) {
        Result r;
        if (IsDown()) return r;
        _id = id;
        _downX = _x = x;
        _downY = _y = y;
        _onGhost = onGhost;
        // On the ghost: it keeps its place under the finger. Beside it: it comes to the finger.
        _offsetX = onGhost ? ghostX - x : 0.0f;
        _offsetY = onGhost ? ghostY - y : 0.0f;
        _role = Role::Button;
        if (under == Under::Map) _role = Role::Map;
        if (under == Under::Ghost) _role = Role::Ghost;
        if (_role == Role::Button) r = At(Act::Press, x, y);
        return r;
    }

    Result Move(uint64_t id, float x, float y, float shortEdge) {
        Result r;
        if (!IsDown() || id != _id) return r;
        if (_role == Role::Button) {
            r = At(Act::Drag, x, y);
        } else if (_role == Role::Aim) {
            r = At(Act::Aim, x + _offsetX, y + _offsetY);
        } else if (_role == Role::Map || _role == Role::Ghost) {
            const float dx = x - _downX;
            const float dy = y - _downY;
            const float slop = kPanSlopFraction * shortEdge;
            // The slop itself is not panned: the map starts from the finger's place now, with no jump.
            if (dx * dx + dy * dy > slop * slop) {
                const bool pan = _role == Role::Map;
                _role = pan ? Role::Pan : Role::Aim;
                r = pan ? At(Act::PanStart, x, y) : At(Act::Aim, x + _offsetX, y + _offsetY);
            }
        } else {
            r = At(Act::Pan, x, y);
            r.dragX = (x - _x) / shortEdge;
            r.dragY = (y - _y) / shortEdge;
        }
        _x = x;
        _y = y;
        return r;
    }

    // `cancelled`: the system took the touch away; a held button is let go, a tap is not made.
    Result Up(uint64_t id, float x, float y, bool cancelled) {
        Result r;
        if (!IsDown() || id != _id) return r;
        const Role role = _role;
        _role = Role::Up;
        if (role == Role::Button) return At(Act::Release, x, y);
        if (role == Role::Pan) return At(Act::PanEnd, x, y);
        if (role == Role::Aim || cancelled) return r;
        if (role == Role::Ghost && !_onGhost) return At(Act::Aim, _downX, _downY);
        return At(Act::Tap, _downX + _offsetX, _downY + _offsetY);
    }

private:
    enum class Role : int32_t { Up, Button, Map, Pan, Ghost, Aim };

    static Result At(Act act, float x, float y) {
        Result r;
        r.act = act;
        r.x = x;
        r.y = y;
        return r;
    }

    Role _role = Role::Up;
    uint64_t _id = 0;
    bool _onGhost = false;
    float _offsetX = 0.0f;   // from the finger to the ghost's cursor
    float _offsetY = 0.0f;
    float _downX = 0.0f;
    float _downY = 0.0f;
    float _x = 0.0f;
    float _y = 0.0f;
};

}  // namespace TouchPan
}  // namespace Ext
