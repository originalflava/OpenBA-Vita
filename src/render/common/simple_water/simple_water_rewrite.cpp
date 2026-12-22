// ============================================================================
// src/render/common/simple_water/simple_water_rewrite.cpp -- simple_water_rewrite.h
// ============================================================================
// NOT RETAIL (ext.simple_water, docs/VITA_LIMITS.md).
// ============================================================================
#include "simple_water/simple_water_rewrite.h"

#include "better_trees/dxbc.h"

#include <cstring>
#include <string>

namespace SimpleWater {

namespace {

namespace Op  = Dxbc::Op;
namespace OT  = Dxbc::OperandType;
namespace Enc = Dxbc::Enc;

constexpr uint32_t kFrameSlot = 1;

// D3D10_SB_OPCODE_TYPE values that leave straight-line code (dxbc.h's Op has none of them).
bool IsFlowControl(uint32_t op) {
    switch (op) {
    case 2: case 3: case 4: case 5: case 6: case 7: case 8:       // break(c), call(c), case, continue(c)
    case 10: case 18: case 21: case 22: case 23: case 31: case 44:   // default, else, end*, if, label
    case 48: case 63: case 76:                                     // loop, retc, switch
        return true;
    default:
        return false;
    }
}

}  // namespace

bool Transform(const uint8_t* blob, size_t size, std::vector<uint8_t>* out) {
    Dxbc::Container cont;
    std::string err;
    if (!Dxbc::Parse(blob, size, &cont, &err)) return false;
    Dxbc::Chunk* shdr = cont.Find(Dxbc::FourCC('S', 'H', 'D', 'R'));
    if (shdr == nullptr) shdr = cont.Find(Dxbc::FourCC('S', 'H', 'E', 'X'));
    Dxbc::Program p;
    if (shdr == nullptr || !Dxbc::ParseProgram(*shdr, &p, &err) || Dxbc::EmitProgram(p) != shdr->data) return false;
    if (p.ProgramType() != 0 || p.Major() < 4 || p.Major() > 5) return false;

    int reads[4] = { 0, 0, 0, 0 };
    int frame = -1;
    for (size_t i = 0; i < p.instrs.size(); ++i) {
        const Dxbc::Instr& in = p.instrs[i];
        if (in.isDecl) continue;
        if (IsFlowControl(in.opcode)) return false;
        if (in.opcode < Op::Sample || in.opcode > Op::SampleB) continue;
        if (in.opcode != Op::Sample || in.Saturate() || in.operands.size() != 4) return false;
        const Dxbc::Operand& d = in.operands[0];
        const uint32_t slot = in.operands[2].index[0];
        if (slot > 3 || d.type != OT::Temp || d.numComp != 2 || d.selMode != 0 || d.relative) return false;
        ++reads[slot];
        if (slot == kFrameSlot) frame = static_cast<int>(i);
    }
    if (reads[0] != 2 || reads[1] != 1 || reads[2] != 1 || reads[3] != 1) return false;

    std::vector<uint32_t> t;
    t.reserve(p.tokens.size() + 8);
    for (size_t i = 0; i < p.instrs.size(); ++i) {
        const Dxbc::Instr& in = p.instrs[i];
        const uint32_t* src = p.tokens.data() + in.offset;
        if (static_cast<int>(i) != frame) {
            t.insert(t.end(), src, src + in.length);
            continue;
        }
        const float bed[4] = { kBed[0], kBed[1], kBed[2], 1.0f };
        const Dxbc::Operand& texel = in.operands[2];
        const size_t at = t.size();
        t.push_back(0);
        Enc::TempDst(t, in.operands[0].index[0], in.operands[0].compBits);
        Enc::Imm4(t, bed[texel.Swz(0)], bed[texel.Swz(1)], bed[texel.Swz(2)], bed[texel.Swz(3)]);
        t[at] = Enc::Opcode(Op::Mov, static_cast<uint32_t>(t.size() - at));
    }

    Dxbc::Program np;
    np.version = p.version;
    np.tokens  = std::move(t);
    const uint32_t fourcc = shdr->fourcc;
    shdr->data = Dxbc::EmitProgram(np);
    std::vector<uint8_t> copy = Dxbc::Emit(cont);

    Dxbc::Container rc;
    if (!Dxbc::Parse(copy.data(), copy.size(), &rc, &err)) return false;
    uint32_t sum[4];
    Dxbc::Checksum(copy.data(), copy.size(), sum);
    if (std::memcmp(sum, rc.checksum, 16) != 0) return false;
    const Dxbc::Chunk* rs = rc.Find(fourcc);
    Dxbc::Program rp;
    if (rs == nullptr || !Dxbc::ParseProgram(*rs, &rp, &err)) return false;
    *out = std::move(copy);
    return true;
}

}  // namespace SimpleWater
