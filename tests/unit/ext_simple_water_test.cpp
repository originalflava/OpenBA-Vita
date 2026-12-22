// ============================================================================
// tests/unit/ext_simple_water_test.cpp -- ext.simple_water's pixel-program copy
// ============================================================================
// src/render/common/simple_water/simple_water_rewrite.{h,cpp} on synthetic ps_4_0 blobs built here (no retail
// bytes): the frame's read becomes the bed's colour with alpha 1, through the read's own swizzle; other programs
// are refused.
// ============================================================================
#include "unit.h"
#include "better_trees/dxbc.h"
#include "simple_water/simple_water_rewrite.h"

#include <cstdint>
#include <string>
#include <vector>

namespace {

namespace Op  = Dxbc::Op;
namespace OT  = Dxbc::OperandType;
namespace Enc = Dxbc::Enc;

constexpr uint32_t kXYZW = Enc::Swizzle(0, 1, 2, 3);

std::vector<uint8_t> Blob(const std::vector<uint32_t>& slots, uint32_t frameSwizzle) {
    std::vector<uint32_t> t;
    t.push_back(Enc::Opcode(Op::DclTemps, 2));
    t.push_back(4);
    for (const uint32_t slot : slots) {
        const size_t at = t.size();
        t.push_back(0);
        Enc::TempDst(t, slot, 0xF);
        Enc::TempSrc(t, 0, kXYZW);
        t.push_back(2u | (1u << 2) | ((slot == 1 ? frameSwizzle : kXYZW) << 4) | (OT::Resource << 12) | (1u << 20));
        t.push_back(slot);
        t.push_back((OT::Sampler << 12) | (1u << 20));
        t.push_back(slot);
        t[at] = Enc::Opcode(Op::Sample, static_cast<uint32_t>(t.size() - at));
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

}  // namespace

UNIT_TEST(ext_simple_water_the_frame_read_becomes_the_bed) {
    const std::vector<uint8_t> blob = Blob({ 0, 0, 3, 2, 1 }, Enc::Swizzle(3, 0, 1, 2));
    std::vector<uint8_t> out;
    CHECK(SimpleWater::Transform(blob.data(), blob.size(), &out));
    Dxbc::Container c;
    std::string err;
    CHECK(Dxbc::Parse(out.data(), out.size(), &c, &err));
    Dxbc::Program p;
    CHECK(Dxbc::ParseProgram(*c.Find(Dxbc::FourCC('S', 'H', 'D', 'R')), &p, &err));
    int samples = 0;
    int movs = 0;
    for (const Dxbc::Instr& in : p.instrs) {
        if (in.isDecl) continue;
        if (in.opcode == Op::Sample) {
            ++samples;
            CHECK(in.operands[2].index[0] != 1u);
        }
        if (in.opcode != Op::Mov) continue;
        ++movs;
        CHECK(in.operands[0].index[0] == 1u && in.operands[0].compBits == 0xFu);
        CHECK(in.operands[1].ImmF(0) == 1.0f);   // the read put the alpha first
        CHECK(in.operands[1].ImmF(1) == SimpleWater::kBed[0]);
        CHECK(in.operands[1].ImmF(3) == SimpleWater::kBed[2]);
    }
    CHECK(samples == 4);
    CHECK(movs == 1);
}

UNIT_TEST(ext_simple_water_other_programs_are_left_alone) {
    std::vector<uint8_t> out;
    std::vector<uint8_t> blob = Blob({ 0, 1, 2, 3 }, kXYZW);   // one ripple read only
    CHECK(!SimpleWater::Transform(blob.data(), blob.size(), &out));
    blob = Blob({ 0, 0, 1, 1, 2, 3 }, kXYZW);
    CHECK(!SimpleWater::Transform(blob.data(), blob.size(), &out));
    CHECK(!SimpleWater::Transform(blob.data(), 10, &out));
}
