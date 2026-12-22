// ============================================================================
// tests/unit/ext_pad_helpers_test.cpp -- the pure parts of ext.place_snap, alert_cycle, auto_builders, panel_dock,
// ext.show_grid_placing and the held button's line (bindings.h LeadLine)
// ============================================================================
#include "unit.h"
#include "ext/alert_cycle/alert_order.h"
#include "ext/auto_builders/auto_builders.h"
#include "ext/auto_builders/auto_builders_rules.h"
#include "ext/gamepad/bindings.h"
#include "ext/panel_dock/panel_dock.h"
#include "ext/place_snap/place_snap_math.h"
#include "ext/savetail.h"
#include "ext/show_grid/show_grid_math.h"
#include "platform_gamepad.h"

#include <string>
#include <vector>

namespace Snap = Ext::PlaceSnap;
namespace Builders = Ext::AutoBuilders;

namespace {

// 3 x 3 with the door's own road under the middle of the unturned lower side.
Snap::Footprint House() {
    Snap::Footprint f;
    f.width = 3;
    f.height = 3;
    f.cells = "###\n###\n#.#\n";
    return f;
}

bool Nothing(int32_t, int32_t) {
    return false;
}

bool Free(const Snap::Box&, int32_t) {
    return true;
}

// The tile of the turned building that is the door's.
bool DoorAt(const Snap::Footprint& f, const Snap::Spot& at, int32_t* col, int32_t* row) {
    const Snap::Box b = Snap::BoxAt(f, at);
    for (int32_t y = 0; y < b.height; ++y) {
        for (int32_t x = 0; x < b.width; ++x) {
            if (Snap::CellOf(f, b, at.rotation, x, y) != '.') continue;
            *col = b.col + x;
            *row = b.row + y;
            return true;
        }
    }
    return false;
}

}  // namespace

UNIT_TEST(ext_place_snap_stays_with_nothing_near) {
    const Snap::Spot cursor = { 20, 30, 1 };
    const Snap::Spot at = Snap::Best(House(), cursor, 2, true, Nothing, Nothing, Free);
    CHECK_EQ(at.col, 20);
    CHECK_EQ(at.row, 30);
    CHECK_EQ(at.rotation, 1);
}

UNIT_TEST(ext_place_snap_puts_the_door_at_the_road_from_every_side) {
    const Snap::Footprint f = House();
    for (int32_t side = 0; side < 4; ++side) {
        // A straight road three tiles from the cursor: the building's edge is one tile short of it.
        auto road = [side](int32_t col, int32_t row) {
            if (side == 0) return row == 17;
            if (side == 1) return row == 23;
            if (side == 2) return col == 17;
            return col == 23;
        };
        const Snap::Spot at = Snap::Best(f, { 20, 20, 0 }, 2, true, road, Nothing, Free);
        int32_t col = 0;
        int32_t row = 0;
        CHECK(DoorAt(f, at, &col, &row));
        CHECK(road(col, row) || road(col - 1, row) || road(col + 1, row) || road(col, row - 1) || road(col, row + 1));
    }
}

UNIT_TEST(ext_place_snap_keeps_the_players_turn_and_the_games_no) {
    const Snap::Footprint f = House();
    auto road = [](int32_t, int32_t row) { return row == 23; };
    const Snap::Spot kept = Snap::Best(f, { 20, 20, 3 }, 2, false, road, Nothing, Free);
    CHECK_EQ(kept.rotation, 3);
    const Snap::Spot refused =
        Snap::Best(f, { 20, 20, 0 }, 2, true, road, Nothing, [](const Snap::Box&, int32_t) { return false; });
    CHECK_EQ(refused.col, 20);
    CHECK_EQ(refused.row, 20);
    CHECK_EQ(refused.rotation, 0);
}

UNIT_TEST(ext_place_snap_closes_a_gap_to_the_next_building) {
    auto wall = [](int32_t col, int32_t row) { return col >= 23 && col <= 25 && row >= 19 && row <= 21; };
    const Snap::Spot at = Snap::Best(House(), { 20, 20, 0 }, 2, true, Nothing, wall, Free);
    CHECK_EQ(at.col, 21);   // tiles 20..22, against 23
    CHECK_EQ(at.row, 20);
    CHECK_EQ(at.rotation, 0);
}

