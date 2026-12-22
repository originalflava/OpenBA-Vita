#pragma once
// ============================================================================
// src/ext/auto_builders/auto_builders_rules.h -- ext.auto_builders' decision (pure, unit-tested)
// ============================================================================
// NOT RETAIL.

#include <algorithm>
#include <cstdint>

namespace Ext {
namespace AutoBuilders {

constexpr int32_t kMostBuilders = 6;     // with the player's own
constexpr int32_t kKeptLaborers = 3;     // these keep carrying, chopping and helping with the harvest
constexpr double kEverySeconds = 2.0;    // of the game's own time: one person a step, so a town never jumps

struct Town {
    int32_t places = 0;     // the builder places of the open building sites
    int32_t builders = 0;
    int32_t laborers = 0;
};

// The loan that is still there: the player may have taken builders away.
inline int32_t StillLent(const Town& t, int32_t lent) {
    return std::clamp(lent, 0, std::max(0, t.builders));
}

// 1: one more laborer builds. -1: one of the lent ones goes back. 0: leave it.
inline int32_t Step(const Town& t, int32_t lent) {
    const int32_t wanted = std::min(t.places, kMostBuilders);
    if (t.builders < wanted) return t.laborers > kKeptLaborers ? 1 : 0;
    if (t.builders > wanted && StillLent(t, lent) > 0) return -1;
    return 0;
}

}  // namespace AutoBuilders
}  // namespace Ext
