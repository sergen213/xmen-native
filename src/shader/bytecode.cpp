#include "shader/bytecode.h"
#include <algorithm>
#include <bit>
#include <charconv>
#include <format>
#include <map>

namespace xmn::shader {
namespace {
// First and last version of each shader kind that has the instruction, as 0xMm; 0: none.
struct OpInfo { Op op; const char* name; uint8_t dest, sources; uint8_t vs_min, vs_max, ps_min, ps_max; };
constexpr OpInfo kOps[] = {
    {Op::Nop, "nop", 0, 0, 0x10, 0x30, 0x10, 0x30},
    {Op::Mov, "mov", 1, 1, 0x10, 0x30, 0x10, 0x30},
    {Op::Add, "add", 1, 2, 0x10, 0x30, 0x10, 0x30},
    {Op::Sub, "sub", 1, 2, 0x10, 0x30, 0x10, 0x30},
    {Op::Mad, "mad", 1, 3, 0x10, 0x30, 0x10, 0x30},
    {Op::Mul, "mul", 1, 2, 0x10, 0x30, 0x10, 0x30},
    {Op::Rcp, "rcp", 1, 1, 0x10, 0x30, 0x20, 0x30},
    {Op::Rsq, "rsq", 1, 1, 0x10, 0x30, 0x20, 0x30},
    {Op::Dp3, "dp3", 1, 2, 0x10, 0x30, 0x10, 0x30},
    {Op::Dp4, "dp4", 1, 2, 0x10, 0x30, 0x12, 0x30},
    {Op::Min, "min", 1, 2, 0x10, 0x30, 0x20, 0x30},
    {Op::Max, "max", 1, 2, 0x10, 0x30, 0x20, 0x30},
    {Op::Slt, "slt", 1, 2, 0x10, 0x30, 0, 0},
    {Op::Sge, "sge", 1, 2, 0x10, 0x30, 0, 0},
    {Op::Exp, "exp", 1, 1, 0x10, 0x30, 0x20, 0x30},
    {Op::Log, "log", 1, 1, 0x10, 0x30, 0x20, 0x30},
    {Op::Lit, "lit", 1, 1, 0x10, 0x30, 0, 0},
    {Op::Dst, "dst", 1, 2, 0x10, 0x30, 0, 0},
    {Op::Lrp, "lrp", 1, 3, 0x20, 0x30, 0x10, 0x30},
    {Op::Frc, "frc", 1, 1, 0x10, 0x30, 0x20, 0x30},
    {Op::M4x4, "m4x4", 1, 2, 0x10, 0x30, 0x20, 0x30},
    {Op::M4x3, "m4x3", 1, 2, 0x10, 0x30, 0x20, 0x30},
    {Op::M3x4, "m3x4", 1, 2, 0x10, 0x30, 0x20, 0x30},
    {Op::M3x3, "m3x3", 1, 2, 0x10, 0x30, 0x20, 0x30},
    {Op::M3x2, "m3x2", 1, 2, 0x10, 0x30, 0x20, 0x30},
    {Op::Call, "call", 0, 1, 0x20, 0x30, 0x20, 0x30},
    {Op::CallNz, "callnz", 0, 2, 0x20, 0x30, 0x20, 0x30},
    {Op::Loop, "loop", 0, 2, 0x20, 0x30, 0x20, 0x30},
    {Op::Ret, "ret", 0, 0, 0x20, 0x30, 0x20, 0x30},
    {Op::EndLoop, "endloop", 0, 0, 0x20, 0x30, 0x20, 0x30},
    {Op::Label, "label", 0, 1, 0x20, 0x30, 0x20, 0x30},
    {Op::Dcl, "dcl", 1, 0, 0x10, 0x30, 0x20, 0x30},
    {Op::Pow, "pow", 1, 2, 0x20, 0x30, 0x20, 0x30},
    {Op::Crs, "crs", 1, 2, 0x20, 0x30, 0x20, 0x30},
    {Op::Sgn, "sgn", 1, 3, 0x20, 0x30, 0, 0},
    {Op::Abs, "abs", 1, 1, 0x20, 0x30, 0x20, 0x30},
    {Op::Nrm, "nrm", 1, 1, 0x20, 0x30, 0x20, 0x30},
    {Op::SinCos, "sincos", 1, 3, 0x20, 0x30, 0x20, 0x30},
    {Op::Rep, "rep", 0, 1, 0x20, 0x30, 0x20, 0x30},
    {Op::EndRep, "endrep", 0, 0, 0x20, 0x30, 0x20, 0x30},
    {Op::If, "if", 0, 1, 0x20, 0x30, 0x20, 0x30},
    {Op::IfC, "if", 0, 2, 0x20, 0x30, 0x20, 0x30},
    {Op::Else, "else", 0, 0, 0x20, 0x30, 0x20, 0x30},
    {Op::EndIf, "endif", 0, 0, 0x20, 0x30, 0x20, 0x30},
    {Op::Break, "break", 0, 0, 0x20, 0x30, 0x20, 0x30},
    {Op::BreakC, "break", 0, 2, 0x20, 0x30, 0x20, 0x30},
    {Op::MovA, "mova", 1, 1, 0x20, 0x30, 0, 0},
    {Op::DefB, "defb", 1, 0, 0x20, 0x30, 0x20, 0x30},
    {Op::DefI, "defi", 1, 0, 0x20, 0x30, 0x20, 0x30},
    {Op::TexCoord, "texcoord", 1, 0, 0, 0, 0x10, 0x14},
    {Op::TexKill, "texkill", 1, 0, 0, 0, 0x10, 0x30},
    {Op::Tex, "tex", 1, 0, 0, 0, 0x10, 0x30},
    {Op::TexBem, "texbem", 1, 1, 0, 0, 0x10, 0x13},
    {Op::TexBemL, "texbeml", 1, 1, 0, 0, 0x10, 0x13},
    {Op::TexReg2AR, "texreg2ar", 1, 1, 0, 0, 0x10, 0x13},
    {Op::TexReg2GB, "texreg2gb", 1, 1, 0, 0, 0x10, 0x13},
    {Op::TexM3x2Pad, "texm3x2pad", 1, 1, 0, 0, 0x10, 0x13},
    {Op::TexM3x2Tex, "texm3x2tex", 1, 1, 0, 0, 0x10, 0x13},
    {Op::TexM3x3Pad, "texm3x3pad", 1, 1, 0, 0, 0x10, 0x13},
    {Op::TexM3x3Tex, "texm3x3tex", 1, 1, 0, 0, 0x10, 0x13},
    {Op::TexM3x3Spec, "texm3x3spec", 1, 2, 0, 0, 0x10, 0x13},
    {Op::TexM3x3VSpec, "texm3x3vspec", 1, 1, 0, 0, 0x10, 0x13},
    {Op::ExpP, "expp", 1, 1, 0x10, 0x30, 0, 0},
    {Op::LogP, "logp", 1, 1, 0x10, 0x30, 0, 0},
    {Op::Cnd, "cnd", 1, 3, 0, 0, 0x10, 0x14},
    {Op::Def, "def", 1, 0, 0x10, 0x30, 0x10, 0x30},
    {Op::TexReg2RGB, "texreg2rgb", 1, 1, 0, 0, 0x12, 0x13},
    {Op::TexDp3Tex, "texdp3tex", 1, 1, 0, 0, 0x12, 0x13},
    {Op::TexM3x2Depth, "texm3x2depth", 1, 1, 0, 0, 0x13, 0x13},
    {Op::TexDp3, "texdp3", 1, 1, 0, 0, 0x12, 0x13},
    {Op::TexM3x3, "texm3x3", 1, 1, 0, 0, 0x12, 0x13},
    {Op::TexDepth, "texdepth", 1, 0, 0, 0, 0x14, 0x14},
    {Op::Cmp, "cmp", 1, 3, 0, 0, 0x12, 0x30},
    {Op::Bem, "bem", 1, 2, 0, 0, 0x14, 0x14},
    {Op::Dp2Add, "dp2add", 1, 3, 0, 0, 0x20, 0x30},
    {Op::Dsx, "dsx", 1, 1, 0, 0, 0x20, 0x30},
    {Op::Dsy, "dsy", 1, 1, 0, 0, 0x20, 0x30},
    {Op::TexLdd, "texldd", 1, 4, 0, 0, 0x20, 0x30},
    {Op::SetP, "setp", 1, 2, 0x20, 0x30, 0x20, 0x30},
    {Op::TexLdl, "texldl", 1, 2, 0x30, 0x30, 0x30, 0x30},
    {Op::BreakP, "breakp", 0, 1, 0x20, 0x30, 0x20, 0x30},
    {Op::Phase, "phase", 0, 0, 0, 0, 0x14, 0x14},
};
const OpInfo* find(Op op) {
    for (const OpInfo& i : kOps)
        if (i.op == op) return &i;
    return nullptr;
}

constexpr uint32_t kParameter = 0x80000000u, kRelative = 1u << 13;

bool read_version(uint32_t token, Shader& s) {
    const uint32_t kind = token >> 16;
    s.major = token >> 8 & 0xff, s.minor = token & 0xff;
    s.vertex = kind == 0xfffe;
    if (kind != 0xfffe && kind != 0xffff) return false;
    if (s.major == 1) return s.minor <= (s.vertex ? 1 : 4);
    return s.major == 2 ? s.minor <= 1 : s.major == 3 && s.minor == 0;
}

// Number of operand tokens is fixed in 1.x, the instruction token tells it in 2.0 and later.
struct Counts { unsigned dest, sources, raw; };
Counts operand_counts(const Shader& s, const OpInfo& i) {
    Counts c{i.dest, i.sources, 0};
    switch (i.op) {
    case Op::Def: case Op::DefI: c.raw = 4; break;
    case Op::DefB: c.raw = 1; break;
    case Op::Tex: c.sources = s.major >= 2 ? 2 : s.minor == 4 ? 1 : 0; break;
    case Op::TexCoord: c.sources = s.minor == 4 ? 1 : 0; break;
    case Op::SinCos: if (s.major >= 3) c.sources = 1; break;
    default: break;
    }
    return c;
}

Reg register_type(uint32_t token) { return static_cast<Reg>((token >> 28 & 7) | (token >> 8 & 0x18)); }

const char* check_index(const Shader& s, Reg type, unsigned index) {
    unsigned limit = 0;
    switch (type) {
    case Reg::Temp: limit = s.vertex ? (s.major == 1 ? 12 : 32) : s.major == 1 ? (s.minor == 4 ? 6 : 2) : 32; break;
    case Reg::Input: limit = s.vertex ? 16 : s.major == 3 ? 10 : 2; break;
    case Reg::Const: limit = s.vertex ? 256 : s.major == 1 ? 8 : 224; break;
    case Reg::Addr: limit = s.vertex ? 1 : s.major == 1 ? (s.minor == 4 ? 6 : 4) : s.major == 2 ? 8 : 0; break;
    case Reg::RastOut: limit = s.vertex && s.major < 3 ? 3 : 0; break;
    case Reg::AttrOut: limit = s.vertex && s.major < 3 ? 2 : 0; break;
    case Reg::Output: limit = !s.vertex ? 0 : s.major == 3 ? 12 : 8; break;
    case Reg::ConstInt: case Reg::ConstBool: limit = s.major >= 2 ? 16 : 0; break;
    case Reg::ColorOut: limit = !s.vertex && s.major >= 2 ? 4 : 0; break;
    case Reg::DepthOut: limit = !s.vertex && s.major >= 2 ? 1 : 0; break;
    case Reg::Sampler: limit = s.major < 2 ? 0 : s.vertex ? (s.major == 3 ? 4 : 0) : 16; break;
    case Reg::Loop: limit = s.major >= 2 ? 1 : 0; break;
    case Reg::Misc: limit = !s.vertex && s.major == 3 ? 2 : 0; break;
    case Reg::Label: limit = s.major >= 2 ? 2048 : 0; break;
    case Reg::Predicate: limit = s.major >= 2 ? 1 : 0; break;
    default: break;
    }
    if (!limit) return "register kind does not exist in this version";
    return index < limit ? nullptr : "register number out of range";
}

const char* check_dest(const Shader& s, const Instruction& i) {
    const Reg t = i.dest.type;
    if (const char* e = check_index(s, t, i.dest.index)) return e;
    if (!i.dest.mask && i.op != Op::Dcl && i.op != Op::Def && i.op != Op::DefI && i.op != Op::DefB) return "empty write mask";
    if (i.dest.relative.used && (t != Reg::Output || s.major < 3)) return "relative destination";
    switch (i.op) {
    case Op::Def: return t == Reg::Const ? nullptr : "def needs a float constant";
    case Op::DefI: return t == Reg::ConstInt ? nullptr : "defi needs an integer constant";
    case Op::DefB: return t == Reg::ConstBool ? nullptr : "defb needs a boolean constant";
    case Op::Dcl:
        if (t == Reg::Input || t == Reg::Sampler || (!s.vertex && (t == Reg::Addr || t == Reg::Misc)) || (s.vertex && s.major == 3 && t == Reg::Output)) return nullptr;
        return "register cannot be declared";
    case Op::SetP: return t == Reg::Predicate ? nullptr : "setp needs a predicate";
    case Op::MovA: return t == Reg::Addr ? nullptr : "mova needs an address register";
    case Op::TexKill: return t == Reg::Temp || t == Reg::Addr || t == Reg::Input ? nullptr : "texkill needs a readable register";
    default: break;
    }
    const bool texture = i.op >= Op::TexCoord && i.op <= Op::TexM3x3 && i.op != Op::ExpP && i.op != Op::LogP && i.op != Op::Cnd;
    if (texture && s.major == 1) {
        const Reg want = s.minor == 4 ? Reg::Temp : Reg::Addr;
        return t == want ? nullptr : "wrong destination of a texture instruction";
    }
    switch (t) {
    case Reg::Temp: case Reg::RastOut: case Reg::AttrOut: case Reg::Output: case Reg::ColorOut: case Reg::DepthOut: return nullptr;
    case Reg::Addr:
        if (s.vertex) return i.op == Op::Mov ? nullptr : "the address register is only written by mov";
        return s.below(1, 4) ? nullptr : "texture registers are read-only";
    default: return "register is read-only";
    }
}

const char* check_source(const Shader& s, const Instruction& i, unsigned n) {
    const Source& r = i.source[n];
    if (r.type != Reg::Loop) // aL is only an index
        if (const char* e = check_index(s, r.type, r.index)) return e;
    if ((r.modifier == Mod::Dz || r.modifier == Mod::Dw) && (r.type != Reg::Temp && r.type != Reg::Addr)) return "_dz and _dw need a register";
    if (r.relative.used) {
        const bool constant = r.type == Reg::Const && s.vertex, input = r.type == Reg::Input && s.major == 3;
        if (!constant && !input) return "relative addressing of this register";
        if (r.relative.type != Reg::Loop && !(r.relative.type == Reg::Addr && s.vertex)) return "relative addressing needs a0 or aL";
        if (r.relative.type == Reg::Loop && s.major < 2) return "aL does not exist in this version";
    }
    auto is = [&](Reg t, const char* text) { return r.type == t ? nullptr : text; };
    switch (i.op) {
    case Op::Call: return is(Reg::Label, "call needs a label");
    case Op::Label: return is(Reg::Label, "label needs a label");
    case Op::CallNz:
        if (n == 0) return is(Reg::Label, "callnz needs a label");
        [[fallthrough]];
    case Op::If: return r.type == Reg::ConstBool || r.type == Reg::Predicate ? nullptr : "a boolean is needed";
    case Op::BreakP: return is(Reg::Predicate, "breakp needs a predicate");
    case Op::Loop:
        if (n == 0) return is(Reg::Loop, "loop needs aL");
        [[fallthrough]];
    case Op::Rep: return is(Reg::ConstInt, "an integer constant is needed");
    case Op::Tex: case Op::TexLdl: case Op::TexLdd:
        if (n == 1) return is(Reg::Sampler, "a sampler is needed");
        break;
    case Op::M4x4: case Op::M4x3: case Op::M3x4: case Op::M3x3: case Op::M3x2:
        if (n == 1) {
            if (r.type != Reg::Const && r.type != Reg::Temp && r.type != Reg::Input) return "a matrix needs constants or registers";
            if (!r.relative.used && check_index(s, r.type, r.index + matrix_rows(i.op) - 1)) return "matrix row out of range";
        }
        break;
    default: break;
    }
    switch (r.type) {
    case Reg::Temp: case Reg::Input: case Reg::Const: case Reg::Misc: return nullptr;
    case Reg::Addr: return s.vertex ? "the address register cannot be read" : nullptr;
    default: return "register cannot be read here";
    }
}

struct Reader {
    std::span<const uint32_t> tokens;
    size_t at = 0;
    bool more() const { return at < tokens.size(); }
    bool parameter(uint32_t& t) { return more() && (t = tokens[at++], t & kParameter); }
};

const char* read_relative(const Shader& s, Reader& in, uint32_t token, Relative& r) {
    if (!(token & kRelative)) return nullptr;
    r.used = true;
    if (s.major < 2) return nullptr; // always a0.x
    uint32_t t;
    if (!in.parameter(t)) return "relative address missing";
    if (t & 0x7ff) return "relative addressing needs a0 or aL";
    r.type = register_type(t);
    r.component = t >> 16 & 3;
    return nullptr;
}
const char* read_source(const Shader& s, Reader& in, Source& r) {
    uint32_t t;
    if (!in.parameter(t)) return "operand missing";
    r.type = register_type(t);
    r.index = t & 0x7ff;
    if (r.type >= Reg::Const2 && r.type <= Reg::Const4)
        r.index += 2048 * (static_cast<unsigned>(r.type) - static_cast<unsigned>(Reg::Const2) + 1), r.type = Reg::Const;
    r.swizzle = t >> 16 & 0xff;
    if ((t >> 24 & 0xf) > static_cast<unsigned>(Mod::Not)) return "unknown source modifier";
    r.modifier = static_cast<Mod>(t >> 24 & 0xf);
    if ((r.modifier == Mod::Not) != (r.type == Reg::Predicate || r.type == Reg::ConstBool) && r.modifier != Mod::None) return "wrong source modifier";
    return read_relative(s, in, t, r.relative);
}

// One instruction. The end token has been handled by the caller.
const char* read_instruction(const Shader& s, Reader& in, Instruction& i) {
    const uint32_t token = in.tokens[in.at++];
    if (token & kParameter) return "operand without instruction";
    i.op = static_cast<Op>(token & 0xffff);
    const OpInfo* info = find(i.op);
    if (!info) return "unknown instruction";
    // What 2.x offers beyond 2.0 depends on the profile, so the table accepts all of it in 2.0 too.
    const unsigned version = s.major * 16 + s.minor;
    if (version < (s.vertex ? info->vs_min : info->ps_min) || version > (s.vertex ? info->vs_max : info->ps_max))
        return "instruction does not exist in this version";
    i.control = token >> 16 & 0xff;
    i.coissue = !s.vertex && s.major == 1 && token >> 30 & 1;
    i.predicated = s.major >= 2 && token >> 28 & 1;
    const size_t first = in.at, length = s.major >= 2 ? token >> 24 & 0xf : 0;
    const Counts n = operand_counts(s, *info);
    if (i.op == Op::Dcl) {
        uint32_t t;
        if (!in.parameter(t)) return "operand missing";
        if ((t & 0xf) > static_cast<unsigned>(Usage::Sample)) return "unknown usage";
        i.usage = static_cast<Usage>(t & 0xf);
        i.usage_index = t >> 16 & 0xf;
        i.sampler_type = t >> 27 & 0xf;
        if (i.sampler_type > 4) return "unknown texture type";
    }
    if (n.dest) {
        uint32_t t;
        if (!in.parameter(t)) return "operand missing";
        i.has_dest = true;
        Dest& d = i.dest;
        d.type = register_type(t);
        d.index = t & 0x7ff;
        if (d.type >= Reg::Const2 && d.type <= Reg::Const4) return "constant out of range";
        d.mask = t >> 16 & 0xf;
        d.saturate = t >> 20 & 1, d.partial = t >> 21 & 1, d.centroid = t >> 22 & 1;
        d.shift = static_cast<int8_t>(static_cast<int>(t << 4) >> 28);
        if (d.shift && (s.major != 1 || s.vertex)) return "result shift";
        if (const char* e = read_relative(s, in, t, d.relative)) return e;
        if (d.relative.used && (s.vertex ? d.relative.type != Reg::Addr && d.relative.type != Reg::Loop : true)) return "relative destination";
    }
    if (i.predicated) {
        if (const char* e = read_source(s, in, i.predicate)) return e;
        if (i.predicate.type != Reg::Predicate || i.predicate.index) return "wrong predicate";
    }
    for (unsigned k = 0; k < n.raw; ++k) {
        if (!in.more()) return "constant missing";
        i.immediate[k] = in.tokens[in.at++];
    }
    i.source_count = static_cast<uint8_t>(n.sources);
    for (unsigned k = 0; k < n.sources; ++k)
        if (const char* e = read_source(s, in, i.source[k])) return e;
    if (length) {
        if (in.at - first > length || first + length > in.tokens.size()) return "wrong instruction length";
        in.at = first + length;
    }
    if (i.has_dest)
        if (const char* e = check_dest(s, i)) return e;
    for (unsigned k = 0; k < n.sources; ++k)
        if (const char* e = check_source(s, i, k)) return e;
    if ((i.op == Op::IfC || i.op == Op::BreakC || i.op == Op::SetP) && (i.control & 7) - 1u > 5) return "unknown comparison";
    return nullptr;
}

bool read(std::span<const uint32_t> tokens, Shader& s, size_t& length, std::string& error) {
    s.code.clear();
    length = 0;
    if (tokens.empty() || !read_version(tokens[0], s)) return error = "not a Direct3D 9 shader", false;
    Reader in{tokens, 1};
    while (in.more()) {
        const uint32_t token = tokens[in.at];
        if (token == static_cast<uint32_t>(Op::End)) return length = in.at + 1, true;
        if ((token & 0xffff) == static_cast<uint32_t>(Op::Comment)) {
            in.at += 1 + (token >> 16 & 0x7fff);
            continue;
        }
        const size_t start = in.at;
        Instruction i;
        if (const char* e = read_instruction(s, in, i)) return error = std::format("token {}: {}", start, e), false;
        if (i.op != Op::Nop) s.code.push_back(i);
    }
    return error = "no end token", false;
}

// ---- disassembler -----------------------------------------------------------------------------------
constexpr const char* kUsages[] = {"position", "blendweight", "blendindices", "normal", "psize", "texcoord", "tangent", "binormal",
                                   "tessfactor", "positiont", "color", "fog", "depth", "sample"};
constexpr const char* kComparisons[] = {"", "_gt", "_eq", "_ge", "_lt", "_ne", "_le", ""};
constexpr char kLetters[] = "xyzw";

std::string register_name(const Shader& s, Reg type, unsigned index) {
    switch (type) {
    case Reg::Temp: return std::format("r{}", index);
    case Reg::Input: return std::format("v{}", index);
    case Reg::Const: return std::format("c{}", index);
    case Reg::Addr: return std::format("{}{}", s.vertex ? 'a' : 't', index);
    case Reg::RastOut: return index == 0 ? "oPos" : index == 1 ? "oFog" : "oPts";
    case Reg::AttrOut: return std::format("oD{}", index);
    case Reg::Output: return std::format("{}{}", s.major == 3 ? "o" : "oT", index);
    case Reg::ConstInt: return std::format("i{}", index);
    case Reg::ColorOut: return std::format("oC{}", index);
    case Reg::DepthOut: return "oDepth";
    case Reg::Sampler: return std::format("s{}", index);
    case Reg::ConstBool: return std::format("b{}", index);
    case Reg::Loop: return "aL";
    case Reg::Misc: return index ? "vFace" : "vPos";
    case Reg::Label: return std::format("l{}", index);
    case Reg::Predicate: return std::format("p{}", index);
    default: return "?";
    }
}
std::string indexed_name(const Shader& s, Reg type, unsigned index, const Relative& r) {
    if (!r.used) return register_name(s, type, index);
    const std::string base = r.type == Reg::Loop ? "aL" : std::format("a0.{}", kLetters[r.component]);
    const char* file = type == Reg::Const ? "c" : type == Reg::Input ? "v" : "o";
    return index ? std::format("{}[{} + {}]", file, base, index) : std::format("{}[{}]", file, base);
}
std::string source_text(const Shader& s, const Source& r) {
    std::string t = indexed_name(s, r.type, r.index, r.relative);
    const char *before = "", *after = "";
    switch (r.modifier) {
    case Mod::None: break;
    case Mod::Neg: before = "-"; break;
    case Mod::BiasNeg: before = "-"; [[fallthrough]];
    case Mod::Bias: after = "_bias"; break;
    case Mod::SignNeg: before = "-"; [[fallthrough]];
    case Mod::Sign: after = "_bx2"; break;
    case Mod::Comp: before = "1-"; break;
    case Mod::X2Neg: before = "-"; [[fallthrough]];
    case Mod::X2: after = "_x2"; break;
    case Mod::Dz: after = "_dz"; break;
    case Mod::Dw: after = "_dw"; break;
    case Mod::AbsNeg: before = "-"; [[fallthrough]];
    case Mod::Abs: after = "_abs"; break;
    case Mod::Not: before = "!"; break;
    }
    t = before + t + after;
    if (r.swizzle != kNoSwizzle && r.type != Reg::ConstInt && r.type != Reg::ConstBool && r.type != Reg::Label && r.type != Reg::Loop) {
        unsigned n = 4;
        while (n > 1 && r.component(n - 1) == r.component(n - 2)) --n;
        t += '.';
        for (unsigned k = 0; k < n; ++k) t += kLetters[r.component(k)];
    }
    return t;
}
std::string mask_text(uint8_t mask) {
    if (mask == kAll) return {};
    std::string t = ".";
    for (unsigned k = 0; k < 4; ++k)
        if (mask >> k & 1) t += kLetters[k];
    return t;
}
std::string float_text(uint32_t bits) {
    char b[32];
    const auto r = std::to_chars(b, b + sizeof b, std::bit_cast<float>(bits));
    return {b, r.ptr};
}
} // namespace

const char* name(Op op) {
    const OpInfo* i = find(op);
    return i ? i->name : "?";
}

unsigned matrix_rows(Op op) {
    switch (op) {
    case Op::M4x4: case Op::M3x4: return 4;
    case Op::M4x3: case Op::M3x3: return 3;
    case Op::M3x2: return 2;
    default: return 0;
    }
}

bool parse(std::span<const uint32_t> tokens, Shader& s, std::string& error) {
    size_t length;
    return read(tokens, s, length, error);
}

uint32_t length(const uint32_t* bytecode, uint32_t max_dwords) {
    if (!bytecode) return 0;
    Shader s;
    std::string error;
    size_t n;
    return read({bytecode, max_dwords}, s, n, error) ? static_cast<uint32_t>(n) : 0;
}

bool samples_stage(Op op) {
    switch (op) {
    case Op::Tex: case Op::TexBem: case Op::TexBemL: case Op::TexReg2AR: case Op::TexReg2GB: case Op::TexReg2RGB: case Op::TexM3x2Tex:
    case Op::TexM3x3Tex: case Op::TexM3x3Spec: case Op::TexM3x3VSpec: case Op::TexDp3Tex: return true;
    default: return false;
    }
}
int texture_stage(const Shader& s, const Instruction& i) {
    if (s.major >= 2) return i.op == Op::Tex || i.op == Op::TexLdl || i.op == Op::TexLdd ? i.source[1].index : -1;
    return samples_stage(i.op) ? i.dest.index : -1;
}

namespace {
// The position as this game's shaders make it: `dp4 r.x, v, cN` to `dp4 r.w, v, cN+3` or `m4x4 r, v, cN`, then `mov oPos, r`, at once or by way of
// another temporary, or into oPos directly.
int16_t clip_rows(const Shader& s) {
    constexpr uint32_t kPosition = 0x10000;        // beside the temporaries
    std::map<uint32_t, uint16_t> x_rows, products; // register -> constant of its last `dp4 r.x, v, c`; matrix it is the product of
    const auto place = [](Reg type, uint16_t index) { return type == Reg::RastOut && index == 0 ? kPosition : type == Reg::Temp ? uint32_t(index) : kPosition + 1; };
    int16_t found = -1;
    for (const Instruction& i : s.code) {
        const auto &a = i.source[0], &b = i.source[1];
        const bool constant = b.type == Reg::Const && !b.relative.used;
        const uint32_t to = place(i.dest.type, i.dest.index);
        if (i.op == Op::Dp4 && constant) {
            if (i.dest.mask == 1) x_rows[to] = b.index;
            if (i.dest.mask == 8)
                if (const auto x = x_rows.find(to); x != x_rows.end() && x->second + 3 == b.index) products[to] = x->second;
        } else if (i.op == Op::M4x4 && constant) products[to] = b.index;
        else if (i.op == Op::Mov && i.dest.mask == kAll) {
            const auto m = a.type == Reg::Temp ? products.find(a.index) : products.end();
            if (m != products.end()) products[to] = m->second;
            else products.erase(to);
        }
        if (const auto m = products.find(kPosition); to == kPosition && m != products.end()) found = int16_t(m->second);
    }
    return found;
}
} // namespace

Info analyze(const Shader& s) {
    Info r;
    r.vertex = s.vertex, r.major = s.major, r.minor = s.minor;
    uint32_t defined_ints = 0, used_ints = 0;
    std::vector<uint16_t> constants;
    bool relative = false;
    uint8_t colors = 0;
    for (const Instruction& i : s.code) {
        if (i.op == Op::Dcl) {
            if (i.dest.type == Reg::Input && (s.vertex || s.major == 3))
                r.inputs.push_back({static_cast<uint8_t>(i.dest.index), i.usage, i.usage_index});
            if (i.dest.type == Reg::Sampler) r.sampler_dims[i.dest.index] = i.sampler_type;
            if (i.dest.type == Reg::Output && i.usage == Usage::PointSize) r.writes_point_size = true;
            if (i.dest.type == Reg::Output && i.usage == Usage::Fog) r.writes_fog = true;
            continue;
        }
        if (i.op == Op::Def) r.immediates.push_back({i.dest.index, std::bit_cast<std::array<float, 4>>(i.immediate)});
        if (i.op == Op::DefI) defined_ints |= 1u << i.dest.index;
        if (i.op == Op::DefB) defined_ints |= 0x10000u << i.dest.index;
        for (unsigned k = 0; k < i.source_count; ++k) {
            const Source& o = i.source[k];
            const unsigned rows = k == 1 && matrix_rows(i.op) ? matrix_rows(i.op) : 1;
            if (o.type == Reg::Const) {
                relative |= o.relative.used;
                for (unsigned n = 0; n < rows; ++n) constants.push_back(static_cast<uint16_t>(o.index + n));
            }
            if (o.type == Reg::ConstInt) used_ints |= 1u << o.index;
            if (o.type == Reg::ConstBool) used_ints |= 0x10000u << o.index;
        }
        if (const int stage = texture_stage(s, i); stage >= 0) r.samplers |= static_cast<uint16_t>(1u << stage);
        r.uses_discard |= i.op == Op::TexKill;
        r.writes_depth |= i.op == Op::TexM3x2Depth || i.op == Op::TexDepth;
        if (!i.has_dest) continue;
        r.writes_depth |= i.dest.type == Reg::DepthOut;
        r.writes_fog |= i.dest.type == Reg::RastOut && i.dest.index == 1;
        r.writes_point_size |= i.dest.type == Reg::RastOut && i.dest.index == 2;
        if (i.dest.type == Reg::ColorOut) colors |= static_cast<uint8_t>(1u << i.dest.index);
    }
    if (!s.vertex && s.major >= 2) r.color_outputs = colors;
    if (s.vertex) r.clip_rows = clip_rows(s);
    r.int_constants = used_ints & ~defined_ints;
    if (relative) r.float_constants = s.vertex ? 256 : 224;
    else
        for (const uint16_t c : constants)
            if (std::ranges::none_of(r.immediates, [&](const auto& d) { return d.first == c; })) r.float_constants = std::max<uint32_t>(r.float_constants, c + 1);
    return r;
}

bool inspect(std::span<const uint32_t> bytecode, Info& info, std::string& error) {
    Shader s;
    if (!parse(bytecode, s, error)) return false;
    info = analyze(s);
    return true;
}

std::string disassemble(std::span<const uint32_t> bytecode) {
    Shader s;
    std::string error;
    const bool ok = parse(bytecode, s, error);
    if (!ok && s.major == 0) return "// " + error + "\n";
    std::string out = std::format("{}_{}_{}\n", s.vertex ? "vs" : "ps", s.major, s.minor);
    unsigned depth = 1;
    for (const Instruction& i : s.code) {
        if ((i.op == Op::EndIf || i.op == Op::Else || i.op == Op::EndLoop || i.op == Op::EndRep) && depth > 1) --depth;
        std::string t(depth * 4, ' ');
        if (i.op == Op::Label) t.clear();
        if (i.coissue) t[t.size() - 2] = '+';
        if (i.predicated) t += "(" + source_text(s, i.predicate) + ") ";
        const char* separator = " ";
        auto operand = [&](const std::string& o) { t += separator + o, separator = ", "; };
        if (i.op == Op::Dcl) {
            if (i.dest.type == Reg::Sampler) t += i.sampler_type == 3 ? "dcl_cube" : i.sampler_type == 4 ? "dcl_volume" : i.sampler_type == 1 ? "dcl_1d" : i.sampler_type ? "dcl_2d" : "dcl";
            else if (i.dest.type == Reg::Misc || (!s.vertex && s.major == 2)) t += "dcl";
            else t += std::format("dcl_{}{}", kUsages[static_cast<unsigned>(i.usage)], i.usage_index ? std::to_string(i.usage_index) : "");
        } else if (i.op == Op::Tex && s.major >= 2) t += i.control == kProject ? "texldp" : i.control == kBias ? "texldb" : "texld";
        else if (i.op == Op::Tex && s.minor == 4) t += "texld";
        else if (i.op == Op::TexCoord && s.minor == 4) t += "texcrd";
        else t += name(i.op);
        if (i.op == Op::IfC || i.op == Op::BreakC || i.op == Op::SetP) t += kComparisons[i.control & 7];
        if (i.has_dest) {
            const Dest& d = i.dest;
            if (d.shift) t += d.shift > 0 ? std::format("_x{}", 1 << d.shift) : std::format("_d{}", 1 << -d.shift);
            if (d.saturate) t += "_sat";
            if (d.partial) t += "_pp";
            if (d.centroid) t += "_centroid";
            const bool whole = i.op == Op::Def || i.op == Op::DefI || i.op == Op::DefB || d.type == Reg::Sampler;
            operand(indexed_name(s, d.type, d.index, d.relative) + (whole ? "" : mask_text(d.mask)));
        }
        if (i.op == Op::Def) for (const uint32_t v : i.immediate) operand(float_text(v));
        if (i.op == Op::DefI) for (const uint32_t v : i.immediate) operand(std::to_string(static_cast<int32_t>(v)));
        if (i.op == Op::DefB) operand(i.immediate[0] ? "true" : "false");
        for (unsigned k = 0; k < i.source_count; ++k) operand(source_text(s, i.source[k]));
        if (i.op == Op::If || i.op == Op::IfC || i.op == Op::Else || i.op == Op::Loop || i.op == Op::Rep) ++depth;
        out += t + "\n";
    }
    if (!ok) out += "// " + error + "\n";
    return out;
}
} // namespace xmn::shader
