#pragma once
// ============================================================================
// src/ext/alert_cycle/building_words.h -- a building's name and what it lacks, in words (NOT RETAIL)
// ============================================================================
// For ext.alert_cycle and ext.inspect_badge. Main thread, inside a game; reads only.

#include <cstdint>
#include <string>

class ComponentEntity;

namespace Ext {
namespace AlertCycle {

// The building that covers a tile of the map, or null. Roads, trees and the like are none.
ComponentEntity* BuildingAt(int32_t cell);

// The name its toolbar button shows, "" when it has none.
std::string NameOf(const ComponentEntity& building);

// The bits of the icon over it (alert_order.h RankOfMask), 0 without one.
uint32_t IconOf(const ComponentEntity& building);

}  // namespace AlertCycle
}  // namespace Ext
