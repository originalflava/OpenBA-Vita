// ============================================================================
// tests/unit/ext_light_terrain_test.cpp -- ext.light_terrain's pixel-program copies
// ============================================================================
// src/render/common/light_terrain/light_terrain_rewrite.{h,cpp} on a synthetic ps_4_0 blob built here (no
// retail bytes): three cliff reads, a snow read, a blend read and a mov to the output. Checked on the copies'
// instructions: which pictures are still read, and what stands where the reads were.
// ============================================================================
#include "unit.h"
#include "light_terrain/light_terrain_rewrite.h"

#include <cstdint>
#include <string>
#include <vector>

namespace {

namespace Op  = Dxbc::Op;
namespace OT  = Dxbc::OperandType;
namespace Enc = Dxbc::Enc;
using Tokens  = std::vector<uint32_t>;

constexpr uint32_t kXYZW = Enc::Swizzle(0, 1, 2, 3);
constexpr uint32_t kIf   = 31;
constexpr uint32_t kEndIf = 21;

uint32_t Comp4(uint32_t bits, uint32_t type) {
    return 2u | (1u << 2) | (bits << 4) | (type << 12) | (1u << 20);
}

void Sample(Tokens& t, uint32_t dst, uint32_t mask, bool fromInput, uint32_t reg, uint32_t slot, uint32_t swizzle) {
    const size_t at = t.size();
    t.push_back(0);
    Enc::TempDst(t, dst, mask);
    if (fromInput) {
        t.push_back(Comp4(kXYZW, OT::Input));
        t.push_back(reg);
    } else {
        Enc::TempSrc(t, reg, kXYZW);
    }
    t.push_back(Comp4(swizzle, OT::Resource));
    t.push_back(slot);
    t.push_back((OT::Sampler << 12) | (1u << 20));
    t.push_back(slot);
    t[at] = Enc::Opcode(Op::Sample, static_cast<uint32_t>(t.size() - at));
}

std::vector<uint8_t> Blob(int cliffs, bool branch) {
    Tokens t;
    t.push_back(Enc::Opcode(Op::DclTemps, 2));
    t.push_back(6);
    if (branch) {
        const size_t at = t.size();
        t.push_back(0);
        Enc::ImmScalar(t, 1.0f);
        t[at] = Enc::Opcode(kIf, static_cast<uint32_t>(t.size() - at));
        t.push_back(Enc::Opcode(kEndIf, 1));
    }
    if (cliffs > 0) Sample(t, 1, 0x7, false, 0, 3, kXYZW);
    if (cliffs > 1) Sample(t, 2, 0xE, false, 0, 3, Enc::Swizzle(3, 0, 1, 2));   // r2.yzw = the picture's xyz
    if (cliffs > 2) Sample(t, 3, 0x7, true, 1, 3, kXYZW);
    Sample(t, 4, 0xF, true, 1, 6, Enc::Swizzle(1, 0, 3, 2));   // r4.x = the blend's y, r4.z = its w
    Sample(t, 5, 0x7, true, 1, 2, kXYZW);
    {
        const size_t at = t.size();
        t.push_back(0);
        Enc::OutputDst(t, 0, 0xF);
        Enc::TempSrc(t, 1, kXYZW);
        t[at] = Enc::Opcode(Op::Mov, static_cast<uint32_t>(t.size() - at));
    }
    t.push_back(Enc::Opcode(Op::Ret, 1));

    Dxbc::Program p;
    p.version = 0x40;   // ps_4_0
    p.tokens  = t;
    Dxbc::Container c;
    Dxbc::Chunk sh;
    sh.fourcc = Dxbc::FourCC('S', 'H', 'D', 'R');
    sh.data   = Dxbc::EmitProgram(p);
    c.chunks  = { sh };
    return Dxbc::Emit(c);
}

struct Seen {
    int cliff = 0;
    int snow  = 0;
    int blend = 0;
    uint32_t zeroed[8] = {};   // the components of each temp a `mov r#, l(0, 0, 0, 0)` writes
    uint32_t temps = 0;
    std::vector<Dxbc::Instr> movesFromNew;
};

Seen Look(const std::vector<uint8_t>& blob, uint32_t newTemp) {
    Seen s;
    Dxbc::Container c;
    std::string err;
    CHECK(Dxbc::Parse(blob.data(), blob.size(), &c, &err));
    Dxbc::Program p;
    CHECK(Dxbc::ParseProgram(*c.Find(Dxbc::FourCC('S', 'H', 'D', 'R')), &p, &err));
    for (const Dxbc::Instr& in : p.instrs) {
        if (in.isDecl) {
            if (in.opcode == Op::DclTemps) s.temps = p.tokens[in.offset + 1];
            continue;
        }
        if (in.opcode == Op::Sample) {
            const uint32_t slot = in.operands[2].index[0];
            if (slot == 3) ++s.cliff;
            if (slot == 2) ++s.snow;
            if (slot == 6) ++s.blend;
        }
        if (in.opcode != Op::Mov || in.operands[0].type != OT::Temp) continue;
        if (in.operands[1].type == OT::Imm32) s.zeroed[in.operands[0].index[0]] |= in.operands[0].compBits;
        if (in.operands[1].type == OT::Temp && in.operands[1].index[0] == newTemp) s.movesFromNew.push_back(in);
    }
    return s;
}

}  // namespace

