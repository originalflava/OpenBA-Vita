#pragma once
// ============================================================================
// src/ext/leaf_lod/proxy_build.h -- ext.leaf_lod_proxy: a tree far away as a few large leaf cards
// (docs/extensions/LEAF_LOD.md)
// ============================================================================
// NOT RETAIL. The pure part: tests/unit/ext_leaf_lod_proxy_test.cpp runs all of it.
//
// A canopy tree's last thinned level still has its whole trunk and most of its cards: 21 to 40 cards and 76 to
// 176 trunk triangles. Past some camera distance neither can be told from much less. The proxy is made from the
// mesh's own vertices, so it draws with the tree's own material: the season's colours, the leaves' picture and
// the light are the tree's.
//
// THE CROWN. The cards are put in at most kProxyCards groups by their places (the farthest card from the groups
// so far starts the next one, then each card joins its nearest group). A group becomes one card: its middle
// one, moved to the group's centre and grown until it covers what the group did (Cover), at most kMaxGrow times.
//
// THE TRUNK. A three-sided spike from the trunk's foot to the crown's middle, as wide as the trunk is at its
// foot. Each of its six vertices is a copy of the trunk's nearest one, so it keeps the bark and the shading.
// ============================================================================
#include "ext/leaf_lod/leaf_lod_build.h"

#include <cstddef>
#include <cstdint>

namespace Ext {
namespace LeafLod {

// The broad-leaved trees' proxies are for the months (0..12, 0 = early spring) they have their leaves in: a bare
// tree is its branches, and the proxy has none. The pines' are for the whole year.
constexpr float kMonthSeconds = 300.0f;
inline bool InLeaf(float months) {
    return months >= 2.0f && months < 6.0f;
}

constexpr int   kProxyCards = 8;
constexpr float kMaxGrow    = 3.0f;   // a proxy card's size, in its own card's
constexpr float kCover      = 0.8f;   // the share of a group's total card area its one card has (cards overlap)

// The canopy lists of `plan` as proxies, every other list copied; vertices nothing draws are left out. The
// result's lists have base vertices of their own. `drawn` counts the cards.
Reduced BuildProxy(const Plan& plan, const uint8_t* vertices, size_t vertexBytes, const uint16_t* indices);

}  // namespace LeafLod
}  // namespace Ext
