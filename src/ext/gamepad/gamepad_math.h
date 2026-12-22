#pragma once
// ============================================================================
// src/ext/gamepad/gamepad_math.h -- ext.gamepad's arithmetic (pure, unit-tested)
// ============================================================================
// NOT RETAIL. Which control the D-pad goes to next, how a held direction repeats and how far a stick counts.
// Rectangles are layout units {left, top, right, bottom}.

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace Ext {
namespace Gamepad {

enum class Dir : int32_t { None, Up, Down, Left, Right };

struct Rect {
    int32_t left = 0;
    int32_t top = 0;
    int32_t right = 0;
    int32_t bottom = 0;

    int32_t CentreX() const { return left + (right - left) / 2; }
    int32_t CentreY() const { return top + (bottom - top) / 2; }
    bool Contains(int32_t x, int32_t y) const { return x >= left && x < right && y >= top && y < bottom; }
};

inline Rect Intersect(const Rect& a, const Rect& b) {
    Rect r;
    r.left = a.left > b.left ? a.left : b.left;
    r.top = a.top > b.top ? a.top : b.top;
    r.right = a.right < b.right ? a.right : b.right;
    r.bottom = a.bottom < b.bottom ? a.bottom : b.bottom;
    return r;
}

// One control the pointer can be put on.
struct Spot {
    Rect rect;
    int32_t list = -1;     // the scrolling list it is in, -1 = none
    bool visible = true;   // its centre is inside that list's window (always, outside a list)
};

// A direction's cost from `from` to `to`; negative = not in that direction. The way ahead counts once, the way
// aside three times, and nothing aside while the two overlap across the direction (the same row or column).
inline int64_t Cost(const Rect& from, const Rect& to, Dir dir) {
    const bool vertical = dir == Dir::Up || dir == Dir::Down;
    const int32_t c0 = vertical ? from.CentreY() : from.CentreX();
    const int32_t c1 = vertical ? to.CentreY() : to.CentreX();
    const int32_t ahead = (dir == Dir::Down || dir == Dir::Right) ? c1 - c0 : c0 - c1;
    // The next one must lie past this one's middle by a little: two on one line are not above each other.
    const int32_t half = (vertical ? from.bottom - from.top : from.right - from.left) / 4;
    if (ahead <= half || ahead <= 0) return -1;
    const int32_t a0 = vertical ? from.left : from.top;
    const int32_t a1 = vertical ? from.right : from.bottom;
    const int32_t b0 = vertical ? to.left : to.top;
    const int32_t b1 = vertical ? to.right : to.bottom;
    int32_t gap = 0;
    if (b0 >= a1) gap = b0 - a1 + 1;
    if (a0 >= b1) gap = a0 - b1 + 1;
    // Sideways stays near its row: from a check box, right is not the wide box six rows down.
    if (!vertical && gap > ahead) return -1;
    const int32_t m0 = vertical ? from.CentreX() : from.CentreY();
    const int32_t m1 = vertical ? to.CentreX() : to.CentreY();
    const int64_t off = m1 > m0 ? m1 - m0 : m0 - m1;
    // The middles' distance only settles ties between two that overlap.
    return static_cast<int64_t>(ahead) * 8 + static_cast<int64_t>(gap) * 24 + off;
}

// The spot the D-pad goes to from spots[current], or -1. Inside a scrolling list its own spots come first, the
// ones scrolled out of sight included; anywhere else only what can be seen counts.
inline int32_t Next(const std::vector<Spot>& spots, int32_t current, Dir dir) {
    if (dir == Dir::None || current < 0 || current >= static_cast<int32_t>(spots.size())) return -1;
    const Spot& from = spots[static_cast<size_t>(current)];
    for (int32_t pass = from.list >= 0 ? 0 : 1; pass < 2; ++pass) {
        int32_t best = -1;
        int64_t bestCost = 0;
        for (size_t i = 0; i < spots.size(); ++i) {
            const Spot& to = spots[i];
            if (static_cast<int32_t>(i) == current) continue;
            if (pass == 0 ? to.list != from.list : !to.visible) continue;
            const int64_t cost = Cost(from.rect, to.rect, dir);
            if (cost < 0 || (best >= 0 && cost >= bestCost)) continue;
            best = static_cast<int32_t>(i);
            bestCost = cost;
        }
        if (best >= 0) return best;
    }
    return -1;
}

// The visible spot whose centre is nearest to (x, y), or -1.
inline int32_t Nearest(const std::vector<Spot>& spots, int32_t x, int32_t y) {
    int32_t best = -1;
    int64_t bestD = 0;
    for (size_t i = 0; i < spots.size(); ++i) {
        if (!spots[i].visible) continue;
        const int64_t dx = spots[i].rect.CentreX() - x;
        const int64_t dy = spots[i].rect.CentreY() - y;
        const int64_t d = dx * dx + dy * dy;
        if (best >= 0 && d >= bestD) continue;
        best = static_cast<int32_t>(i);
        bestD = d;
    }
    return best;
}

// The first spot to stand on when a window opens: the topmost visible one, the leftmost of its row.
inline int32_t First(const std::vector<Spot>& spots) {
    int32_t best = -1;
    for (size_t i = 0; i < spots.size(); ++i) {
        if (!spots[i].visible) continue;
        const Rect& r = spots[i].rect;
        if (best >= 0) {
            const Rect& b = spots[static_cast<size_t>(best)].rect;
            const bool sameRow = r.CentreY() >= b.top && r.CentreY() < b.bottom;
            if (sameRow ? r.left >= b.left : r.CentreY() >= b.CentreY()) continue;
        }
        best = static_cast<int32_t>(i);
    }
    return best;
}

// Which of the open windows the player has just opened: the D-pad goes into such a one by itself. A window is known
// by its address, compared, never read. The first call after Clear settles everything it is given (the windows a
// loaded town comes with), and a window that comes without a click (the game's own notices) is settled at once.
class PanelWatch {
public:
    void Clear() {
        _known.clear();
        _started = false;
    }

    void Seen(const std::vector<const void*>& open, bool clicked) {
        std::vector<Known> now;
        now.reserve(open.size());
        for (const void* window : open) {
            const Known* old = Find(window);
            now.push_back(old != nullptr ? *old : Known{ window, _started && clicked });
        }
        _known.swap(now);
        _started = true;
    }

    bool Fresh(const void* window) const {
        const Known* k = Find(window);
        return k != nullptr && k->fresh;
    }

    void SettleAll() {
        for (Known& k : _known) k.fresh = false;
    }

private:
    struct Known {
        const void* window;
        bool fresh;
    };

    const Known* Find(const void* window) const {
        for (const Known& k : _known) {
            if (k.window == window) return &k;
        }
        return nullptr;
    }

    std::vector<Known> _known;
    bool _started = false;
};

// How far a list moves (+ = its content goes up) to show `row` whole inside `window`, with a margin.
inline int32_t ScrollToShow(const Rect& row, const Rect& window, int32_t margin) {
    if (row.top - margin < window.top) return row.top - margin - window.top;
    if (row.bottom + margin > window.bottom) return row.bottom + margin - window.bottom;
    return 0;
}

struct Point {
    int32_t x = 0;
    int32_t y = 0;
};

// The upper-left of a `w` x `h` label for `control`, kept on `screen` and off the control: centred above it, else
// below, else to its right, else to its left. A label with room on no side goes to the top of the screen.
inline Point PlaceLabel(const Rect& control, int32_t w, int32_t h, int32_t gap, const Rect& screen) {
    const auto keep = [](int32_t v, int32_t size, int32_t lo, int32_t hi) {
        if (v + size > hi) v = hi - size;
        return v < lo ? lo : v;
    };
    Point p;
    p.x = keep(control.CentreX() - w / 2, w, screen.left, screen.right);
    p.y = control.top - gap - h;
    if (p.y >= screen.top) return p;
    p.y = control.bottom + gap;
    if (p.y + h <= screen.bottom) return p;
    p.y = keep(control.CentreY() - h / 2, h, screen.top, screen.bottom);
    if (control.right + gap + w <= screen.right) {
        p.x = control.right + gap;
        return p;
    }
    if (control.left - gap - w >= screen.left) {
        p.x = control.left - gap - w;
        return p;
    }
    p.y = screen.top;
    return p;
}

// The cursor shows while the pad moves it and for kCursorStays seconds after.
constexpr double kCursorStays = 2.0;

class CursorTimer {
public:
    void Show(double now) { _until = now + kCursorStays; }
    void Hide() { _until = 0.0; }
    bool Shown(double now) const { return now < _until; }

private:
    double _until = 0.0;
};

// A held direction: once at the press, again after kRepeatDelay, then every kRepeatEvery seconds.
constexpr float kRepeatDelay = 0.40f;
constexpr float kRepeatEvery = 0.14f;

class Repeat {
public:
    // `pressed`: went down since the last step (also when let go again), `held`: down now.
    Dir Step(Dir pressed, Dir held, float dt) {
        if (pressed != Dir::None) {
            _dir = held == pressed ? held : Dir::None;
            _wait = kRepeatDelay;
            return pressed;
        }
        if (held == Dir::None || held != _dir) {
            _dir = Dir::None;
            return Dir::None;
        }
        _wait -= dt;
        if (_wait > 0.0f) return Dir::None;
        _wait = kRepeatEvery;
        return held;
    }

private:
    Dir _dir = Dir::None;
    float _wait = 0.0f;
};

// A stick: nothing inside the dead zone, then the square of the rest (fine near the middle), the direction kept.
constexpr float kStickDead = 0.22f;

inline void Stick(float x, float y, float& outX, float& outY) {
    const float r = std::sqrt(x * x + y * y);
    outX = 0.0f;
    outY = 0.0f;
    if (r <= kStickDead) return;
    float t = (r - kStickDead) / (1.0f - kStickDead);
    if (t > 1.0f) t = 1.0f;
    outX = x / r * t * t;
    outY = y / r * t * t;
}

}  // namespace Gamepad
}  // namespace Ext
