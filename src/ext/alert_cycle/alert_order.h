#pragma once
// ============================================================================
// src/ext/alert_cycle/alert_order.h -- the order ext.alert_cycle shows a town's troubles in (pure, unit-tested)
// ============================================================================
// NOT RETAIL.

#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

namespace Ext {
namespace AlertCycle {

struct Alert {
    int32_t rank = 0;      // the most pressing first; events before buildings
    int32_t place = 0;     // orders alerts of one rank: the event's number, or the building's tile
    int32_t cell = 0;      // where the camera goes
    std::string words;
};

constexpr int32_t kEventRank = -1;

inline bool Before(const Alert& a, const Alert& b) {
    return a.rank != b.rank ? a.rank < b.rank : a.place < b.place;
}

// An icon over a building: 0 the most pressing, -1 none of them. The icon of a closed workplace, a building site
// or a demolition is the player's own doing and no alert.
inline int32_t RankOfMask(uint32_t mask, const char** words) {
    struct Row {
        int32_t bit;
        const char* words;
    };
    constexpr Row kRows[] = {
        { 6, "no food at home" },
        { 7, "no fuel at home" },
        { 3, "out of materials" },
        { 2, "full" },
        { 4, "no workers" },
    };
    for (int32_t i = 0; i < static_cast<int32_t>(sizeof(kRows) / sizeof(kRows[0])); ++i) {
        if ((mask & (1u << kRows[i].bit)) == 0) continue;
        if (words != nullptr) *words = kRows[i].words;
        return i;
    }
    return -1;
}

// `list` sorted by Before. The one after `last` (which may be gone by now), round to the first; -1 for no alerts.
inline int32_t After(const std::vector<Alert>& list, const Alert& last, bool any) {
    if (list.empty()) return -1;
    if (!any) return 0;
    for (size_t i = 0; i < list.size(); ++i) {
        if (Before(last, list[i])) return static_cast<int32_t>(i);
    }
    return 0;
}

}  // namespace AlertCycle
}  // namespace Ext
