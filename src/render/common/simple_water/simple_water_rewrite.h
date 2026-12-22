#pragma once
// ============================================================================
// src/render/common/simple_water/simple_water_rewrite.h -- ext.simple_water's pixel-shader rewriter
// (docs/VITA_LIMITS.md)
// ============================================================================
// NOT RETAIL. Pure: no graphics API, no retail bytes (tests/unit/ext_simple_water_test.cpp builds its own ps_4_0
// blobs). It reads the blob it is handed -- the user's installed water program, at run time -- and emits a copy
// in memory (docs/extensions/DESIGN.md section 3, rule 7).
//
// THE PROGRAM. The water reads the ripples twice (t0), a copy of the frame as it was before the water (t1: the
// river bed's colour, and in its alpha how deep the ground lies), the mirrored town (t2) and the sky (t3), and
// writes lerp(bed, water, depth): the blending is done in the program, which is why the frame must be copied
// and its pass ended first.
//
// THE COPY. The t1 read becomes a constant: alpha 1, so the program writes the water alone, and kBed for the
// colour of what lies under it, which deep water shows as almost this colour anyway. The caller then draws with
// the blend `water * destination alpha + destination * (1 - destination alpha)`: the same lerp, by the depth the
// ground left in the picture's own alpha, in one pass. What is lost is the bed bending with the ripples.
//
// THE MATCH: a ps_4_x / ps_5_x program without flow control whose only picture reads are five plain samples,
// two of t0 and one each of t1, t2 and t3.
// ============================================================================
#include <cstddef>
#include <cstdint>
#include <vector>

namespace SimpleWater {

// The bed under deep water: the underwater tint every ground and object program ends at.
constexpr float kBed[3] = { 0.025f, 0.123f, 0.19f };

// The copy, self-checked (it parses and its checksum verifies). False when the program is not the water's.
bool Transform(const uint8_t* blob, size_t size, std::vector<uint8_t>* out);

}  // namespace SimpleWater
