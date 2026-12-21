// ============================================================================
// tests/unit/ext_touch_pan_test.cpp -- ext.touch_pan's row and its one finger (touch_pan_math.h)
// ============================================================================
#include "unit.h"
#include "ext/registry.h"
#include "ext/touch_pan/touch_pan_math.h"

using Ext::TouchPan::Act;
using Ext::TouchPan::Finger;
using Ext::TouchPan::Result;

namespace {
constexpr float kEdge = 544.0f;   // the Vita's screen; the slop is then just under 12 px
}  // namespace

UNIT_TEST(ext_touch_pan_registry_row) {
    const Ext::Entry* e = Ext::FindEntry("touch_pan");
    CHECK(e != nullptr);
    if (e == nullptr) return;
    CHECK(e->tier == Ext::Tier::Extension);
    CHECK(e->cls == Ext::Class::A);
    CHECK(!e->defaultOn);
    CHECK(e->formatVersion == 0);
}

UNIT_TEST(ext_touch_pan_tap_on_map_clicks_where_it_came_down) {
    Finger f;
    CHECK(f.Down(1, 100.0f, 200.0f, true).act == Act::None);   // nothing is pressed yet
    CHECK(f.Move(1, 106.0f, 205.0f, kEdge).act == Act::None);  // a trembling finger
    const Result r = f.Up(1, 106.0f, 205.0f, false);
    CHECK(r.act == Act::Tap);
    CHECK(r.x == 100.0f);
    CHECK(r.y == 200.0f);
    CHECK(!f.IsDown());
}

UNIT_TEST(ext_touch_pan_drag_on_map_pans_without_a_jump_or_a_click) {
    Finger f;
    f.Down(1, 100.0f, 100.0f, true);
    const Result start = f.Move(1, 120.0f, 100.0f, kEdge);
    CHECK(start.act == Act::PanStart);
    CHECK(start.dragX == 0.0f);
    const Result step = f.Move(1, 120.0f + 54.4f, 100.0f - 27.2f, kEdge);
    CHECK(step.act == Act::Pan);
    CHECK(step.dragX > 0.0999f && step.dragX < 0.1001f);
    CHECK(step.dragY < -0.0499f && step.dragY > -0.0501f);
    // Back where it came down: still the pan, no tap.
    CHECK(f.Move(1, 100.0f, 100.0f, kEdge).act == Act::Pan);
    CHECK(f.Up(1, 100.0f, 100.0f, false).act == Act::PanEnd);
}

UNIT_TEST(ext_touch_pan_finger_off_the_map_is_the_left_button) {
    Finger f;
    CHECK(f.Down(1, 10.0f, 10.0f, false).act == Act::Press);
    CHECK(f.Move(1, 300.0f, 10.0f, kEdge).act == Act::Drag);   // however far: a slider, a window's title
    const Result r = f.Up(1, 301.0f, 11.0f, false);
    CHECK(r.act == Act::Release);
    CHECK(r.x == 301.0f);
}

UNIT_TEST(ext_touch_pan_second_finger_is_ignored) {
    Finger f;
    f.Down(1, 10.0f, 10.0f, false);
    CHECK(f.Down(2, 200.0f, 200.0f, true).act == Act::None);
    CHECK(f.Move(2, 300.0f, 200.0f, kEdge).act == Act::None);
    CHECK(f.Up(2, 300.0f, 200.0f, false).act == Act::None);
    CHECK(f.IsDown());
    CHECK(f.Up(1, 10.0f, 10.0f, false).act == Act::Release);
}

UNIT_TEST(ext_touch_pan_cancelled_touch_lets_go_and_does_not_click) {
    Finger f;
    f.Down(1, 10.0f, 10.0f, true);
    CHECK(f.Up(1, 10.0f, 10.0f, true).act == Act::None);
    CHECK(!f.IsDown());
    f.Down(1, 10.0f, 10.0f, false);
    CHECK(f.Up(1, 10.0f, 10.0f, true).act == Act::Release);
}
