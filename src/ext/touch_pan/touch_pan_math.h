#pragma once
// ============================================================================
// src/ext/touch_pan/touch_pan_math.h -- ext.touch_pan's one finger (pure, unit-tested)
// ============================================================================
// NOT RETAIL. The finger that touched first is followed, the others are ignored. On the map it is a pan
// once it has moved past the slop, and a tap when it lifts before that. With a building in hand (its ghost
// under the cursor) it moves the ghost, and only a tap on the ghost clicks. With ext.touch_pan_confirm a road or an
// area stays pinned when the finger lifts, and a tap on it builds. Anywhere else the finger is the mouse's left
// button. Coordinates are client engine pixels (the cursor's unit).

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
    Line,     // the map, a tool that takes the held button, its line or area to be confirmed (ext.touch_pan_confirm)
};

// A line or area that waits for its confirmation, in engine pixels: from the first point to the last, which is
// the cursor's.
struct Pin {
    bool on = false;
    float startX = 0.0f;
    float startY = 0.0f;
    float endX = 0.0f;
    float endY = 0.0f;
};

// A finger at (x, y) is on the pinned line or area: in its box on the screen, or a fingertip beside it.
inline bool OnPin(float x, float y, const Pin& pin, float shortEdge) {
    const float reach = kGhostReachFraction * shortEdge;
    const float left = pin.startX < pin.endX ? pin.startX : pin.endX;
    const float right = pin.startX < pin.endX ? pin.endX : pin.startX;
    const float top = pin.startY < pin.endY ? pin.startY : pin.endY;
    const float bottom = pin.startY < pin.endY ? pin.endY : pin.startY;
    return x >= left - reach && x <= right + reach && y >= top - reach && y <= bottom + reach;
}

inline bool OnPinEnd(float x, float y, const Pin& pin, float shortEdge) {
    const float reach = kGhostReachFraction * shortEdge;
    const float dx = x - pin.endX;
    const float dy = y - pin.endY;
    return dx * dx + dy * dy <= reach * reach;
}

// Where a finger was just before it lifted: as it leaves the glass its middle rolls away by a few pixels, which is a
// tile or two of the map. A finger still on its way (further than a fingertip's roll) is taken where it lifts.
class LiftPoint {
public:
    static constexpr double kBefore = 0.09;            // seconds
    static constexpr float kRollFraction = 0.035f;     // of the short edge

    void Clear() { _count = 0; }
    void Add(double at, float x, float y) {
        _points[_count % kKept] = { at, x, y };
        ++_count;
    }
    void At(double lift, float shortEdge, float& x, float& y) const {
        const int32_t n = _count < kKept ? _count : kKept;
        for (int32_t i = 1; i <= n; ++i) {
            const Sample& s = _points[(_count - i) % kKept];
            if (lift - s.at < kBefore && i < n) continue;
            const float dx = s.x - x;
            const float dy = s.y - y;
            const float roll = kRollFraction * shortEdge;
            if (dx * dx + dy * dy > roll * roll) return;
            x = s.x;
            y = s.y;
            return;
        }
    }

private:
    static constexpr int32_t kKept = 32;
    struct Sample {
        double at;
        float x;
        float y;
    };
    Sample _points[kKept] = {};
    int32_t _count = 0;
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
    Restart,    // the pinned line is given up and a new one begins at x, y
    Hold,       // the line ends at x, y and is pinned: the button stays down
    Commit,     // the pinned line is built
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
        if (under == Under::Line) _role = Role::Line;
        if (_role == Role::Button || _role == Role::Line) r = At(Act::Press, x, y);
        return r;
    }

    bool Is(uint64_t id) const { return IsDown() && _id == id; }

    // A finger on the map while a line is pinned. A tap on the line builds it, a drag from its end moves that end,
    // and any other place begins a new line.
    Result DownOnPin(uint64_t id, float x, float y, const Pin& pin, float shortEdge) {
        if (IsDown()) return Result();
        Down(id, x, y, Under::Map);
        _role = Role::Pin;
        _onGhost = OnPin(x, y, pin, shortEdge);
        _onEnd = OnPinEnd(x, y, pin, shortEdge);
        _offsetX = _onEnd ? pin.endX - x : 0.0f;
        _offsetY = _onEnd ? pin.endY - y : 0.0f;
        return Result();
    }

    Result Move(uint64_t id, float x, float y, float shortEdge) {
        Result r;
        if (!IsDown() || id != _id) return r;
        if (_role == Role::Button) {
            r = At(Act::Drag, x, y);
        } else if (_role == Role::Line) {
            r = At(Act::Drag, x + _offsetX, y + _offsetY);
        } else if (_role == Role::Pin) {
            const float dx = x - _downX;
            const float dy = y - _downY;
            const float slop = kPanSlopFraction * shortEdge;
            if (dx * dx + dy * dy > slop * slop) {
                _role = Role::Line;
                r = _onEnd ? At(Act::Drag, x + _offsetX, y + _offsetY) : At(Act::Restart, _downX, _downY);
            }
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
        if (role == Role::Line) return At(Act::Hold, x + _offsetX, y + _offsetY);
        if (role == Role::Aim) return At(Act::Aim, x + _offsetX, y + _offsetY);
        if (cancelled) return r;
        if (role == Role::Pin) return At(_onGhost ? Act::Commit : Act::Restart, _downX, _downY);
        if (role == Role::Ghost && !_onGhost) return At(Act::Aim, _downX, _downY);
        return At(Act::Tap, _downX + _offsetX, _downY + _offsetY);
    }

private:
    enum class Role : int32_t { Up, Button, Map, Pan, Ghost, Aim, Line, Pin };

    static Result At(Act act, float x, float y) {
        Result r;
        r.act = act;
        r.x = x;
        r.y = y;
        return r;
    }

    Role _role = Role::Up;
    uint64_t _id = 0;
    bool _onGhost = false;   // or on the pinned line
    bool _onEnd = false;
    float _offsetX = 0.0f;   // from the finger to the ghost's cursor
    float _offsetY = 0.0f;
    float _downX = 0.0f;
    float _downY = 0.0f;
    float _x = 0.0f;
    float _y = 0.0f;
};

}  // namespace TouchPan
}  // namespace Ext
