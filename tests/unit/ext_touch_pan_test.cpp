// ============================================================================
// tests/unit/ext_touch_pan_test.cpp -- ext.touch_pan's row and its one finger (touch_pan_math.h)
// ============================================================================
#include "unit.h"
#include "ext/registry.h"
#include "ext/touch_pan/touch_pan_math.h"

using Ext::TouchPan::Act;
using Ext::TouchPan::Finger;
using Ext::TouchPan::OnGhost;
using Ext::TouchPan::Result;
using Ext::TouchPan::Under;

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
    CHECK(f.Down(1, 100.0f, 200.0f, Under::Map).act == Act::None);   // nothing is pressed yet
    CHECK(f.Move(1, 106.0f, 205.0f, kEdge).act == Act::None);  // a trembling finger
    const Result r = f.Up(1, 106.0f, 205.0f, false);
    CHECK(r.act == Act::Tap);
    CHECK(r.x == 100.0f);
    CHECK(r.y == 200.0f);
    CHECK(!f.IsDown());
}

UNIT_TEST(ext_touch_pan_drag_on_map_pans_without_a_jump_or_a_click) {
    Finger f;
    f.Down(1, 100.0f, 100.0f, Under::Map);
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
    CHECK(f.Down(1, 10.0f, 10.0f, Under::Button).act == Act::Press);
    CHECK(f.Move(1, 300.0f, 10.0f, kEdge).act == Act::Drag);   // however far: a slider, a window's title
    const Result r = f.Up(1, 301.0f, 11.0f, false);
    CHECK(r.act == Act::Release);
    CHECK(r.x == 301.0f);
}

UNIT_TEST(ext_touch_pan_second_finger_is_ignored) {
    Finger f;
    f.Down(1, 10.0f, 10.0f, Under::Button);
    CHECK(f.Down(2, 200.0f, 200.0f, Under::Map).act == Act::None);
    CHECK(f.Move(2, 300.0f, 200.0f, kEdge).act == Act::None);
    CHECK(f.Up(2, 300.0f, 200.0f, false).act == Act::None);
    CHECK(f.IsDown());
    CHECK(f.Up(1, 10.0f, 10.0f, false).act == Act::Release);
}

UNIT_TEST(ext_touch_pan_cancelled_touch_lets_go_and_does_not_click) {
    Finger f;
    f.Down(1, 10.0f, 10.0f, Under::Map);
    CHECK(f.Up(1, 10.0f, 10.0f, true).act == Act::None);
    CHECK(!f.IsDown());
    f.Down(1, 10.0f, 10.0f, Under::Button);
    CHECK(f.Up(1, 10.0f, 10.0f, true).act == Act::Release);
}

UNIT_TEST(ext_touch_pan_building_follows_the_finger_and_stays) {
    Finger f;
    // Beside the ghost: it comes to the finger, dragged or tapped, and nothing is built.
    CHECK(f.Down(1, 100.0f, 100.0f, Under::Ghost, false, 400.0f, 300.0f).act == Act::None);
    const Result r = f.Move(1, 140.0f, 100.0f, kEdge);
    CHECK(r.act == Act::Aim);
    CHECK(r.x == 140.0f);
    CHECK(f.Move(1, 150.0f, 120.0f, kEdge).y == 120.0f);
    CHECK(f.Up(1, 150.0f, 120.0f, false).act == Act::Aim);   // stays where the finger left it
    f.Down(1, 200.0f, 210.0f, Under::Ghost, false, 150.0f, 120.0f);
    const Result tap = f.Up(1, 201.0f, 210.0f, false);
    CHECK(tap.act == Act::Aim);
    CHECK(tap.x == 200.0f);
}

