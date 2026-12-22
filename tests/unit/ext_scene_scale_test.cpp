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
