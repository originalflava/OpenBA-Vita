// ============================================================================
// tests/unit/ext_lod_distance_test.cpp -- ext.lod_distance's row, its percent key and the seam's scale
// ============================================================================
// The registry row (class A, OFF by default, the Vita's first-run lines, the faithful profile), its
// lod_distance_percent key (25..100, default 60) and the squared scale MeshInstance::AddDrawItems divides
// the camera distance by (src/ext/lod_distance/lod_distance.h). The level choice itself needs the game.
// ============================================================================
#include "unit.h"
#include "ext/lod_distance/lod_distance.h"
#include "ext/registry.h"
#include "io/settings_file.h"

#include <string>

namespace {

using IO::SettingsFile::Entries;

bool EntriesLookup(void* ctx, const char* key, std::string& value) {
    const Entries* entries = static_cast<const Entries*>(ctx);
    for (const IO::SettingsFile::Entry& e : *entries) {
        if (e.key == key) {
            value = e.value;
            return true;
        }
    }
    return false;
}

Ext::State ResolveText(const char* text) {
    Entries entries = IO::SettingsFile::Parse(std::string(text));
    return Ext::Resolve(&EntriesLookup, &entries, nullptr, nullptr);
}

}  // namespace

UNIT_TEST(ext_lod_distance_registry_row) {
    const Ext::Entry* e = Ext::FindEntry("lod_distance");
    CHECK(e != nullptr);
    if (e == nullptr) return;
    CHECK(e->tier == Ext::Tier::Extension);
    CHECK(e->cls == Ext::Class::A);
    CHECK(!e->defaultOn);
    CHECK(e->formatVersion == 0);
    CHECK(Ext::SettingsKey(*e) == "ext.lod_distance");
    CHECK(!ResolveText("").ext.lod_distance);
    CHECK(ResolveText("ext.lod_distance=1\next.lod_distance_percent=50\n").ext.lod_distance);   // the Vita's
    CHECK(!ResolveText("ext.lod_distance=1\nprofile=faithful\n").ext.lod_distance);
}

UNIT_TEST(ext_lod_distance_percent_key_range) {
    const Ext::ValueKey* k = Ext::FindValueKey("lod_distance_percent");
    CHECK(k != nullptr);
    if (k == nullptr) return;
    CHECK(std::string(k->owner) == "lod_distance");
    CHECK(k->defaultValue == 60);
    CHECK(ResolveText("").val.lod_distance_percent == 60);
    CHECK(ResolveText("ext.lod_distance_percent=50\n").val.lod_distance_percent == 50);
    CHECK(Ext::ClampValue(*k, 10) == 25);
    CHECK(Ext::ClampValue(*k, 150) == 100);
}

UNIT_TEST(ext_lod_distance_clutter_is_plants_only) {
    using Ext::LodDistance::IsClutter;
    CHECK(IsClutter("models\\naturalresource\\herbs\\berrymesh.rsc:resource"));
    CHECK(!IsClutter("models\\rocks\\rockmesh01.rsc:resource"));
    CHECK(!IsClutter("models\\naturalresource\\tree\\oaktreemesh.rsc:resource"));
}

UNIT_TEST(ext_lod_distance_scale_is_retail_at_100) {
    using Ext::LodDistance::DistanceSqScale;
    CHECK(DistanceSqScale(100) == 1.0f);                     // the seam then leaves retail's comparison as is
    CHECK(DistanceSqScale(50) == 0.25f);                     // half the distance: a quarter of the square
    CHECK(DistanceSqScale(10) == DistanceSqScale(25));       // clamped
    CHECK(DistanceSqScale(400) == 1.0f);
}
