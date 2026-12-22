// ============================================================================
// tests/unit/ext_scene_scale_test.cpp -- ext.scene_scale's row and sizes (scene_scale_math.h)
// ============================================================================
#include "unit.h"
#include "ext/registry.h"
#include "ext/scene_scale/scene_scale_math.h"

using Ext::SceneScale::ScaleSpan;
using Ext::SceneScale::SceneSize;

UNIT_TEST(ext_scene_scale_registry_row) {
    const Ext::Entry* e = Ext::FindEntry("scene_scale");
    CHECK(e != nullptr);
    if (e == nullptr) return;
    CHECK(e->cls == Ext::Class::A);
    CHECK(!e->defaultOn);
    const Ext::ValueKey* k = Ext::FindValueKey("scene_scale_percent");
    CHECK(k != nullptr);
    if (k == nullptr) return;
    CHECK_EQ(k->defaultValue, 75);
    CHECK_EQ(k->choiceCount, 3);   // 50, 67, 75
}

UNIT_TEST(ext_scene_scale_sizes_on_the_vita) {
    CHECK_EQ(SceneSize(960, 544, 75).width, 720);
    CHECK_EQ(SceneSize(960, 544, 75).height, 408);
    CHECK_EQ(SceneSize(960, 544, 67).width, 640);
    CHECK_EQ(SceneSize(960, 544, 67).height, 363);
    CHECK_EQ(SceneSize(960, 544, 50).width, 480);
    CHECK_EQ(SceneSize(960, 544, 50).height, 272);
    CHECK_EQ(SceneSize(960, 544, 100).width, 960);
    CHECK_EQ(SceneSize(960, 544, 100).height, 544);
}

UNIT_TEST(ext_scene_scale_auto_follows_the_pixels) {
    Ext::SceneScale::AutoScale a;
    CHECK_EQ(a.Percent(75, 60), 75);
    a.Measured(45.0f, 40.0f, 94.0f, 75, 60);   // the triangles are what is slow: fewer pixels do not help
    a.Measured(45.0f, 40.0f, 94.0f, 75, 60);
    CHECK_EQ(a.Percent(75, 60), 75);
    a.Measured(50.0f, 45.0f, 20.0f, 75, 60);
    CHECK_EQ(a.Percent(75, 60), 75);    // one measurement is not enough
    a.Measured(50.0f, 45.0f, 20.0f, 75, 60);
    CHECK_EQ(a.Percent(75, 60), 67);    // a step at a time
    a.Measured(40.0f, 35.0f, 20.0f, 75, 60);
    a.Measured(40.0f, 35.0f, 20.0f, 75, 60);
    CHECK_EQ(a.Percent(75, 60), 60);
    a.Measured(40.0f, 35.0f, 20.0f, 75, 60);   // no step below the least
    a.Measured(40.0f, 35.0f, 20.0f, 75, 60);
    CHECK_EQ(a.Percent(75, 60), 60);
    CHECK_EQ(a.Percent(75, 0), 75);     // off
    CHECK_EQ(a.Percent(50, 60), 50);    // never larger than what was chosen
    a.Measured(27.0f, 22.0f, 20.0f, 75, 60);   // 32 ms at 67: stays
    a.Measured(27.0f, 22.0f, 20.0f, 75, 60);
    CHECK_EQ(a.Percent(75, 60), 60);
    a.Measured(27.0f, 6.0f, 20.0f, 75, 60);    // most of it does not grow with the view: 28.5 ms at 67
    a.Measured(27.0f, 6.0f, 20.0f, 75, 60);
    CHECK_EQ(a.Percent(75, 60), 67);
    a.Measured(30.0f, 25.0f, 60.0f, 75, 60);   // 36 ms at 75, hidden behind the triangles' 60
    a.Measured(30.0f, 25.0f, 60.0f, 75, 60);
    CHECK_EQ(a.Percent(75, 60), 75);
}

UNIT_TEST(ext_scene_scale_auto_without_a_middle_step) {
    Ext::SceneScale::AutoScale a;
    a.Measured(50.0f, 45.0f, 20.0f, 67, 60);
    a.Measured(50.0f, 45.0f, 20.0f, 67, 60);
    CHECK_EQ(a.Percent(67, 60), 60);
    a.Measured(15.0f, 10.0f, 20.0f, 67, 60);
    a.Measured(15.0f, 10.0f, 20.0f, 67, 60);
    CHECK_EQ(a.Percent(67, 60), 67);
}

UNIT_TEST(ext_scene_scale_spans_meet_without_a_gap) {
    // Two rectangles that share an edge still share it when scaled, and the whole stays the whole.
    int32_t a0 = 0;
    int32_t a1 = 333;
    int32_t b0 = 333;
    int32_t b1 = 960;
    ScaleSpan(&a0, &a1, 960, 720);
    ScaleSpan(&b0, &b1, 960, 720);
    CHECK_EQ(a0, 0);
    CHECK(a1 >= b0);
    CHECK_EQ(b1, 720);
}
