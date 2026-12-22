#pragma once
// ============================================================================
// src/ext/auto_builders/auto_builders.h -- ext.auto_builders (class C, default OFF)
// ============================================================================
// NOT RETAIL. While building sites have places for builders, laborers become builders one at a time, over the very
// calls the Professions window makes; when the places go, as many as were lent are laborers again
// (auto_builders_rules.h). How many are lent is the town's own state, in the save's tail (save_state.cpp).

#include <cstdint>

namespace Ext {
namespace SaveTail { struct StateCodec; }
namespace AutoBuilders {

// One simulation step of `seconds` game time, after the citizens' own. Main thread; only with the row on.
void Tick(double seconds);

int32_t Lent();
void SetLent(int32_t lent);   // a load, or 0 for a new town

const SaveTail::StateCodec& Codec();

}  // namespace AutoBuilders
}  // namespace Ext
