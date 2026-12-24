#pragma once
// Direct3D 9 shader tokens as a list of checked instructions. Private to this module.
#include "shader/shader.h"

namespace xmn::shader {
enum class Op : uint16_t { // D3DSIO_*
    Nop, Mov, Add, Sub, Mad, Mul, Rcp, Rsq, Dp3, Dp4, Min, Max, Slt, Sge, Exp, Log, Lit, Dst, Lrp, Frc, M4x4, M4x3, M3x4, M3x3, M3x2,
    Call, CallNz, Loop, Ret, EndLoop, Label, Dcl, Pow, Crs, Sgn, Abs, Nrm, SinCos, Rep, EndRep, If, IfC, Else, EndIf, Break, BreakC,
    MovA, DefB, DefI,
    TexCoord = 64, TexKill, Tex, TexBem, TexBemL, TexReg2AR, TexReg2GB, TexM3x2Pad, TexM3x2Tex, TexM3x3Pad, TexM3x3Tex,
    TexM3x3Spec = 76, TexM3x3VSpec, ExpP, LogP, Cnd, Def, TexReg2RGB, TexDp3Tex, TexM3x2Depth, TexDp3, TexM3x3, TexDepth, Cmp, Bem,
    Dp2Add, Dsx, Dsy, TexLdd, SetP, TexLdl, BreakP,
    Phase = 0xfffd, Comment = 0xfffe, End = 0xffff,
};
enum class Reg : uint8_t { // D3DSPR_*; Const2..4 are folded into Const
    Temp, Input, Const, Addr /* pixel: texture register */, RastOut, AttrOut, Output, ConstInt, ColorOut, DepthOut, Sampler,
    Const2, Const3, Const4, ConstBool, Loop, Half, Misc, Label, Predicate,
};
enum class Mod : uint8_t { None, Neg, Bias, BiasNeg, Sign, SignNeg, Comp, X2, X2Neg, Dz, Dw, Abs, AbsNeg, Not };

constexpr uint8_t kNoSwizzle = 0xe4, kAll = 0xf;

struct Relative { bool used = false; Reg type = Reg::Addr; uint8_t component = 0; };
struct Source {
    Reg type = Reg::Temp;
    uint16_t index = 0;
    uint8_t swizzle = kNoSwizzle;
    Mod modifier = Mod::None;
    Relative relative;
    uint8_t component(unsigned n) const { return swizzle >> (2 * n) & 3; }
};
struct Dest {
    Reg type = Reg::Temp;
    uint16_t index = 0;
    uint8_t mask = kAll;
    bool saturate = false, partial = false, centroid = false;
    int8_t shift = 0;                          // result * 2^shift
    Relative relative;
};
struct Instruction {
    Op op = Op::Nop;
    uint8_t control = 0;                       // comparison, or project/bias of texld
    bool coissue = false, predicated = false, has_dest = false;
    uint8_t source_count = 0;
    Dest dest;
    Source predicate;
    std::array<Source, 4> source;
    Usage usage = Usage::Position;             // dcl
    uint8_t usage_index = 0, sampler_type = 0;
    std::array<uint32_t, 4> immediate{};       // def, defi, defb
};
struct Shader {
    bool vertex = false;
    uint8_t major = 0, minor = 0;
    std::vector<Instruction> code;             // without comments and the end token
    bool below(unsigned a, unsigned b) const { return major < a || (major == a && minor < b); }
};

constexpr uint8_t kProject = 1, kBias = 2;     // control of texld in 2.0 and later

const char* name(Op);
bool parse(std::span<const uint32_t>, Shader&, std::string& error);
Info analyze(const Shader&);
unsigned matrix_rows(Op);                      // 0 when it is no matrix instruction
int texture_stage(const Shader&, const Instruction&); // the sampler that the instruction reads, or -1
bool samples_stage(Op);                        // 1.x texture instruction that reads the sampler of its destination
} // namespace xmn::shader
