#pragma once
// ============================================================================
// src/ext/place_snap/place_snap.h -- ext.place_snap (class A, live, default OFF)
// ============================================================================
// NOT RETAIL. A building in hand moves the last tile by itself: its door to a road, a side against the next building,
// and it turns so that the door looks at the road. Once the player turns it, it keeps the player's turn until the
// next building is taken in hand. The game's own rules still say whether it may stand there.
//
// Seam: PlacementTool::GetPlacement (src/game/Player/tool_base_ray.cpp), which the preview and the click both ask,
// so the building stands where it was shown. Never in a tutorial's marked place. Main thread.

#include <cstdint>

class PlacementTool;

namespace Ext {
namespace PlaceSnap {

// `col` / `row`: the tile under the cursor, moved to the one the building is centred on. May turn the building.
void Snap(PlacementTool& tool, int32_t& col, int32_t& row);

}  // namespace PlaceSnap
}  // namespace Ext
