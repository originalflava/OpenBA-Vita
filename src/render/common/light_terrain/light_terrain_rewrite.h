#pragma once
// ============================================================================
// src/render/common/light_terrain/light_terrain_rewrite.h -- ext.light_terrain's pixel-shader rewriter
// (docs/VITA_LIMITS.md)
// ============================================================================
// NOT RETAIL. Pure: no graphics API, no retail bytes (tests/unit/ext_light_terrain_test.cpp builds its own
// ps_4_0 blobs). It reads the blob it is handed -- the user's installed terrain programs, at run time -- and
// emits copies in memory that read fewer pictures (docs/extensions/DESIGN.md section 3, rule 7).
//
// THE PROGRAM. The ground's pixel program reads the two ground pictures (t0, t1), the snow (t2), the cliff
// three times (t3: along x, along y and from above) and the blend picture (t6), whose y is how much cliff
// and whose w is how much snow a place has, besides the snowfall and the slope. Every pixel pays for all of
// them, flat green ground included.
//
// THE COPIES. A caller that knows a piece of ground has no cliff (the blend picture's y is 0 everywhere on
// it) or that no snow can show (its w is 0 there and the snowfall is 0) draws it with a copy that does not
// read what is multiplied by zero: the same pixels, up to rounding.
//     kNoCliff   the three t3 reads become 0, and so does the blend's y
//     kNoSnow    the t2 read becomes 0, and so does the blend's w
//     kFarCliff  one t3 read, from above, stands for all three: NOT the same picture. For cliffs far away.
//
// THE MATCH (`Analyse`): a ps_4_x / ps_5_x program without flow control that reads t3 exactly three times, one
// of them at coordinates straight from an input register (from above), t2 once and t6 once, all with a plain
// `sample` into a temp.
// ============================================================================
#include "better_trees/dxbc.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace LightTerrain {

enum : unsigned {
    kNoSnow   = 1u,
    kNoCliff  = 2u,
    kFarCliff = 4u,   // instead of kNoCliff
};
// The copies are indexed by these flags; 0 is the program itself, kNoCliff | kFarCliff is never asked for.
constexpr unsigned kVariants = 6;

struct Match {
    bool        matched = false;
    std::string why;   // the refusal (matched == false)

    Dxbc::Container cont;
    Dxbc::Program   prog;
    uint32_t        temps    = 0;
    int             tempsIdx = -1;                // instrs[] indices
    int             cliff[3] = { -1, -1, -1 };
    int             above    = -1;                // the one of cliff[] read from above
    int             snow     = -1;
    int             blend    = -1;
};

// Parse and decide. Never touches the blob.
void Analyse(const uint8_t* blob, size_t size, Match* m);

// The copy for `variant` (1 .. kVariants - 1), self-checked: it parses and its checksum verifies. False when
// `m` did not match, the variant is not one, or the check failed.
bool Transform(const Match& m, unsigned variant, std::vector<uint8_t>* out);

}  // namespace LightTerrain
