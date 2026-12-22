// ============================================================================
// tests/unit/ext_grounded_light_test.cpp -- ext.grounded_light's arithmetic, and the benchmark's (src/diag/bench_runs.h)
// ============================================================================
#include "unit.h"
#include "diag/bench_runs.h"
#include "ext/grounded_light/grounded_light_math.h"
#include "ext/registry.h"

#include <cmath>
#include <string>
#include <vector>

using namespace Ext::GroundedLight;

UNIT_TEST(ext_grounded_light_shade_falls_off) {
    std::vector<uint8_t> covered(9 * 9, 0);
    CHECK_EQ(CoverAround(covered, 9)[40], 0);
    covered[40] = 1;
    const std::vector<uint16_t> cover = CoverAround(covered, 9);
    CHECK_EQ(cover[40], 36);
    CHECK_EQ(cover[41], 24);
    CHECK_EQ(cover[42], 6);
    CHECK_EQ(cover[43], 0);
    CHECK_EQ(cover[31], cover[49]);
    // A corner of the map takes only what lies on it.
    covered.assign(9 * 9, 0);
    covered[0] = 1;
    CHECK_EQ(CoverAround(covered, 9)[0], 36);
}

UNIT_TEST(ext_grounded_light_shaded_byte) {
    CHECK_EQ(static_cast<int>(Shaded(200, 0)), 200);
    CHECK_EQ(static_cast<int>(Shaded(200, 256)), 50);
    CHECK(Shaded(200, 40) > Shaded(200, 80));
}

UNIT_TEST(ext_grounded_light_colours) {
    const uint32_t sun = Tinted(0xff808080u, kWarmSun);
    CHECK_EQ(sun >> 24, 0xffu);
    CHECK(((sun >> 16) & 0xff) > 0x80);
    CHECK((sun & 0xff) < 0x80);
    const uint32_t sky = Tinted(0x40ffffffu, kCoolSky);
    CHECK_EQ(sky >> 24, 0x40u);
    CHECK_EQ(sky & 0xff, 0xffu);   // never past white
    CHECK(((sky >> 16) & 0xff) < 0xff);
}

UNIT_TEST(bench_changes_name_real_rows) {
    for (const Bench::Change& c : Bench::kLive) {
        CHECK(Ext::FindEntry(c.key) != nullptr || Ext::FindValueKey(c.key) != nullptr);
    }
    for (const Bench::Change& c : Bench::kStart) CHECK(Ext::FindEntry(c.key) != nullptr);
    for (const Bench::Fixed& f : Bench::kFixed) {
        const std::string key(f.key);
        if (key.compare(0, 4, "ext.") != 0) continue;
        const char* id = f.key + 4;
        CHECK(Ext::FindEntry(id) != nullptr || Ext::FindValueKey(id) != nullptr);
    }
}

UNIT_TEST(bench_stretch) {
    Bench::Stretch s;
    CHECK(s.Mean() == 0.0f);
    CHECK(s.Slow() == 0.0f);
    for (int i = 0; i < 100; ++i) s.Add(i < 90 ? 10.0f : 60.0f);
    CHECK(std::fabs(s.Mean() - 15.0f) < 0.001f);
    CHECK(s.Slow() == 60.0f);
    CHECK_EQ(s.Frames(), 100);
}