UNIT_TEST(ext_light_terrain_copies_leave_out_the_reads) {
    const std::vector<uint8_t> blob = Blob(3, false);
    LightTerrain::Match m;
    LightTerrain::Analyse(blob.data(), blob.size(), &m);
    CHECK(m.matched);
    std::vector<uint8_t> out;

    CHECK(LightTerrain::Transform(m, LightTerrain::kNoSnow, &out));
    Seen s = Look(out, 6);
    CHECK(s.cliff == 3 && s.snow == 0 && s.blend == 1);
    CHECK(s.zeroed[5] == 0x7u);
    CHECK(s.zeroed[4] == 0x4u);   // the blend's w

    CHECK(LightTerrain::Transform(m, LightTerrain::kNoSnow | LightTerrain::kNoCliff, &out));
    s = Look(out, 6);
    CHECK(s.cliff == 0 && s.snow == 0 && s.blend == 1);
    CHECK(s.zeroed[1] == 0x7u && s.zeroed[2] == 0xEu && s.zeroed[3] == 0x7u);
    CHECK(s.zeroed[4] == 0x5u);
    CHECK(s.temps == 6u);

    CHECK(LightTerrain::Transform(m, LightTerrain::kFarCliff, &out));
    s = Look(out, 6);
    CHECK(s.cliff == 1 && s.snow == 1 && s.blend == 1);
    CHECK(s.temps == 7u);
    CHECK(s.movesFromNew.size() == 3);
    if (s.movesFromNew.size() == 3) {
        CHECK(s.movesFromNew[1].operands[1].Swz(1) == 0u);   // r2.yzw takes the picture's xyz
        CHECK(s.movesFromNew[1].operands[1].Swz(3) == 2u);
    }

    CHECK(!LightTerrain::Transform(m, 0, &out));
    CHECK(!LightTerrain::Transform(m, LightTerrain::kVariants, &out));
}

UNIT_TEST(ext_light_terrain_other_programs_are_left_alone) {
    LightTerrain::Match m;
    std::vector<uint8_t> blob = Blob(2, false);
    LightTerrain::Analyse(blob.data(), blob.size(), &m);
    CHECK(!m.matched);
    blob = Blob(3, true);
    LightTerrain::Analyse(blob.data(), blob.size(), &m);
    CHECK(!m.matched);
    std::vector<uint8_t> out;
    CHECK(!LightTerrain::Transform(m, LightTerrain::kNoCliff, &out));
}
