// ============================================================================
// tests/unit/ext_gamepad_test.cpp -- ext.gamepad's row and arithmetic (gamepad_math.h)
// ============================================================================
#include "unit.h"
#include "ext/gamepad/gamepad_math.h"
#include "ext/registry.h"

#include <vector>

using namespace Ext::Gamepad;

namespace {

Spot At(int32_t left, int32_t top, int32_t width, int32_t height, int32_t list = -1, bool visible = true) {
    Spot s;
    s.rect.left = left;
    s.rect.top = top;
    s.rect.right = left + width;
    s.rect.bottom = top + height;
    s.list = list;
    s.visible = visible;
    return s;
}

}  // namespace

UNIT_TEST(ext_gamepad_registry_row) {
    const Ext::Entry* e = Ext::FindEntry("gamepad");
    CHECK(e != nullptr);
    if (e == nullptr) return;
    CHECK(e->cls == Ext::Class::A);
    CHECK(!e->defaultOn);
}

UNIT_TEST(ext_gamepad_dpad_walks_a_column) {
    const std::vector<Spot> s = { At(100, 0, 200, 30), At(100, 40, 200, 30), At(100, 80, 200, 30) };
    CHECK_EQ(Next(s, 0, Dir::Down), 1);
    CHECK_EQ(Next(s, 1, Dir::Down), 2);
    CHECK_EQ(Next(s, 2, Dir::Down), -1);   // the end: stays
    CHECK_EQ(Next(s, 2, Dir::Up), 1);
    CHECK_EQ(Next(s, 1, Dir::Right), -1);
}

UNIT_TEST(ext_gamepad_dpad_weighs_ahead_and_aside) {
    // A row of options: a far one straight ahead loses to a near one a little aside.
    const std::vector<Spot> s = { At(0, 0, 40, 30), At(300, 0, 40, 30), At(60, 40, 40, 30) };
    CHECK_EQ(Next(s, 0, Dir::Right), 2);
    CHECK_EQ(Next(s, 0, Dir::Down), 2);
}

UNIT_TEST(ext_gamepad_sideways_stays_near_its_row) {
    const std::vector<Spot> s = { At(300, 0, 20, 20), At(300, 160, 160, 20) };
    CHECK_EQ(Next(s, 0, Dir::Right), -1);
    CHECK_EQ(Next(s, 0, Dir::Down), 1);
}

UNIT_TEST(ext_gamepad_dpad_scrolls_its_list_before_it_leaves) {
    // Rows 0..2 in a list, 2 scrolled out below and lying over the OK button (3) under the list.
    const std::vector<Spot> s = { At(0, 0, 300, 40, 0), At(0, 40, 300, 40, 0), At(0, 100, 300, 40, 0, false),
                                  At(100, 90, 80, 30) };
    CHECK_EQ(Next(s, 1, Dir::Down), 2);
    CHECK_EQ(Next(s, 2, Dir::Down), -1);    // OK lies above the hidden row until the list has scrolled
    CHECK_EQ(Next(s, 3, Dir::Up), 1);       // from outside only what can be seen
}

UNIT_TEST(ext_gamepad_first_and_nearest) {
    const std::vector<Spot> s = { At(200, 100, 40, 30), At(300, 10, 40, 30), At(100, 12, 40, 30),
                                  At(0, 0, 10, 10, 0, false) };
    CHECK_EQ(First(s), 2);   // the top row, its left end; nothing that is out of sight
    CHECK_EQ(Nearest(s, 210, 90), 0);
    CHECK_EQ(First({}), -1);
}

UNIT_TEST(ext_gamepad_panel_watch) {
    const int32_t w[4] = {};
    PanelWatch watch;
    watch.Seen({ &w[0], &w[1] }, true);   // the town comes with these, whatever was clicked to load it
    CHECK(!watch.Fresh(&w[0]));
    CHECK(!watch.Fresh(&w[1]));
    watch.Seen({ &w[0], &w[1], &w[2] }, true);
    CHECK(watch.Fresh(&w[2]));
    CHECK(!watch.Fresh(&w[1]));
    watch.Seen({ &w[0], &w[1], &w[2], &w[3] }, false);   // a notice nobody clicked for
    CHECK(watch.Fresh(&w[2]));
    CHECK(!watch.Fresh(&w[3]));
    watch.SettleAll();
    CHECK(!watch.Fresh(&w[2]));
    watch.Seen({ &w[0] }, false);
    watch.Seen({ &w[0], &w[2] }, true);   // closed and opened again
    CHECK(watch.Fresh(&w[2]));
    watch.Clear();
    CHECK(!watch.Fresh(&w[2]));
    watch.Seen({ &w[2] }, true);
    CHECK(!watch.Fresh(&w[2]));
}

UNIT_TEST(ext_gamepad_scroll_to_show) {
    Rect window;
    window.right = 300;
    window.top = 100;
    window.bottom = 200;
    CHECK_EQ(ScrollToShow(At(0, 120, 300, 40).rect, window, 5), 0);
    CHECK_EQ(ScrollToShow(At(0, 190, 300, 40).rect, window, 5), 35);
    CHECK_EQ(ScrollToShow(At(0, 80, 300, 40).rect, window, 5), -25);
}

UNIT_TEST(ext_gamepad_repeat) {
    Repeat r;
    CHECK(r.Step(Dir::Down, Dir::Down, 0.05f) == Dir::Down);
    CHECK(r.Step(Dir::None, Dir::Down, 0.2f) == Dir::None);
    CHECK(r.Step(Dir::None, Dir::Down, 0.25f) == Dir::Down);
    CHECK(r.Step(Dir::None, Dir::Down, 0.1f) == Dir::None);
    CHECK(r.Step(Dir::None, Dir::Down, 0.1f) == Dir::Down);
    CHECK(r.Step(Dir::None, Dir::None, 0.1f) == Dir::None);
    // A press let go inside one frame counts once.
    CHECK(r.Step(Dir::Up, Dir::None, 0.05f) == Dir::Up);
    CHECK(r.Step(Dir::None, Dir::None, 0.05f) == Dir::None);
}

UNIT_TEST(ext_gamepad_stick) {
    float x = 1.0f;
    float y = 1.0f;
    Stick(0.1f, -0.1f, x, y);
    CHECK(x == 0.0f);
    CHECK(y == 0.0f);
    Stick(1.0f, 0.0f, x, y);
    CHECK(x > 0.999f);
    CHECK(y == 0.0f);
    Stick(0.0f, 0.6f, x, y);
    CHECK(y > 0.1f && y < 0.6f);
}
