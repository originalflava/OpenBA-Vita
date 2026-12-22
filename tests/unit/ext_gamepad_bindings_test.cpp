// ============================================================================
// tests/unit/ext_gamepad_bindings_test.cpp -- ext.gamepad's chords (bindings.h)
// ============================================================================

#include "ext/gamepad/bindings.h"
#include "platform_gamepad.h"
#include "unit.h"

using namespace Ext::Gamepad;
namespace Pad = Platform::Gamepad;

namespace {

uint32_t Bit(Act a) { return 1u << static_cast<int32_t>(a); }

bool Clean(const Bindings& b) {
    for (int32_t i = 0; i < kActCount; ++i) {
        for (int32_t j = i + 1; j < kActCount; ++j) {
            const bool meet = (Info(static_cast<Act>(i)).places & Info(static_cast<Act>(j)).places) != 0;
            if (meet && b.of[i].button != 0 && b.of[i] == b.of[j]) return false;
        }
    }
    return true;
}

int32_t Set(const Bindings& b) {
    int32_t n = 0;
    for (const Chord& c : b.of) n += c.button != 0 ? 1 : 0;
    return n;
}

}  // namespace

UNIT_TEST(ext_gamepad_bindings_text_round_trips) {
    const char* const texts[] = { "cross", "square_hold", "triangle+l", "none", "select+start" };
    for (const char* t : texts) {
        Chord c;
        CHECK(ParseChord(t, &c));
        CHECK_STREQ(ChordText(c).c_str(), t);
    }
    Chord kept;
    kept.button = Pad::kUp;
    CHECK(!ParseChord("ps", &kept));
    CHECK(!ParseChord("l+l", &kept));
    CHECK(!ParseChord("", &kept));
    CHECK(kept.button == Pad::kUp);
}

UNIT_TEST(ext_gamepad_bindings_every_swap_stays_whole) {
    const Bindings start = Bindings::Defaults();
    CHECK(Clean(start));
    const uint32_t buttons[] = { Pad::kUp, Pad::kSouth, Pad::kEast, Pad::kWest, Pad::kNorth, Pad::kLeftShoulder,
                                 Pad::kRightShoulder, Pad::kStart, Pad::kSelect };
    for (int32_t a = 0; a < kActCount; ++a) {
        for (const uint32_t button : buttons) {
            Bindings b = start;
            Chord c;
            c.button = button;
            b.Assign(static_cast<Act>(a), c);
            CHECK(b.of[a] == c);
            CHECK(Clean(b));
            CHECK(Set(b) >= Set(start));   // nothing loses its button for good
            for (const uint32_t second : buttons) {
                Bindings d = b;
                Chord e;
                e.button = second;
                d.Assign(static_cast<Act>((a + 7) % kActCount), e);
                CHECK(Clean(d));
            }
        }
    }
}

UNIT_TEST(ext_gamepad_bindings_tap_and_combination) {
    const Bindings b = Bindings::Defaults();
    Resolver r;
    // Triangle waits: it may lead to L or R.
    CHECK_EQ(r.Step(b, Pad::kNorth, Pad::kNorth, kOnMap, 0.1f).pressed, 0u);
    CHECK_EQ(r.Step(b, 0, 0, kOnMap, 0.1f).pressed, Bit(Act::Pause));
    CHECK_EQ(r.Step(b, 0, 0, kOnMap, 0.1f).pressed, 0u);
    // With L: slower, not zoom, and no pause at the end.
    r.Step(b, Pad::kNorth, Pad::kNorth, kOnMap, 0.1f);
    CHECK_EQ(r.Step(b, Pad::kNorth | Pad::kLeftShoulder, Pad::kLeftShoulder, kOnMap, 0.1f).pressed, Bit(Act::Slower));
    CHECK_EQ(r.Step(b, Pad::kNorth, 0, kOnMap, 0.1f).pressed, 0u);
    CHECK_EQ(r.Step(b, Pad::kNorth | Pad::kLeftShoulder, Pad::kLeftShoulder, kOnMap, 0.1f).pressed, Bit(Act::Slower));
    CHECK_EQ(r.Step(b, 0, 0, kOnMap, 0.1f).pressed, 0u);
    // A tap that began and ended between two reads.
    CHECK_EQ(r.Step(b, 0, Pad::kNorth, kOnMap, 0.1f).pressed, Bit(Act::Pause));
}

UNIT_TEST(ext_gamepad_bindings_place_decides) {
    const Bindings b = Bindings::Defaults();
    Resolver r;
    const Resolver::Out map = r.Step(b, Pad::kLeftShoulder, Pad::kLeftShoulder, kOnMap, 0.1f);
    CHECK_EQ(map.pressed, Bit(Act::ZoomOut));
    CHECK_EQ(map.down, Bit(Act::ZoomOut));
    r.Clear();
    CHECK_EQ(r.Step(b, 0, Pad::kLeftShoulder, kInHand, 0.1f).pressed, Bit(Act::TurnLeft));
    CHECK_EQ(r.Step(b, 0, Pad::kLeftShoulder, kInWindow, 0.1f).pressed, Bit(Act::PrevTab));
}

UNIT_TEST(ext_gamepad_bindings_hold) {
    Bindings b = Bindings::Defaults();
    Chord hold;
    CHECK(ParseChord("square_hold", &hold));
    b.Assign(Act::Menu, hold);
    Resolver r;
    CHECK_EQ(r.Step(b, Pad::kWest, Pad::kWest, kOnMap, 0.1f).pressed, 0u);
    CHECK_EQ(r.Step(b, 0, 0, kOnMap, 0.1f).pressed, Bit(Act::LastTool));
    r.Step(b, Pad::kWest, Pad::kWest, kOnMap, 0.1f);
    CHECK_EQ(r.Step(b, Pad::kWest, 0, kOnMap, 0.5f).pressed, Bit(Act::Menu));
    CHECK_EQ(r.Step(b, 0, 0, kOnMap, 0.1f).pressed, 0u);
}

UNIT_TEST(ext_gamepad_bindings_catcher) {
    Catcher c;
    Chord got;
    c.Start();
    CHECK(!c.Step(Pad::kSouth, 0, 0.1f, &got));   // the press that began it
    CHECK(!c.Step(0, 0, 0.1f, &got));
    CHECK(!c.Step(Pad::kNorth, Pad::kNorth, 0.1f, &got));
    CHECK(!c.Step(Pad::kNorth | Pad::kLeftShoulder, Pad::kLeftShoulder, 0.1f, &got));
    CHECK(c.Step(0, 0, 0.1f, &got));
    CHECK_STREQ(ChordText(got).c_str(), "triangle+l");
    c.Start();
    c.Step(0, 0, 0.1f, &got);
    CHECK(!c.Step(Pad::kWest, Pad::kWest, 0.1f, &got));
    CHECK(c.Step(Pad::kWest, 0, 0.5f, &got));
    CHECK_STREQ(ChordText(got).c_str(), "square_hold");
}

UNIT_TEST(ext_gamepad_bindings_reset_once) {
    ResetHold h;
    const uint32_t both = Pad::kSelect | Pad::kStart;
    CHECK(!h.Step(both, 1.5f));
    CHECK(h.Step(both, 1.6f));
    CHECK(!h.Step(both, 1.6f));
    CHECK(!h.Step(Pad::kStart, 5.0f));
}
