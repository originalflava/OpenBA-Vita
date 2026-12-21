#pragma once
// ============================================================================
// src/ext/touch_pan/touch_pan_math.h -- ext.touch_pan's one finger (pure, unit-tested)
// ============================================================================
// NOT RETAIL. The finger that touched first is followed, the others are ignored. On the map it is a pan
// once it has moved past the slop, and a tap when it lifts before that; anywhere else it is the mouse's
// left button. Coordinates are client engine pixels (the cursor's unit).

#include <cstdint>

namespace Ext {
namespace TouchPan {

// How far a finger on the map moves from its first point before it pans, as a share of the screen's short
// edge (12 px on the Vita's 544): under it the lift is a tap.
constexpr float kPanSlopFraction = 0.022f;

enum class Act : int32_t {
    None,
    Press,      // the left button goes down at x, y
    Drag,       // still down, moved to x, y
    Release,    // up at x, y
    Tap,        // a click at x, y (where the finger came down)
    PanStart,   // the slop was passed
    Pan,        // the map follows by dragX, dragY
    PanEnd,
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

    Result Down(uint64_t id, float x, float y, bool onMap) {
        Result r;
        if (IsDown()) return r;
        _id = id;
        _downX = _x = x;
        _downY = _y = y;
        _role = onMap ? Role::Map : Role::Button;
        if (!onMap) r = At(Act::Press, x, y);
        return r;
    }

    Result Move(uint64_t id, float x, float y, float shortEdge) {
        Result r;
        if (!IsDown() || id != _id) return r;
        if (_role == Role::Button) {
            r = At(Act::Drag, x, y);
        } else if (_role == Role::Map) {
            const float dx = x - _downX;
            const float dy = y - _downY;
            const float slop = kPanSlopFraction * shortEdge;
            // The slop itself is not panned: the map starts from the finger's place now, with no jump.
            if (dx * dx + dy * dy > slop * slop) {
                _role = Role::Pan;
                r = At(Act::PanStart, x, y);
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
        if (!cancelled) return At(Act::Tap, _downX, _downY);
        return r;
    }

private:
    enum class Role : int32_t { Up, Button, Map, Pan };

    static Result At(Act act, float x, float y) {
        Result r;
        r.act = act;
        r.x = x;
        r.y = y;
        return r;
    }

    Role _role = Role::Up;
    uint64_t _id = 0;
    float _downX = 0.0f;
    float _downY = 0.0f;
    float _x = 0.0f;
    float _y = 0.0f;
};

}  // namespace TouchPan
}  // namespace Ext