UNIT_TEST(ext_touch_pan_tap_on_the_ghost_builds_where_it_stands) {
    Finger f;
    f.Down(1, 160.0f, 130.0f, Under::Ghost, true, 150.0f, 120.0f);
    const Result tap = f.Up(1, 162.0f, 131.0f, false);
    CHECK(tap.act == Act::Tap);
    CHECK(tap.x == 150.0f);   // the ghost's own place, not the finger's
    CHECK(tap.y == 120.0f);
    // Dragged from the ghost it keeps its place under the finger: no jump.
    f.Down(1, 160.0f, 130.0f, Under::Ghost, true, 150.0f, 120.0f);
    const Result drag = f.Move(1, 190.0f, 130.0f, kEdge);
    CHECK(drag.act == Act::Aim);
    CHECK(drag.x == 180.0f);
    CHECK(f.Up(1, 190.0f, 130.0f, false).x == 180.0f);
    // Taken away by the system: not built.
    f.Down(1, 160.0f, 130.0f, Under::Ghost, true, 150.0f, 120.0f);
    CHECK(f.Up(1, 160.0f, 130.0f, true).act == Act::None);
}

UNIT_TEST(ext_touch_pan_line_is_pinned_until_it_is_tapped) {
    Finger f;
    CHECK(f.Down(1, 100.0f, 100.0f, Under::Line).act == Act::Press);
    CHECK(f.Move(1, 300.0f, 200.0f, kEdge).act == Act::Drag);
    CHECK(f.Up(1, 300.0f, 200.0f, false).act == Act::Hold);   // the button stays down
    Ext::TouchPan::Pin pin;
    pin.on = true;
    pin.startX = 100.0f;
    pin.startY = 100.0f;
    pin.endX = 300.0f;
    pin.endY = 200.0f;
    // A tap on it builds, a tap elsewhere begins again there.
    CHECK(f.DownOnPin(1, 200.0f, 150.0f, pin, kEdge).act == Act::None);
    CHECK(f.Up(1, 202.0f, 150.0f, false).act == Act::Commit);
    f.DownOnPin(1, 600.0f, 400.0f, pin, kEdge);
    const Result other = f.Up(1, 600.0f, 400.0f, false);
    CHECK(other.act == Act::Restart);
    CHECK(other.x == 600.0f);
    // Dragged by its end it follows without a jump; dragged from elsewhere a new line begins.
    f.DownOnPin(1, 310.0f, 205.0f, pin, kEdge);
    const Result end = f.Move(1, 350.0f, 205.0f, kEdge);
    CHECK(end.act == Act::Drag);
    CHECK(end.x == 340.0f);
    CHECK(end.y == 200.0f);
    CHECK(f.Up(1, 350.0f, 205.0f, false).x == 340.0f);
    f.DownOnPin(1, 120.0f, 110.0f, pin, kEdge);
    CHECK(f.Move(1, 160.0f, 110.0f, kEdge).act == Act::Restart);
    CHECK(f.Move(1, 170.0f, 110.0f, kEdge).act == Act::Drag);
    CHECK(f.Up(1, 170.0f, 110.0f, false).act == Act::Hold);
    // Taken away by the system: still pinned, not built.
    f.DownOnPin(1, 200.0f, 150.0f, pin, kEdge);
    CHECK(f.Up(1, 200.0f, 150.0f, true).act == Act::None);
}

UNIT_TEST(ext_touch_pan_lift_does_not_drift) {
    Ext::TouchPan::LiftPoint lift;
    lift.Add(1.00, 200.0f, 100.0f);
    lift.Add(1.10, 200.0f, 100.0f);
    lift.Add(1.15, 206.0f, 104.0f);
    float x = 209.0f;
    float y = 107.0f;
    lift.At(1.20, kEdge, x, y);
    CHECK(x == 200.0f);
    CHECK(y == 100.0f);
    // Still moving fast: where it lifts.
    x = 300.0f;
    y = 100.0f;
    lift.At(1.20, kEdge, x, y);
    CHECK(x == 300.0f);
}

UNIT_TEST(ext_touch_pan_ghost_reach) {
    CHECK(OnGhost(140.0f, 100.0f, 100.0f, 100.0f, 5.0f, kEdge));    // a fingertip's reach, however small the building
    CHECK(!OnGhost(150.0f, 100.0f, 100.0f, 100.0f, 5.0f, kEdge));
    CHECK(OnGhost(150.0f, 100.0f, 100.0f, 100.0f, 60.0f, kEdge));   // a large one's own size
}
