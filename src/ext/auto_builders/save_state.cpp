// ============================================================================
// src/ext/auto_builders/save_state.cpp -- ext.auto_builders' state in the save tail (class C, NOT RETAIL)
// ============================================================================
// docs/extensions/DESIGN.md "Class C state: the contract". Wire format v1: u32 the laborers lent as builders,
// 0..kMostLent. Anything else is refused and changes nothing.
//
// Standard C++ only: tests/unit/ext_auto_builders_test.cpp links this file.
// ============================================================================

#include "ext/auto_builders/auto_builders.h"

#include "ext/savetail.h"

#include <vector>

namespace Ext {
namespace AutoBuilders {

namespace {

constexpr uint32_t kMostLent = 100000;

int32_t g_lent = 0;

void Encode(std::vector<uint8_t>& payload) {
    SaveTail::Writer w(payload);
    w.U32(static_cast<uint32_t>(g_lent));
}

bool Decode(const uint8_t* bytes, size_t size, int32_t savedVersion) {
    if (savedVersion != 1) return false;
    SaveTail::Reader r(bytes, size);
    uint32_t lent = 0;
    if (!r.U32(lent) || lent > kMostLent || !r.AtEnd()) return false;
    g_lent = static_cast<int32_t>(lent);
    return true;
}

void Reset() {
    g_lent = 0;
}

}  // namespace

int32_t Lent() {
    return g_lent;
}

void SetLent(int32_t lent) {
    g_lent = lent < 0 ? 0 : lent;
}

const SaveTail::StateCodec& Codec() {
    static const SaveTail::StateCodec c = { "auto_builders", Encode, Decode, Reset };
    return c;
}

}  // namespace AutoBuilders
}  // namespace Ext