UNIT_TEST(ext_alert_cycle_order_and_round) {
    using namespace Ext::AlertCycle;
    const char* words = nullptr;
    CHECK_EQ(RankOfMask(0, &words), -1);
    CHECK_EQ(RankOfMask(1u << 0, &words), -1);
    CHECK_EQ(RankOfMask((1u << 4) | (1u << 7), &words), 1);
    CHECK_STREQ(words, "no fuel at home");
    const std::vector<Alert> list = { { kEventRank, 5, 0, "" }, { 0, 100, 0, "" }, { 0, 200, 0, "" }, { 3, 10, 0, "" } };
    CHECK_EQ(After({}, list[0], true), -1);
    CHECK_EQ(After(list, Alert(), false), 0);
    CHECK_EQ(After(list, list[0], true), 1);
    CHECK_EQ(After(list, { 0, 150, 0, "" }, true), 2);   // it is gone by now
    CHECK_EQ(After(list, list[3], true), 0);
}

UNIT_TEST(ext_auto_builders_lends_and_takes_back) {
    using namespace Builders;
    CHECK_EQ(Step({ 4, 0, 10 }, 0), 1);
    CHECK_EQ(Step({ 4, 4, 10 }, 4), 0);
    CHECK_EQ(Step({ 40, kMostBuilders, 10 }, 6), 0);
    CHECK_EQ(Step({ 4, 0, kKeptLaborers }, 0), 0);
    CHECK_EQ(Step({ 0, 3, 5 }, 2), -1);
    CHECK_EQ(Step({ 0, 3, 5 }, 0), 0);          // the player's own stay
    CHECK_EQ(StillLent({ 0, 1, 0 }, 4), 1);     // the player took some away
}

UNIT_TEST(ext_auto_builders_state_round_trip) {
    const Ext::SaveTail::StateCodec* c = Ext::SaveTail::FindCodec("auto_builders");
    CHECK(c != nullptr);
    if (c == nullptr) return;
    Builders::SetLent(5);
    std::vector<uint8_t> bytes;
    c->encode(bytes);
    CHECK_EQ(bytes.size(), 4u);
    c->reset();
    CHECK_EQ(Builders::Lent(), 0);
    CHECK(c->decode(bytes.data(), bytes.size(), 1));
    CHECK_EQ(Builders::Lent(), 5);
    CHECK(!c->decode(bytes.data(), 3, 1));
    CHECK(!c->decode(bytes.data(), bytes.size(), 2));
    bytes[3] = 0xff;
    CHECK(!c->decode(bytes.data(), bytes.size(), 1));
    CHECK_EQ(Builders::Lent(), 5);
    c->reset();
}

UNIT_TEST(ext_panel_dock_side) {
    using namespace Ext::PanelDock;
    CHECK(SideFor(0.2f, Side::None) == Side::Right);
    CHECK(SideFor(0.8f, Side::None) == Side::Left);
    CHECK(SideFor(0.55f, Side::Right) == Side::Right);   // not thrown across by a small move
    CHECK(SideFor(0.7f, Side::Right) == Side::Left);
    CHECK(SideFor(0.3f, Side::Left) == Side::Right);
}

UNIT_TEST(ext_show_grid_placing_box) {
    using namespace Ext::ShowGrid;
    const Box middle = BoxRound(50, 60, 256);
    CHECK_EQ(middle.col0, 50 - kPlacingReach);
    CHECK_EQ(middle.row1, 60 + kPlacingReach);
    const Box corner = BoxRound(0, 255, 256);
    CHECK_EQ(corner.col0, 0);
    CHECK_EQ(corner.row1, 255);
    CHECK(!BoxRound(-1, 5, 256).Valid());
    CHECK(!BoxRound(5, 256, 256).Valid());
}

UNIT_TEST(ext_gamepad_held_button_says_what_follows) {
    using namespace Ext::Gamepad;
    namespace Pad = Platform::Gamepad;
    const Bindings b = Bindings::Defaults();
    const std::string line = LeadLine(b, Pad::kNorth, kOnMap);
    CHECK(line.find("Square: ") != std::string::npos);
    CHECK(line.find("Circle: ") != std::string::npos);
    CHECK(line.find("Cross: ") != std::string::npos);
    CHECK(LeadLine(b, 0, kOnMap).empty());
    CHECK(LeadLine(b, Pad::kSouth, kOnMap).empty());
}
