#pragma once
// ============================================================================
// src/ext/alert_cycle/alert_cycle.h -- ext.alert_cycle (class A, live, default OFF)
// ============================================================================
// NOT RETAIL. One press of a pad's button after another takes the camera round the town's troubles: the last red
// messages first (a fire, a death), then the buildings with an icon over them, the most pressing first
// (alert_order.h). The town is looked over at the press alone. Main thread, inside a game.

#include <string>

namespace Ext {
namespace AlertCycle {

// The camera goes to the next one. Returns what it is, for the hint line.
std::string Next();

}  // namespace AlertCycle
}  // namespace Ext
