// ============================================================================
// src/render/common/light_terrain/light_terrain_rewrite.cpp -- light_terrain_rewrite.h
// ============================================================================
// NOT RETAIL (ext.light_terrain, docs/VITA_LIMITS.md).
// ============================================================================
#include "light_terrain/light_terrain_rewrite.h"

#include <cstring>

namespace LightTerrain {

namespace {

namespace Op  = Dxbc::Op;
namespace OT  = Dxbc::OperandType;
namespace Enc = Dxbc::Enc;

constexpr uint32_t kSnowSlot  = 2;
constexpr uint32_t kCliffSlot = 3;
constexpr uint32_t kBlendSlot = 6;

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

bool IsSample(uint32_t op) {
    return op >= Op::Sample && op <= Op::SampleB;
}

// `sample rD.mask, coordinates, t#.swizzle, s#`, nothing unusual on it.
bool PlainSample(const Dxbc::Instr& in) {
    if (in.opcode != Op::Sample || in.Saturate() || in.operands.size() != 4) return false;
    const Dxbc::Operand& d = in.operands[0];
    if (d.type != OT::Temp || d.numComp != 2 || d.selMode != 0 || d.indexDim != 1 || d.relative) return false;
    const Dxbc::Operand& c = in.operands[1];
    return c.numComp == 2 && !c.relative && in.operands[2].numComp == 2;
}

void Refuse(Match* m, const char* why) {
    m->matched = false;
    m->why     = why;
}

// mov rD.mask, l(0, 0, 0, 0)
void MovZero(std::vector<uint32_t>& t, uint32_t reg, uint32_t mask) {
    const size_t at = t.size();
    t.push_back(0);
    Enc::TempDst(t, reg, mask);
    Enc::Imm4(t, 0.0f, 0.0f, 0.0f, 0.0f);
    t[at] = Enc::Opcode(Op::Mov, static_cast<uint32_t>(t.size() - at));
}

// The components of a sample's destination that take the picture's component `texel`.
uint32_t DstOf(const Dxbc::Instr& in, uint32_t texel) {
    uint32_t mask = 0;
    for (int c = 0; c < 4; ++c) {
        if (((in.operands[0].compBits >> c) & 1) != 0 && in.operands[2].Swz(c) == texel) mask |= 1u << c;
    }
    return mask;
}

uint32_t SwizzleOf(const Dxbc::Operand& o) {
    return Enc::Swizzle(o.Swz(0), o.Swz(1), o.Swz(2), o.Swz(3));
}

}  // namespace

void Analyse(const uint8_t* blob, size_t size, Match* m) {
    *m = Match();
    std::string err;
    if (!Dxbc::Parse(blob, size, &m->cont, &err)) {
        m->why = "container: " + err;
        return;
    }
    const Dxbc::Chunk* shdr = m->cont.Find(Dxbc::FourCC('S', 'H', 'D', 'R'));
    if (shdr == nullptr) shdr = m->cont.Find(Dxbc::FourCC('S', 'H', 'E', 'X'));
    if (shdr == nullptr) return Refuse(m, "no SHDR / SHEX");
    if (!Dxbc::ParseProgram(*shdr, &m->prog, &err)) {
        m->why = "program: " + err;
        return;
    }
    const Dxbc::Program& p = m->prog;
    if (Dxbc::EmitProgram(p) != shdr->data) return Refuse(m, "does not round-trip");
    if (p.ProgramType() != 0 || p.Major() < 4 || p.Major() > 5) return Refuse(m, "not a pixel program");

    int cliffs = 0;
    for (size_t i = 0; i < p.instrs.size(); ++i) {
        const Dxbc::Instr& in = p.instrs[i];
        const int ii = static_cast<int>(i);
        if (in.isDecl) {
            if (in.opcode == Op::DclTemps && in.length == 2) {
                m->tempsIdx = ii;
                m->temps    = p.tokens[in.offset + 1];
            }
            continue;
        }
        if (IsFlowControl(in.opcode)) return Refuse(m, "flow control");
        if (!IsSample(in.opcode) || in.operands.size() < 3) continue;
        const uint32_t slot = in.operands[2].index[0];
        if (slot != kSnowSlot && slot != kCliffSlot && slot != kBlendSlot) continue;
        if (!PlainSample(in)) return Refuse(m, "a read of the snow, the cliff or the blend is not a plain sample");
        if (slot == kCliffSlot) {
            if (cliffs == 3) return Refuse(m, "more than three cliff reads");
            m->cliff[cliffs++] = ii;
            if (in.operands[1].type == OT::Input) {
                if (m->above >= 0) return Refuse(m, "two cliff reads at an input's coordinates");
                m->above = ii;
            }
        } else {
            int& one = slot == kSnowSlot ? m->snow : m->blend;
            if (one >= 0) return Refuse(m, "the snow or the blend is read twice");
            one = ii;
        }
    }
    if (m->tempsIdx < 0) return Refuse(m, "no dcl_temps");
    if (cliffs != 3 || m->above < 0 || m->snow < 0 || m->blend < 0) return Refuse(m, "not the ground's program");
    m->matched = true;
}

bool Transform(const Match& m, unsigned variant, std::vector<uint8_t>* out) {
    const bool noSnow   = (variant & kNoSnow) != 0;
    const bool noCliff  = (variant & kNoCliff) != 0;
    const bool farCliff = (variant & kFarCliff) != 0;
    if (!m.matched || variant == 0 || variant >= kVariants) return false;
    const Dxbc::Program& p = m.prog;
    const uint32_t N = m.temps;   // ours: the one cliff read of kFarCliff

    std::vector<uint32_t> t;
    t.reserve(p.tokens.size() + 32);
    for (size_t i = 0; i < p.instrs.size(); ++i) {
        const Dxbc::Instr& in = p.instrs[i];
        const int ii = static_cast<int>(i);
        const uint32_t* src = p.tokens.data() + in.offset;
        const bool cliff = ii == m.cliff[0] || ii == m.cliff[1] || ii == m.cliff[2];
        if (ii == m.tempsIdx && farCliff) {
            t.push_back(src[0]);
            t.push_back(m.temps + 1);
        } else if (cliff && noCliff) {
            MovZero(t, in.operands[0].index[0], in.operands[0].compBits);
        } else if (cliff && farCliff) {
            if (ii == m.cliff[0]) {
                // sample rN.xyzw, <the coordinates from above>, t3.xyzw, s#
                const Dxbc::Instr& from = p.instrs[static_cast<size_t>(m.above)];
                const size_t at = t.size();
                const uint32_t head = from.operands[0].offset - from.offset;
                t.insert(t.end(), p.tokens.data() + from.offset, p.tokens.data() + from.offset + head);
                Enc::TempDst(t, N, Dxbc::Mask::XYZW);
                Enc::Copy(t, p, from.operands[1]);
                Enc::CopyWithSwizzle(t, p, from.operands[2], Enc::Swizzle(0, 1, 2, 3));
                Enc::Copy(t, p, from.operands[3]);
                const uint32_t length = static_cast<uint32_t>(t.size() - at);
                t[at] = (t[at] & ~(0x7Fu << 24)) | (length << 24);
            }
            // mov rD.mask, rN.<the read's own swizzle>
            const size_t at = t.size();
            t.push_back(0);
            Enc::TempDst(t, in.operands[0].index[0], in.operands[0].compBits);
            Enc::TempSrc(t, N, SwizzleOf(in.operands[2]));
            t[at] = Enc::Opcode(Op::Mov, static_cast<uint32_t>(t.size() - at));
        } else if (ii == m.snow && noSnow) {
            MovZero(t, in.operands[0].index[0], in.operands[0].compBits);
        } else {
            t.insert(t.end(), src, src + in.length);
        }
        if (ii == m.blend) {
            const uint32_t gone = (noCliff ? DstOf(in, 1) : 0u) | (noSnow ? DstOf(in, 3) : 0u);
            if (gone != 0) MovZero(t, in.operands[0].index[0], gone);
        }
    }

    Dxbc::Program np;
    np.version = p.version;
    np.tokens  = std::move(t);
    Dxbc::Container cont = m.cont;
    Dxbc::Chunk* shdr = cont.Find(Dxbc::FourCC('S', 'H', 'D', 'R'));
    if (shdr == nullptr) shdr = cont.Find(Dxbc::FourCC('S', 'H', 'E', 'X'));
    if (shdr == nullptr) return false;
    shdr->data = Dxbc::EmitProgram(np);
    std::vector<uint8_t> blob = Dxbc::Emit(cont);

    Dxbc::Container rc;
    std::string err;
    if (!Dxbc::Parse(blob.data(), blob.size(), &rc, &err)) return false;
    uint32_t sum[4];
    Dxbc::Checksum(blob.data(), blob.size(), sum);
    if (std::memcmp(sum, rc.checksum, 16) != 0) return false;
    const Dxbc::Chunk* rs = rc.Find(shdr->fourcc);
    Dxbc::Program rp;
    if (rs == nullptr || !Dxbc::ParseProgram(*rs, &rp, &err)) return false;
    *out = std::move(blob);
    return true;
}

}  // namespace LightTerrain
