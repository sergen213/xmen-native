// Shader bytecode to GLSL. One instruction becomes one statement, read from the old register values. See docs/shaders.md.
#include "shader/bytecode.h"
#include "shader/glsl.h"
#include <algorithm>
#include <bit>
#include <cmath>
#include <format>
#include <functional>
#include <map>

namespace xmn::shader {
namespace {
constexpr double kUnbounded = 1e30;
constexpr uint8_t kScalar = 8; // scalar instructions read the last component; the assembler demands a replicate swizzle
constexpr char kLetters[] = "xyzw";

struct Interval { double lo = -kUnbounded, hi = kUnbounded; };
Interval limit(double lo, double hi) { return {std::max(lo, -kUnbounded), std::min(hi, kUnbounded)}; }
Interval operator+(Interval a, Interval b) { return limit(a.lo + b.lo, a.hi + b.hi); }
Interval operator-(Interval a, Interval b) { return limit(a.lo - b.hi, a.hi - b.lo); }
Interval operator*(Interval a, Interval b) {
    const auto [lo, hi] = std::minmax({a.lo * b.lo, a.lo * b.hi, a.hi * b.lo, a.hi * b.hi});
    return limit(lo, hi);
}
Interval hull(Interval a, Interval b) { return {std::min(a.lo, b.lo), std::max(a.hi, b.hi)}; }
bool inside(Interval a, Interval b) { return a.lo >= b.lo && a.hi <= b.hi; }

// Direct3D 9 hardware computes 0 * infinity = 0. Infinities start at rcp, rsq, exp, log and pow, which saturate at the largest
// float here, so only products of such a value can become infinite. `Size` follows them; where an infinity can meet a zero the
// product goes through mulz(). x * rsq(dot(x, x)), the way every shader normalises, is recognised as finite.
enum class Size : uint8_t { Ordinary, Huge, Infinite };
struct Value {
    Interval range;                            // only kept for pixel shaders 1.x
    Size size = Size::Ordinary;
    uint32_t id = 0;                           // equal ids: equal values
    uint32_t root_of = 0;                      // this is rsq of the value with that id
    std::array<uint32_t, 4> square_of{};       // this is dot(v, v), or rsq of it; ids of the components of v
};
using Values = std::array<Value, 4>;

struct Computed { Expr value; bool scalar = false; Values known; };

enum class Kind : uint8_t { Float, Int, Bool };
struct Target { std::string name; Kind kind = Kind::Float; uint8_t mask = kAll; bool single = false; };

enum Helper : unsigned { kLargest = 1, kMulZ = 2, kDotZ = 4, kRcp = 8, kRsq = 16, kLog = 32, kLogP = 64, kPow = 128, kLit = 256, kCrossZ = 512 };
constexpr std::pair<Helper, const char*> kHelpers[] = {
    {kLargest, "const float LARGEST = 3.4028234663852886e+38;\n"},
    {kMulZ, "// 0 * infinity = 0\n"
            "float mulz(float a, float b) { return a == 0.0 || b == 0.0 ? 0.0 : a * b; }\n"
            "vec2 mulz(vec2 a, vec2 b) { return mix(a * b, vec2(0.0), equal(min(abs(a), abs(b)), vec2(0.0))); }\n"
            "vec3 mulz(vec3 a, vec3 b) { return mix(a * b, vec3(0.0), equal(min(abs(a), abs(b)), vec3(0.0))); }\n"
            "vec4 mulz(vec4 a, vec4 b) { return mix(a * b, vec4(0.0), equal(min(abs(a), abs(b)), vec4(0.0))); }\n"},
    {kDotZ, "float dotz(vec2 a, vec2 b) { return dot(mulz(a, b), vec2(1.0)); }\n"
            "float dotz(vec3 a, vec3 b) { return dot(mulz(a, b), vec3(1.0)); }\n"
            "float dotz(vec4 a, vec4 b) { return dot(mulz(a, b), vec4(1.0)); }\n"},
    {kCrossZ, "vec3 crossz(vec3 a, vec3 b) { return mulz(a.yzx, b.zxy) - mulz(a.zxy, b.yzx); }\n"},
    {kRcp, "float rcp(float x) { return x == 0.0 ? LARGEST : clamp(1.0 / x, -LARGEST, LARGEST); }\n"},
    {kRsq, "float rsq(float x) { return x == 0.0 ? LARGEST : inversesqrt(abs(x)); }\n"},
    {kLog, "float log2z(float x) { return x == 0.0 ? -LARGEST : log2(abs(x)); }\n"},
    {kLogP, "vec4 logp(float x) {\n"
            "    if (x == 0.0) return vec4(-LARGEST, 1.0, -LARGEST, 1.0);\n"
            "    float l = log2(abs(x)), e = floor(l);\n"
            "    return vec4(e, abs(x) * exp2(-e), l, 1.0);\n"
            "}\n"},
    {kPow, "float power(float x, float y) {\n"
           "    if (y == 0.0) return 1.0;\n"
           "    if (x == 0.0) return y > 0.0 ? 0.0 : LARGEST;\n"
           "    return min(pow(abs(x), y), LARGEST);\n"
           "}\n"},
    {kLit, "vec4 lit(vec4 v) {\n"
           "    float shine = v.x > 0.0 && v.y > 0.0 ? min(pow(v.y, clamp(v.w, -127.9961, 127.9961)), LARGEST) : 0.0;\n"
           "    return vec4(1.0, max(v.x, 0.0), shine, 1.0);\n"
           "}\n"},
};

// Components of source n (before its swizzle) that an instruction needs.
uint8_t components_read(const Shader& s, const Instruction& i, unsigned n) {
    const uint8_t mask = i.dest.mask;
    switch (i.op) {
    case Op::Dp3: case Op::Crs: case Op::M3x4: case Op::M3x3: case Op::M3x2: return 7;
    case Op::Dp4: case Op::M4x4: case Op::M4x3: return kAll;
    case Op::Nrm: return mask | 7;
    case Op::Rcp: case Op::Rsq: case Op::Exp: case Op::ExpP: case Op::Log: case Op::LogP: case Op::Pow: return kScalar;
    case Op::SinCos: return n ? 0 : kScalar;
    case Op::Sgn: return n ? 0 : mask;
    case Op::Lit: return 11;
    case Op::Dst: return mask & (n ? 10 : 6);
    case Op::Dp2Add: return n == 2 ? kScalar : 3;
    case Op::Bem: return n ? 3 : mask;
    case Op::IfC: case Op::BreakC: return 1;
    case Op::Tex: case Op::TexLdl: case Op::TexLdd: return n == 1 ? 0 : s.major == 1 ? 7 : kAll;
    case Op::TexBem: case Op::TexBemL: case Op::TexReg2GB: case Op::TexReg2RGB: case Op::TexM3x2Pad: case Op::TexM3x2Tex: case Op::TexM3x3Pad:
    case Op::TexM3x3Tex: case Op::TexM3x3Spec: case Op::TexM3x3VSpec: case Op::TexDp3Tex: case Op::TexDp3: case Op::TexM3x3: case Op::TexM3x2Depth: return 7;
    case Op::TexReg2AR: return 9;
    default: return mask;
    }
}
uint8_t through_swizzle(const Source& o, uint8_t mask) {
    uint8_t r = 0;
    for (unsigned c = 0; c < 4; ++c)
        if (mask >> c & 1) r |= static_cast<uint8_t>(1u << o.component(c));
    if (o.modifier == Mod::Dz) r |= 4;
    if (o.modifier == Mod::Dw) r |= 8;
    return r;
}
// Components that an instruction writes at all, whatever its mask says.
uint8_t writable(Op op) {
    switch (op) {
    case Op::M4x3: case Op::M3x3: case Op::Crs: return 7;
    case Op::M3x2: case Op::SinCos: case Op::Bem: return 3;
    default: return kAll;
    }
}
bool is_flow(Op op) {
    switch (op) {
    case Op::Call: case Op::CallNz: case Op::Loop: case Op::Ret: case Op::EndLoop: case Op::Label: case Op::Rep: case Op::EndRep: case Op::If:
    case Op::IfC: case Op::Else: case Op::EndIf: case Op::Break: case Op::BreakC: case Op::BreakP: return true;
    default: return false;
    }
}
std::string element(char file, unsigned index, bool array) { return std::format("{}{}{}{}", file, array ? "[" : "", index, array ? "]" : ""); }
bool is_texture_1x(Op op) { return (op >= Op::TexCoord && op <= Op::TexM3x3VSpec) || (op >= Op::TexReg2RGB && op <= Op::TexM3x3); }

class Translator {
public:
    Translator(const Shader& shader, const VertexKey& v, const PixelKey& p) : s(shader), info(analyze(shader)), vertex_key(v), key(p) {}
    Result run();

private:
    const Shader& s;
    Info info;
    VertexKey vertex_key;
    PixelKey key;

    std::string error;
    std::string body, locals;                  // statements; registers declared in front of them
    std::string subroutines, main_body;
    std::map<unsigned, std::string> varyings;  // pixel: location -> declaration
    std::map<unsigned, std::string> outputs;   // vertex 3.0: location above 10 -> name
    std::map<unsigned, std::array<uint32_t, 4>> integers;
    std::map<unsigned, bool> booleans;
    uint32_t samplers_used = 0, inputs_used = 0, inputs_declared = 0, constants_used = 0, rows = 0;
    unsigned helpers = 0, pairs = 0, depth = 1, loops = 0;
    bool relative_constants = false, relative_inputs = false, relative_outputs = false, uses_draw = false, uses_kill = false;
    bool flow = false, labels = false, huge = false;

    // Registers: r0..r31, then t0..t3 of pixel shaders 1.0 to 1.3.
    static constexpr unsigned kRegisters = 36;
    std::array<Values, kRegisters> values;
    std::array<bool, kRegisters> declared{}, declare_at_write{};
    uint32_t next_id = 1u << 16;

    bool fail(std::string text) { if (error.empty()) error = std::move(text); return false; }
    void line(std::string_view text) { body.append(depth * 4, ' ').append(text).append("\n"); }
    void need(unsigned helper) {
        helpers |= helper;
        if (helper & (kDotZ | kCrossZ)) helpers |= kMulZ;
        if (helper & (kRcp | kRsq | kLog | kLogP | kPow | kLit)) helpers |= kLargest;
    }

    bool pixel1() const { return !s.vertex && s.major == 1; }
    bool old_pixel() const { return !s.vertex && s.below(1, 4); } // 1.0 to 1.3: t registers hold results
    unsigned dimension(unsigned sampler) const { // 0 2D, 1 cube, 2 volume; the declaration counts more than the key
        const uint8_t declared_as = info.sampler_dims[sampler];
        if (declared_as) return declared_as < 3 ? 0 : declared_as - 2u;
        return s.vertex ? 0 : static_cast<unsigned>(key.dims >> 2 * sampler & 3);
    }
    int slot(Reg type, unsigned index) const {
        if (type == Reg::Temp) return static_cast<int>(index);
        return type == Reg::Addr && old_pixel() ? static_cast<int>(32 + index) : -1;
    }

    // ---- operands -----------------------------------------------------------------------------------
    const std::array<float, 4>* literal(const Source& o) const {
        if (o.type != Reg::Const || o.relative.used) return nullptr;
        const auto d = std::ranges::find(info.immediates, o.index, [](const auto& e) { return e.first; });
        return d == info.immediates.end() ? nullptr : &d->second;
    }
    float literal_component(const Source& o, const std::array<float, 4>& c, unsigned n) const {
        float v = c[o.component(n)];
        if (pixel1()) v = std::clamp(v, -1.0f, 1.0f);
        switch (o.modifier) {
        case Mod::Neg: return -v;
        case Mod::Bias: return v - 0.5f;
        case Mod::BiasNeg: return -(v - 0.5f);
        case Mod::Sign: return 2 * v - 1;
        case Mod::SignNeg: return -(2 * v - 1);
        case Mod::Comp: return 1 - v;
        case Mod::X2: return 2 * v;
        case Mod::X2Neg: return -2 * v;
        case Mod::Abs: return std::abs(v);
        case Mod::AbsNeg: return -std::abs(v);
        default: return v;
        }
    }
    std::string relative_index(const Relative& r, unsigned index) const {
        std::string t = r.type == Reg::Loop ? "aL" : std::string("a0.") + kLetters[r.component];
        return index ? std::format("{} + {}", t, index) : t;
    }
    std::string register_name(const Source& o) {
        switch (o.type) {
        case Reg::Temp: return std::format("r{}", o.index);
        case Reg::Const:
            if (o.relative.used) return relative_constants = true, std::format("constant({})", relative_index(o.relative, o.index));
            if (pixel1()) return constants_used |= 1u << o.index, std::format("c{}", o.index);
            return std::format("{}[{}]", s.vertex ? "vc" : "pc", o.index);
        case Reg::Input:
            if (o.relative.used) return std::format("v[clamp({}, 0, 15)]", relative_index(o.relative, o.index));
            if ((s.vertex || s.major == 3) && !(inputs_declared >> o.index & 1)) return "vec4(0.0, 0.0, 0.0, 1.0)";
            inputs_used |= 1u << o.index;
            if (!s.vertex && s.major < 3) varying(o.index, std::format("vec4 v{}", o.index));
            return element('v', o.index, relative_inputs);
        case Reg::Addr:
            if (!old_pixel()) varying(2 + o.index, std::format("vec4 t{}", o.index));
            return std::format("t{}", o.index);
        case Reg::Misc: return o.index ? "vFace" : "vPos";
        default: return "vec4(0.0)";
        }
    }
    void varying(unsigned location, std::string declaration, bool centroid = false) {
        if (key.point_sprite && location >= 2 && location < 10) {
            if (varyings.try_emplace(location).second) locals += declaration + " = vec4(gl_PointCoord, 0.0, 1.0);\n";
            return;
        }
        varyings.try_emplace(location, std::format("{}{}in {}", key.flat && location < 2 ? "flat " : "", centroid ? "centroid " : "", declaration));
    }
    std::string coordinate(unsigned stage) { // texture coordinate of 1.0 to 1.3
        varying(2 + stage, std::format("vec4 T{}", stage));
        return std::format("T{}", stage);
    }

    // The same value in all components of the mask.
    bool uniform(const Source& o, uint8_t mask) const {
        const unsigned first = std::countr_zero(mask);
        const auto* c = literal(o);
        for (unsigned n = first + 1; n < 4; ++n)
            if (mask >> n & 1 && (c ? std::bit_cast<uint32_t>((*c)[o.component(n)]) != std::bit_cast<uint32_t>((*c)[o.component(first)]) : o.component(n) != o.component(first))) return false;
        return true;
    }
    // Operand with the components of the mask. `scalar` allows a single component when all are the same.
    Expr source(const Source& o, uint8_t mask, bool scalar = false) {
        if (scalar && uniform(o, mask)) mask &= -mask;
        const unsigned count = std::popcount(mask);
        if (const auto* c = literal(o)) {
            if (uniform(o, mask)) return {vector(count, number(literal_component(o, *c, std::countr_zero(mask))))};
            std::string t = std::format("vec{}(", count);
            for (unsigned n = 0; n < 4; ++n)
                if (mask >> n & 1) t += number(literal_component(o, *c, n)) + ", ";
            t.replace(t.size() - 2, 2, ")");
            return {t};
        }
        const std::string base = register_name(o);
        std::string t = base;
        if (mask != kAll || o.swizzle != kNoSwizzle) {
            t += '.';
            for (unsigned n = 0; n < 4; ++n)
                if (mask >> n & 1) t += kLetters[o.component(n)];
        }
        const Expr x{t}, half{"0.5"}, one{"1.0"}, two{"2.0"};
        auto closed = [](const Expr& e) { return Expr{"(" + e.text + ")"}; };
        switch (o.modifier) {
        case Mod::None: case Mod::Not: return x;
        case Mod::Neg: return negate(x);
        case Mod::Bias: return closed(x - half);
        case Mod::BiasNeg: return negate(closed(x - half));
        case Mod::Sign: return closed(two * x - one);
        case Mod::SignNeg: return negate(closed(two * x - one));
        case Mod::Comp: return closed(one - x);
        case Mod::X2: return closed(two * x);
        case Mod::X2Neg: return negate(closed(two * x));
        case Mod::Dz: return {"(" + t + " / " + base + ".z)"};
        case Mod::Dw: return {"(" + t + " / " + base + ".w)"};
        case Mod::Abs: return {"abs(" + t + ")"};
        case Mod::AbsNeg: return {"-abs(" + t + ")"};
        }
        return x;
    }

    // ---- what is known about values -----------------------------------------------------------------
    Value known(const Source& o, unsigned n) const {
        Value v;
        const unsigned c = o.component(n);
        if (const int r = slot(o.type, o.index); r >= 0) {
            v = values[r][c];
            if (huge && flow) v.size = Size::Infinite;
        } else if (!o.relative.used) v.id = 1 + ((static_cast<uint32_t>(o.type) << 10 | o.index) << 2 | c);
        else v.id = 0;
        if (pixel1()) {
            if (const auto* d = literal(o)) v.range = {std::clamp((*d)[c], -1.0f, 1.0f), std::clamp((*d)[c], -1.0f, 1.0f)};
            else if (o.type == Reg::Const) v.range = {-1, 1};
            else if (o.type == Reg::Input) v.range = {0, 1};
        }
        if (o.modifier == Mod::None) return v;
        v.id = v.root_of = 0, v.square_of = {};
        const Interval x = v.range, half{0.5, 0.5}, one{1, 1}, two{2, 2}, minus{-1, -1};
        switch (o.modifier) {
        case Mod::Neg: v.range = minus * x; break;
        case Mod::Bias: v.range = x - half; break;
        case Mod::BiasNeg: v.range = half - x; break;
        case Mod::Sign: v.range = two * x - one; break;
        case Mod::SignNeg: v.range = one - two * x; break;
        case Mod::Comp: v.range = one - x; break;
        case Mod::X2: v.range = two * x; break;
        case Mod::X2Neg: v.range = Interval{-2, -2} * x; break;
        default: v.range = {}; break;
        }
        return v;
    }
    Interval range(const Source& o, uint8_t mask) const {
        Interval r = known(o, std::countr_zero(mask)).range;
        for (unsigned n = 0; n < 4; ++n)
            if (mask >> n & 1) r = hull(r, known(o, n).range);
        return r;
    }
    Size size(const Source& o, uint8_t mask) const {
        Size r = Size::Ordinary;
        for (unsigned n = 0; n < 4; ++n)
            if (mask >> n & 1) r = std::max(r, known(o, n).size);
        return r;
    }
    // x * rsq(x) and v[k] * rsq(dot(v, v)) are finite; a zero x meets the largest float, not infinity.
    static bool is_root(const Value& root, const Value& x) {
        return root.root_of && x.id && (root.root_of == x.id || std::ranges::contains(root.square_of, x.id));
    }
    struct Product { Size size; bool guarded; };
    Product product(const Source& a, const Source& b, uint8_t mask) const {
        Product r{Size::Ordinary, false};
        for (unsigned n = 0; n < 4; ++n) {
            if (!(mask >> n & 1)) continue;
            const Value x = known(a, n), y = known(b, n);
            if (x.size == Size::Ordinary && y.size == Size::Ordinary) continue;
            if (!flow && (is_root(x, y) || is_root(y, x))) continue;
            r.size = Size::Infinite;
            r.guarded |= x.size == Size::Infinite || y.size == Size::Infinite;
        }
        return r;
    }
    Expr multiply(const Source& a, const Source& b, uint8_t mask, bool vector_elsewhere) {
        if (product(a, b, mask).guarded) {
            need(kMulZ);
            return {"mulz(" + source(a, mask).text + ", " + source(b, mask).text + ")"};
        }
        const bool ua = uniform(a, mask), ub = uniform(b, mask);
        return source(a, mask, vector_elsewhere || !ub) * source(b, mask, true || ua);
    }
    static Source row(Source o, unsigned n) { return o.index += static_cast<uint16_t>(n), o; }
    std::string dot(const Source& a, const Source& b, uint8_t mask) {
        const bool guarded = product(a, b, mask).guarded;
        if (guarded) need(kDotZ);
        return std::format("{}({}, {})", guarded ? "dotz" : "dot", source(a, mask).text, source(b, mask).text);
    }
    static Size sum(Size a, Size b) { return a == Size::Ordinary && b == Size::Ordinary ? Size::Ordinary : Size::Infinite; }

    // ---- instructions -------------------------------------------------------------------------------
    // vecN of the parts whose bit is set.
    static Expr compose(uint8_t mask, const std::array<std::string, 4>& parts) {
        const unsigned count = std::popcount(mask);
        std::string t = count > 1 ? std::format("vec{}(", count) : "";
        for (unsigned n = 0; n < 4; ++n)
            if (mask >> n & 1) t += parts[n] + (count > 1 ? ", " : "");
        if (count > 1) t.replace(t.size() - 2, 2, ")");
        return {t, count > 1 ? Expr::Unary : Expr::Sum};
    }
    static std::string pick(const std::string& vec4_text, uint8_t mask) { return mask == kAll ? vec4_text : vec4_text + "." + kSwizzles[mask]; }
    std::string compare(unsigned control, const Expr& a, const Expr& b, unsigned count) {
        static constexpr const char* kOperators[] = {"", " > ", " == ", " >= ", " < ", " != ", " <= "};
        static constexpr const char* kFunctions[] = {"", "greaterThan", "equal", "greaterThanEqual", "lessThan", "notEqual", "lessThanEqual"};
        if (count == 1) return a.text + kOperators[control] + b.text;
        return std::format("{}({}, {})", kFunctions[control], a.text, b.text);
    }
    std::string condition(const Source& o) {
        const bool inverse = o.modifier == Mod::Not;
        if (o.type == Reg::Predicate) return std::format("{}p0.{}", inverse ? "!" : "", kLetters[o.component(0)]);
        if (const auto b = booleans.find(o.index); b != booleans.end()) return b->second != inverse ? "true" : "false";
        return std::format("({}.x >> {} & 1u) {} 0u", s.vertex ? "vb" : "pb", o.index, inverse ? "==" : "!=");
    }
    std::string choose(const Expr& yes, const Expr& no, const std::string& condition, bool scalar) {
        if (scalar) return std::format("{} ? {} : {}", condition, yes.text, no.text);
        return std::format("mix({}, {}, {})", no.text, yes.text, condition);
    }

    Computed arithmetic(const Instruction& i, uint8_t mask);
    Computed texture(const Instruction& i, uint8_t mask);
    std::string sample(unsigned stage, const std::function<std::string(uint8_t)>& at, std::string_view function, const std::string& extra = {}, bool projected = false);
    Computed compute(const Instruction& i, uint8_t mask) { return is_texture_1x(i.op) || i.op == Op::TexLdl || i.op == Op::TexLdd ? texture(i, mask) : arithmetic(i, mask); }

    // ---- statements ---------------------------------------------------------------------------------
    Target target(const Instruction& i) {
        const Dest& d = i.dest;
        const uint8_t lowest = d.mask & -d.mask;
        switch (d.type) {
        case Reg::Temp: return {std::format("r{}", d.index), Kind::Float, d.mask};
        case Reg::Addr: return s.vertex ? Target{"a0", Kind::Int, d.mask} : Target{std::format("t{}", d.index), Kind::Float, d.mask};
        case Reg::RastOut:
            if (d.index == 0) return {"gl_Position", Kind::Float, d.mask};
            return {d.index == 1 ? "oFog.x" : "gl_PointSize", Kind::Float, lowest, true};
        case Reg::AttrOut: return {std::format("oD{}", d.index), Kind::Float, d.mask};
        case Reg::Output:
            if (s.major < 3) return {std::format("oT{}", d.index), Kind::Float, d.mask};
            if (d.relative.used) return {std::format("o[clamp({}, 0, 11)]", relative_index(d.relative, d.index)), Kind::Float, d.mask};
            return {element('o', d.index, relative_outputs), Kind::Float, d.mask};
        case Reg::ColorOut: return {std::format("oC{}", d.index), Kind::Float, d.mask};
        case Reg::DepthOut: return {"gl_FragDepth", Kind::Float, lowest, true};
        case Reg::Predicate: return {"p0", Kind::Bool, d.mask};
        default: fail("destination cannot be written"); return {};
        }
    }
    struct Statement { std::string type, left, right; uint8_t mask = 0; int slot = -1; bool predicated = false; std::string predicate; bool blend = false; Values known; };
    Statement statement(const Instruction& i);
    void commit(const Statement& a);
    void write(const Statement& a, bool may_declare);
    void execute(const Instruction& i) {
        const Statement a = statement(i);
        write(a, true);
        commit(a);
    }
    void execute_pair(const Instruction& a, const Instruction& b);
    bool control(const Instruction& i);
    bool walk();
    bool check_calls();
    void plan_registers();

    void vertex_epilogue(std::string& prologue);
    void pixel_epilogue();
    std::string header();
    std::vector<char> nesting;                 // i if, e else, l loop, r rep
    std::vector<unsigned> loop_numbers;
};

Computed Translator::arithmetic(const Instruction& i, uint8_t mask) {
    const auto& o = i.source;
    const unsigned count = std::popcount(mask);
    Computed r;
    Interval range_all;                        // of every written component
    Size size_all = Size::Ordinary;
    auto R = [&](unsigned n) { return range(o[n], mask); };
    auto S = [&](unsigned n, uint8_t m) { return size(o[n], m); };
    auto scalar_call = [&](const char* function, unsigned helper) {
        need(helper);
        r.scalar = true;
        r.value = {std::format("{}({})", function, source(o[0], kScalar).text)};
    };
    bool keep = false;
    switch (i.op) {
    case Op::Mov: case Op::MovA:
        r.value = source(o[0], mask);
        for (unsigned n = 0; n < 4; ++n)
            if (mask >> n & 1) r.known[n] = known(o[0], n);
        keep = true;
        break;
    case Op::Add: case Op::Sub: {
        const bool ua = uniform(o[0], mask), ub = uniform(o[1], mask);
        const Expr a = source(o[0], mask, !ub), b = source(o[1], mask, true || ua);
        r.value = i.op == Op::Add ? a + b : a - b;
        range_all = i.op == Op::Add ? R(0) + R(1) : R(0) - R(1);
        size_all = sum(S(0, mask), S(1, mask));
        break;
    }
    case Op::Mul:
        r.value = multiply(o[0], o[1], mask, false);
        range_all = R(0) * R(1), size_all = product(o[0], o[1], mask).size;
        break;
    case Op::Mad: {
        const bool guarded = product(o[0], o[1], mask).guarded, uniform_sum = uniform(o[2], mask);
        r.value = multiply(o[0], o[1], mask, !uniform_sum) + source(o[2], mask, guarded || !uniform(o[0], mask) || !uniform(o[1], mask));
        range_all = R(0) * R(1) + R(2), size_all = sum(product(o[0], o[1], mask).size, S(2, mask));
        break;
    }
    case Op::Rcp: {
        scalar_call("rcp", kRcp);
        size_all = known(o[0], 3).root_of && !flow ? Size::Ordinary : Size::Huge; // 1 / rsq(x) = sqrt(x)
        break;
    }
    case Op::Rsq: {
        scalar_call("rsq", kRsq);
        const Value x = known(o[0], 3);
        for (Value& v : r.known) v.root_of = x.id, v.square_of = x.square_of;
        size_all = Size::Huge;
        break;
    }
    case Op::Dp3: case Op::Dp4: {
        const uint8_t m = i.op == Op::Dp3 ? 7 : 15;
        r.value = {dot(o[0], o[1], m)}, r.scalar = true;
        const Interval p = range(o[0], m) * range(o[1], m);
        range_all = i.op == Op::Dp3 ? p + p + p : p + p + p + p;
        size_all = product(o[0], o[1], m).size;
        std::array<uint32_t, 4> ids{};
        bool same = true;
        for (unsigned n = 0; n < 4; ++n)
            if (m >> n & 1) {
                const Value a = known(o[0], n), b = known(o[1], n);
                ids[n] = a.id;
                same &= a.id && a.id == b.id;
            }
        if (same) for (Value& v : r.known) v.square_of = ids;
        break;
    }
    case Op::Min: case Op::Max:
        r.value = {std::format("{}({}, {})", i.op == Op::Min ? "min" : "max", source(o[0], mask).text, source(o[1], mask, true).text)};
        size_all = std::max(S(0, mask), S(1, mask));
        break;
    case Op::Slt: case Op::Sge: {
        const std::string c = compare(i.op == Op::Slt ? 4 : 3, source(o[0], mask), source(o[1], mask), count);
        r.value = {count == 1 ? std::format("{} ? 1.0 : 0.0", c) : std::format("vec{}({})", count, c), count == 1 ? Expr::Sum : Expr::Unary};
        break;
    }
    case Op::Exp:
        need(kLargest);
        r.value = {std::format("min(exp2({}), LARGEST)", source(o[0], kScalar).text)}, r.scalar = true;
        size_all = Size::Huge;
        break;
    case Op::Log: scalar_call("log2z", kLog); size_all = Size::Huge; break;
    case Op::ExpP: {
        const std::string x = source(o[0], kScalar).text;
        need(kLargest);
        size_all = Size::Huge;
        if (s.major >= 2) r.value = {std::format("min(exp2({}), LARGEST)", x)}, r.scalar = true;
        else r.value = compose(mask, {std::format("min(exp2(floor({})), LARGEST)", x), std::format("fract({})", x), std::format("min(exp2({}), LARGEST)", x), "1.0"});
        if (s.major < 2 && !(mask & 5)) size_all = Size::Ordinary;
        break;
    }
    case Op::LogP:
        size_all = Size::Huge;
        if (s.major >= 2) scalar_call("log2z", kLog);
        else need(kLogP), r.value = {pick(std::format("logp({})", source(o[0], kScalar).text), mask)};
        break;
    case Op::Lit:
        need(kLit);
        r.value = {pick(std::format("lit({})", source(o[0], kAll).text), mask)};
        size_all = Size::Huge;
        break;
    case Op::Dst: {
        const Product y = product(o[0], o[1], 2);
        if (y.guarded) need(kMulZ);
        const std::string p = mask & 2 ? y.guarded ? std::format("mulz({}, {})", source(o[0], 2).text, source(o[1], 2).text) : (source(o[0], 2) * source(o[1], 2)).text : "";
        r.value = compose(mask, {"1.0", p, mask & 4 ? source(o[0], 4).text : "", mask & 8 ? source(o[1], 8).text : ""});
        r.known[1].size = y.size, r.known[2].size = S(0, 4), r.known[3].size = S(1, 8);
        keep = true;
        break;
    }
    case Op::Lrp: {
        const Interval t = R(0);
        range_all = inside(t, {0, 1}) ? hull(R(1), R(2)) : t * R(1) + (Interval{1, 1} - t) * R(2);
        size_all = sum(S(0, mask), sum(S(1, mask), S(2, mask)));
        const Expr a = source(o[0], mask), b = source(o[1], mask), c = source(o[2], mask);
        if (size_all == Size::Ordinary) r.value = {std::format("mix({}, {}, {})", c.text, b.text, source(o[0], mask, true).text)};
        else {
            need(kMulZ);
            r.value = Expr{std::format("mulz({}, {})", a.text, (b - c).text)} + c;
        }
        break;
    }
    case Op::Frc: r.value = {std::format("fract({})", source(o[0], mask).text)}; break;
    case Op::M4x4: case Op::M4x3: case Op::M3x4: case Op::M3x3: case Op::M3x2: {
        const uint8_t m = i.op == Op::M4x4 || i.op == Op::M4x3 ? 15 : 7;
        std::array<std::string, 4> parts;
        for (unsigned n = 0; n < 4; ++n) {
            if (!(mask >> n & 1)) continue;
            parts[n] = dot(o[0], row(o[1], n), m);
            size_all = std::max(size_all, product(o[0], row(o[1], n), m).size);
        }
        r.value = compose(mask, parts);
        break;
    }
    case Op::Pow:
        need(kPow);
        r.value = {std::format("power({}, {})", source(o[0], kScalar).text, source(o[1], kScalar).text)}, r.scalar = true;
        size_all = Size::Huge;
        break;
    case Op::Crs: {
        const bool guarded = sum(S(0, 7), S(1, 7)) != Size::Ordinary;
        if (guarded) need(kCrossZ), size_all = Size::Infinite;
        r.value = {std::format("{}({}, {}){}{}", guarded ? "crossz" : "cross", source(o[0], 7).text, source(o[1], 7).text, mask == 7 ? "" : ".", mask == 7 ? "" : kSwizzles[mask])};
        break;
    }
    case Op::Sgn: r.value = {std::format("sign({})", source(o[0], mask).text)}; break;
    case Op::Abs:
        r.value = {std::format("abs({})", source(o[0], mask).text)};
        size_all = S(0, mask);
        break;
    case Op::Nrm:
        need(kRsq);
        r.value = source(o[0], mask) * Expr{std::format("rsq({})", dot(o[0], o[0], 7))};
        if (mask & 8 || S(0, mask) != Size::Ordinary) size_all = Size::Infinite;
        break;
    case Op::SinCos: {
        const std::string x = source(o[0], kScalar).text;
        r.value = compose(mask, {std::format("cos({})", x), std::format("sin({})", x), "", ""});
        break;
    }
    case Op::Cnd: case Op::Cmp: {
        range_all = hull(R(1), R(2)), size_all = std::max(S(1, mask), S(2, mask));
        const bool single = uniform(o[0], mask);
        const Expr limit{i.op == Op::Cnd ? "0.5" : "0.0"};
        const uint8_t m = single ? mask & -mask : mask;
        const std::string c = compare(i.op == Op::Cnd ? 1 : 3, source(o[0], m), single ? limit : Expr{vector(count, limit.text)}, std::popcount(m));
        r.value = {choose(source(o[1], mask), source(o[2], mask), c, single), Expr::Sum};
        break;
    }
    case Op::Bem: {
        uses_draw = true;
        const Expr matrix{std::format("draw.bump_matrix[{}]", i.dest.index)};
        const Expr a = source(o[0], 3), x = source(o[1], 1), y = source(o[1], 2);
        r.value = a + Expr{matrix.text + ".xy"} * x + Expr{matrix.text + ".zw"} * y;
        if (mask != 3) r.value = {std::format("({}).{}", r.value.text, kSwizzles[mask])};
        break;
    }
    case Op::Dp2Add:
        r.value = Expr{dot(o[0], o[1], 3)} + source(o[2], kScalar), r.scalar = true;
        size_all = sum(product(o[0], o[1], 3).size, S(2, kScalar));
        break;
    case Op::Dsx: r.value = {std::format("dFdx({})", source(o[0], mask).text)}; break;
    case Op::Dsy: r.value = {std::format("dFdy({})", source(o[0], mask).text)}; break;
    case Op::SetP: r.value = {compare(i.control & 7, source(o[0], mask), source(o[1], mask), count), Expr::Sum}; break;
    case Op::TexDepth: {
        // r5: depth in r, divisor in g
        const std::string name = std::format("r{}", i.dest.index);
        r.value = {std::format("{0}.y == 0.0 ? 1.0 : clamp({0}.x / {0}.y, 0.0, 1.0)", name), Expr::Sum}, r.scalar = true;
        break;
    }
    default: fail(std::format("{} is not supported", name(i.op))); break;
    }
    if (!keep)
        for (Value& v : r.known) v.range = range_all, v.size = size_all;
    return r;
}

std::string Translator::sample(unsigned stage, const std::function<std::string(uint8_t)>& at, std::string_view function, const std::string& extra, bool projected) {
    samplers_used |= 1u << stage;
    const unsigned dims = dimension(stage);
    const bool shadow = !s.vertex && !dims && key.shadow >> stage & 1;
    projected &= dims != 1; // the length of a cube direction does not matter
    const std::string where = at(projected ? kAll : dims || shadow ? 7 : 3);
    const std::string text = std::format("{}{}({}{}, {}{})", function, projected ? "Proj" : "", s.vertex ? "vs" : "s", stage, where, extra);
    return shadow ? "vec4(" + text + ")" : text;
}

Computed Translator::texture(const Instruction& i, uint8_t mask) {
    Computed r;
    const auto& o = i.source;
    if (s.major >= 2) {
        const unsigned stage = o[1].index;
        auto at = [&](uint8_t m) { return source(o[0], m).text; };
        std::string t;
        if (i.op == Op::TexLdl) t = sample(stage, at, "textureLod", ", " + source(o[0], 8).text);
        else if (i.op == Op::TexLdd) {
            const uint8_t m = dimension(stage) ? 7 : 3;
            t = sample(stage, at, "textureGrad", std::format(", {}, {}", source(o[2], m).text, source(o[3], m).text));
        } else if (s.vertex) t = sample(stage, at, "textureLod", ", 0.0");
        else if (i.control == kBias) t = sample(stage, at, "texture", ", " + source(o[0], 8).text);
        else t = sample(stage, at, "texture", {}, i.control == kProject);
        Source swizzle; // the sampler operand can carry one
        swizzle.swizzle = o[1].swizzle;
        if (mask != kAll || o[1].swizzle != kNoSwizzle) {
            t += '.';
            for (unsigned n = 0; n < 4; ++n)
                if (mask >> n & 1) t += kLetters[swizzle.component(n)];
        }
        r.value = {t};
        return r;
    }
    const unsigned stage = i.dest.index;
    if (s.minor == 4) {
        if (i.op == Op::TexCoord) r.value = source(o[0], mask);
        else {
            r.value = {pick(sample(stage, [&](uint8_t m) { return source(o[0], m).text; }, "texture"), mask)};
            for (Value& v : r.known) v.range = {-1, 1};
        }
        return r;
    }
    auto coords = [&](uint8_t m) { return coordinate(stage) + (m == kAll ? "" : std::string(".") + kSwizzles[m]); };
    auto dot3 = [&] { return std::format("dot({}, {})", coords(7), source(o[0], 7).text); };
    auto padded = [&](unsigned n) { // rows computed by the texm3x*pad instructions before this one
        if (stage < n || (rows >> (stage - n) & ((1u << n) - 1)) != (1u << n) - 1) fail(std::format("{} without its pad instructions", name(i.op)));
        std::string t;
        for (unsigned k = n; k > 0; --k) t += std::format("row{}, ", stage - std::min(k, stage));
        return t;
    };
    const Interval color{-1, 1}; // unsigned or signed normalised textures
    Interval range = color;
    std::string t;
    switch (i.op) {
    case Op::TexCoord: t = std::format("vec4(clamp({}, 0.0, 1.0), 1.0)", coords(7)), range = {0, 1}; break;
    case Op::Tex: t = sample(stage, coords, "texture", {}, key.projected >> stage & 1); break;
    case Op::TexBem: case Op::TexBemL: {
        uses_draw = true;
        const std::string base = key.projected >> stage & 1 ? std::format("{0}.xy / {0}.w", coordinate(stage)) : coords(3);
        const std::string xy = std::format("{0} + draw.bump_matrix[{1}].xy * {2} + draw.bump_matrix[{1}].zw * {3}", base, stage, source(o[0], 1).text, source(o[0], 2).text);
        t = sample(stage, [&](uint8_t m) { return m == 3 ? xy : std::format("vec3({}, {})", xy, coords(4)); }, "texture");
        if (i.op == Op::TexBemL) t += std::format(" * clamp({0} * draw.bump_luminance[{1}].x + draw.bump_luminance[{1}].y, 0.0, 1.0)", source(o[0], 4).text, stage);
        break;
    }
    case Op::TexReg2AR: case Op::TexReg2GB: case Op::TexReg2RGB: {
        Source c = o[0];
        const uint8_t x = c.component(i.op == Op::TexReg2AR ? 3 : i.op == Op::TexReg2GB ? 1 : 0), y = c.component(i.op == Op::TexReg2AR ? 0 : i.op == Op::TexReg2GB ? 2 : 1);
        c.swizzle = static_cast<uint8_t>(x | y << 2 | c.component(2) << 4 | c.component(3) << 6);
        t = sample(stage, [&](uint8_t m) { return source(c, m).text; }, "texture");
        break;
    }
    case Op::TexM3x2Tex: {
        const std::string xy = std::format("{}{}", padded(1), dot3());
        t = sample(stage, [&](uint8_t m) { return m == 3 ? std::format("vec2({})", xy) : std::format("vec3({}, 0.0)", xy); }, "texture");
        break;
    }
    case Op::TexM3x3Tex: {
        const std::string xyz = std::format("{}{}", padded(2), dot3());
        t = sample(stage, [&](uint8_t m) { return std::format("vec3({}){}", xyz, m == 3 ? ".xy" : ""); }, "texture");
        break;
    }
    case Op::TexM3x3Spec: case Op::TexM3x3VSpec: {
        const std::string before = padded(2);
        const std::string eye = i.op == Op::TexM3x3Spec ? source(o[1], 7).text
                                                        : std::format("vec3({}.w, {}.w, {}.w)", coordinate(stage - std::min(2u, stage)), coordinate(stage - std::min(1u, stage)), coordinate(stage));
        line(std::format("vec3 normal{} = vec3({}{});", stage, before, dot3()));
        line(std::format("vec3 eye{} = {};", stage, eye));
        // 2 (N.E / N.N) N - E
        const std::string reflected = std::format("2.0 * dot(normal{0}, eye{0}) / dot(normal{0}, normal{0}) * normal{0} - eye{0}", stage);
        t = sample(stage, [&](uint8_t m) { return m == 3 ? "(" + reflected + ").xy" : reflected; }, "texture");
        break;
    }
    case Op::TexM3x3: t = std::format("vec4({}{}, 1.0)", padded(2), dot3()), range = {}; break;
    case Op::TexDp3Tex: t = sample(stage, [&](uint8_t m) { return std::format("vec{}({}, 0.0{})", m == 3 ? 2 : 3, dot3(), m == 3 ? "" : ", 0.0"); }, "texture"); break;
    case Op::TexDp3: t = std::format("vec4({})", dot3()), range = {}; break;
    default: fail(std::format("{} is not supported", name(i.op))); break;
    }
    r.value = {t, i.op == Op::TexBemL ? Expr::Product : Expr::Unary};
    if (mask != kAll) r.value = {(r.value.rank == Expr::Unary ? t : "(" + t + ")") + "." + kSwizzles[mask]};
    for (Value& v : r.known) v.range = range;
    return r;
}

Translator::Statement Translator::statement(const Instruction& i) {
    const Target d = target(i);
    Computed r = compute(i, d.mask);
    const unsigned count = std::popcount(d.mask);
    Expr e = std::move(r.value);
    bool changed = false;                      // the value is no longer the one of the source register
    if (i.dest.shift) {
        const double factor = std::ldexp(1.0, i.dest.shift);
        e = Expr{number(static_cast<float>(factor))} * e;
        for (Value& v : r.known) v.range = v.range * Interval{factor, factor};
        changed = true;
    }
    const bool color = s.vertex && i.dest.type == Reg::AttrOut, fog = i.dest.type == Reg::RastOut && i.dest.index == 1;
    if (i.dest.saturate || color || fog) {
        e = saturate(e);
        for (Value& v : r.known) v.range = {std::clamp(v.range.lo, 0.0, 1.0), std::clamp(v.range.hi, 0.0, 1.0)}, v.size = Size::Ordinary;
        changed = true;
    } else if (old_pixel() && !is_texture_1x(i.op)) {
        bool wide = false;
        for (unsigned n = 0; n < 4; ++n) wide |= d.mask >> n & 1 && !inside(r.known[n].range, {-8, 8});
        if (wide) {
            e = {"clamp(" + e.text + ", -8.0, 8.0)"};
            for (Value& v : r.known) v.range = {std::clamp(v.range.lo, -8.0, 8.0), std::clamp(v.range.hi, -8.0, 8.0)};
            changed = true;
        }
    }
    if (d.kind == Kind::Int) {
        // mov in 1.1 rounds down, later versions round to the nearest integer
        const Expr rounded = s.major == 1 ? e : e + Expr{"0.5"};
        e = {std::format("{}(floor({}))", count == 1 ? "int" : std::format("ivec{}", count), rounded.text)};
    }
    if (d.name == "gl_PointSize") e = e * Expr{"draw.viewport_depth.z"}, uses_draw = true;

    Statement a;
    a.type = count == 1 ? d.kind == Kind::Int ? "int" : d.kind == Kind::Bool ? "bool" : "float"
                        : std::format("{}vec{}", d.kind == Kind::Int ? "i" : d.kind == Kind::Bool ? "b" : "", count);
    a.left = d.name;
    if (!d.single && d.mask != kAll) a.left += std::string(".") + kSwizzles[d.mask];
    a.right = r.scalar && count > 1 ? std::format("{}({})", a.type, e.text) : e.text;
    a.mask = d.mask;
    a.slot = slot(i.dest.type, i.dest.index);
    if (i.op == Op::TexDepth) a.left = "gl_FragDepth", a.right = e.text, a.slot = -1;
    a.known = r.known;
    const bool copied = !changed && i.op == Op::Mov;
    for (Value& v : a.known) {
        if (!copied || !v.id) v.id = next_id++;
        if (changed) v.root_of = 0, v.square_of = {};
    }
    if (i.predicated) {
        a.predicated = true;
        const Source& p = i.predicate;
        const bool same = std::ranges::all_of(std::array{0u, 1u, 2u, 3u}, [&](unsigned n) { return !(d.mask >> n & 1) || p.component(n) == p.component(std::countr_zero(d.mask)); });
        std::string bits = "p0.";
        for (unsigned n = 0; n < 4; ++n)
            if (d.mask >> n & 1 && (!same || n == static_cast<unsigned>(std::countr_zero(d.mask)))) bits += kLetters[p.component(n)];
        a.blend = !same;
        a.predicate = p.modifier != Mod::Not ? bits : same ? "!" + bits : "not(" + bits + ")";
    }
    return a;
}

void Translator::write(const Statement& a, bool may_declare) {
    if (a.blend) return line(std::format("{0} = mix({0}, {1}, {2});", a.left, a.right, a.predicate));
    const bool declares = may_declare && a.slot >= 0 && !declared[a.slot] && declare_at_write[a.slot];
    if (declares) declared[a.slot] = true;
    line(std::format("{}{}{} = {};", a.predicated ? "if (" + a.predicate + ") " : "", declares ? "vec4 " : "", a.left, a.right));
}

void Translator::commit(const Statement& a) {
    if (a.slot < 0) return;
    for (unsigned n = 0; n < 4; ++n) {
        if (!(a.mask >> n & 1)) continue;
        Value& v = values[a.slot][n];
        if (!a.predicated) v = a.known[n];
        else v = {hull(v.range, a.known[n].range), std::max(v.size, a.known[n].size), next_id++, 0, {}};
    }
}

// Both halves of a pair read the values from before the pair.
void Translator::execute_pair(const Instruction& first, const Instruction& second) {
    const Statement a = statement(first), b = statement(second);
    auto disturbs = [&](const Instruction& writer, const Instruction& reader) {
        const int w = slot(writer.dest.type, writer.dest.index);
        for (unsigned n = 0; n < reader.source_count; ++n)
            if (w >= 0 && slot(reader.source[n].type, reader.source[n].index) == w && through_swizzle(reader.source[n], components_read(s, reader, n)) & writer.dest.mask) return true;
        return false;
    };
    if (!disturbs(first, second)) write(a, false), write(b, false);
    else if (!disturbs(second, first) && !(a.slot == b.slot && a.mask & b.mask)) write(b, false), write(a, false);
    else {
        line(std::format("{} pair{} = {};", b.type, pairs, b.right));
        write(a, false);
        line(std::format("{} = pair{};", b.left, pairs++));
    }
    commit(a), commit(b);
}

// ---- flow control -----------------------------------------------------------------------------------
bool Translator::check_calls() {
    std::map<unsigned, size_t> places;
    for (size_t n = 0; n < s.code.size(); ++n)
        if (s.code[n].op == Op::Label && !places.emplace(s.code[n].source[0].index, n).second) return fail("label defined twice");
    labels = !places.empty();
    // Calls lead forwards, which rules out recursion. Direct3D allows four levels.
    std::map<unsigned, unsigned> level;
    unsigned current = 0;
    for (size_t n = s.code.size(); n-- > 0;) {
        const Instruction& i = s.code[n];
        if (i.op == Op::Label) level[i.source[0].index] = current, current = 0;
        if (i.op != Op::Call && i.op != Op::CallNz) continue;
        const auto to = places.find(i.source[0].index);
        if (to == places.end() || to->second < n) return fail("call of an unknown or earlier label");
        current = std::max(current, level[i.source[0].index] + 1);
        if (current > 4) return fail("calls nested too deeply");
    }
    return true;
}

bool Translator::control(const Instruction& i) {
    auto open = [&](char kind) {
        nesting.push_back(kind), ++depth;
        return nesting.size() <= 24 || fail("blocks nested too deeply");
    };
    auto close = [&](std::string_view kinds) {
        if (nesting.empty() || kinds.find(nesting.back()) == kinds.npos) return fail(std::format("{} without beginning", name(i.op)));
        nesting.pop_back(), --depth;
        return true;
    };
    auto integer = [&](const Source& o, unsigned n) {
        if (const auto d = integers.find(o.index); d != integers.end()) return std::to_string(static_cast<int32_t>(d->second[n]));
        return std::format("{}[{}].{}", s.vertex ? "vi" : "pi", o.index, kLetters[n]);
    };
    const auto& o = i.source;
    switch (i.op) {
    case Op::If: line(std::format("if ({}) {{", condition(o[0]))); return open('i');
    case Op::IfC: line(std::format("if ({}) {{", compare(i.control & 7, source(o[0], 1), source(o[1], 1), 1))); return open('i');
    case Op::Else:
        if (!close("i")) return false;
        line("} else {");
        return open('e');
    case Op::EndIf:
        if (!close("ie")) return false;
        line("}");
        return true;
    case Op::Rep: case Op::Loop: {
        if (std::ranges::count_if(nesting, [](char c) { return c == 'l' || c == 'r'; }) >= 4) return fail("loops nested too deeply");
        const unsigned n = loops++;
        if (i.op == Op::Rep) {
            line(std::format("for (int n{0} = 0; n{0} < min({1}, 255); ++n{0}) {{", n, integer(o[0], 0)));
            return open('r');
        }
        const std::string step = integer(o[1], 2);
        line(std::format("int outer{} = aL;", n));
        line(std::format("aL = {};", integer(o[1], 1)));
        line(std::format("for (int n{0} = 0; n{0} < min({1}, 255); ++n{0}, aL += {2}) {{", n, integer(o[1], 0), step));
        loop_numbers.push_back(n);
        return open('l');
    }
    case Op::EndRep:
        if (!close("r")) return false;
        line("}");
        return true;
    case Op::EndLoop:
        if (!close("l")) return false;
        line("}");
        line(std::format("aL = outer{};", loop_numbers.back()));
        loop_numbers.pop_back();
        return true;
    case Op::Break: case Op::BreakC: case Op::BreakP:
        if (std::ranges::none_of(nesting, [](char c) { return c == 'l' || c == 'r'; })) return fail("break outside a loop");
        if (i.op == Op::Break) line(i.predicated ? std::format("if ({}) break;", condition(i.predicate)) : "break;");
        else line(std::format("if ({}) break;", i.op == Op::BreakP ? condition(o[0]) : compare(i.control & 7, source(o[0], 1), source(o[1], 1), 1)));
        return true;
    case Op::Call: line(std::format("l{}();", o[0].index)); return true;
    case Op::CallNz: line(std::format("if ({}) l{}();", condition(o[1]), o[0].index)); return true;
    default: return fail("unexpected flow control");
    }
}

bool Translator::walk() {
    bool ended = false, in_main = true;
    unsigned label = 0;
    std::vector<std::string> functions;
    auto finish = [&] {
        if (!nesting.empty()) return fail("block without end");
        if (in_main) main_body = std::move(body);
        else functions.push_back(std::format("void l{}() {{\n{}}}\n\n", label, body));
        body.clear();
        return true;
    };
    for (size_t n = 0; n < s.code.size() && error.empty(); ++n) {
        const Instruction& i = s.code[n];
        switch (i.op) {
        case Op::Dcl: case Op::Def: case Op::DefI: case Op::DefB: case Op::Phase: continue;
        case Op::Label:
            if (!finish()) return false;
            in_main = ended = false, label = i.source[0].index;
            continue;
        case Op::Ret:
            if (!ended && !nesting.empty()) return fail("ret inside a block");
            ended = true;
            continue;
        case Op::TexKill: {
            if (ended) continue;
            uses_kill = true;
            Source o;
            o.type = i.dest.type, o.index = i.dest.index;
            const uint8_t mask = s.major == 1 ? 7 : i.dest.mask;
            const std::string x = old_pixel() ? coordinate(i.dest.index) + ".xyz" : source(o, mask).text;
            const std::string test = std::popcount(mask) == 1 ? x + " < 0.0" : std::format("any(lessThan({}, {}))", x, vector(std::popcount(mask), "0.0"));
            line(std::format("if ({}{}) killed = true;", i.predicated ? condition(i.predicate) + " && " : "", test));
            continue;
        }
        case Op::TexM3x2Pad: case Op::TexM3x3Pad:
            if (rows >> i.dest.index & 1) return fail("texture register written twice");
            rows |= 1u << i.dest.index;
            line(std::format("float row{} = dot({}.xyz, {});", i.dest.index, coordinate(i.dest.index), source(i.source[0], 7).text));
            continue;
        case Op::TexM3x2Depth: {
            const unsigned stage = i.dest.index;
            if (!stage || !(rows >> (stage - 1) & 1)) return fail("texm3x2depth without its pad instruction");
            if (rows >> (16 + stage) & 1) return fail("texture register written twice");
            rows |= 0x10000u << stage;
            line(std::format("float divisor{} = dot({}.xyz, {});", stage, coordinate(stage), source(i.source[0], 7).text));
            line(std::format("gl_FragDepth = divisor{0} == 0.0 ? 1.0 : clamp(row{1} / divisor{0}, 0.0, 1.0);", stage, stage - 1));
            continue;
        }
        case Op::TexM3x3Spec: case Op::TexM3x3VSpec:
            if (rows >> (16 + i.dest.index) & 1) return fail("texture register written twice");
            rows |= 0x10000u << i.dest.index;
            break;
        default: break;
        }
        if (ended) continue;
        if (is_flow(i.op)) {
            if (!control(i)) return false;
        } else if (n + 1 < s.code.size() && s.code[n + 1].coissue && !is_texture_1x(i.op) && !is_texture_1x(s.code[n + 1].op) && s.code[n + 1].has_dest && s.code[n + 1].op != Op::Def)
            execute_pair(i, s.code[n + 1]), ++n;
        else execute(i);
    }
    if (!error.empty() || !finish()) return false;
    for (const std::string& f : functions) subroutines.insert(0, f);
    return true;
}

// Declares temporaries: at their first write when that writes everything, else in front, with zeros when they are read too early.
void Translator::plan_registers() {
    std::array<uint8_t, kRegisters> written{};
    std::array<bool, kRegisters> used{}, early{}, whole{};
    auto read = [&](const Instruction& i) {
        for (unsigned n = 0; n < i.source_count; ++n) {
            const unsigned count = n == 1 && matrix_rows(i.op) ? matrix_rows(i.op) : 1;
            const uint8_t wanted = through_swizzle(i.source[n], components_read(s, i, n));
            for (unsigned k = 0; k < count; ++k)
                if (const int r = slot(i.source[n].type, i.source[n].index + k); r >= 0 && wanted) used[r] = true, early[r] |= (wanted & ~written[r]) != 0;
        }
        if ((i.op == Op::TexKill && !old_pixel()) || i.op == Op::TexDepth)
            if (const int r = slot(i.dest.type, i.dest.index); r >= 0) used[r] = true, early[r] |= written[r] != kAll;
    };
    auto wrote = [&](const Instruction& i, bool pair) {
        if (!i.has_dest || i.op == Op::TexKill || i.op == Op::TexDepth || i.op == Op::TexM3x2Pad || i.op == Op::TexM3x3Pad || i.op == Op::TexM3x2Depth) return;
        const int r = slot(i.dest.type, i.dest.index);
        if (r < 0) return;
        if (!used[r]) whole[r] = i.dest.mask == kAll && !i.predicated && !pair;
        used[r] = true;
        early[r] |= i.predicated;
        written[r] |= i.dest.mask;
    };
    for (size_t n = 0; n < s.code.size(); ++n) {
        const Instruction& i = s.code[n];
        if (i.op == Op::Dcl || i.op == Op::Def || i.op == Op::DefI || i.op == Op::DefB) continue;
        const bool pair = n + 1 < s.code.size() && s.code[n + 1].coissue;
        read(i);
        if (pair) read(s.code[n + 1]);
        wrote(i, pair || i.coissue);
    }
    if (pixel1()) used[0] = true, early[0] |= written[0] != kAll;
    for (unsigned r = 0; r < kRegisters; ++r) {
        if (!used[r]) continue;
        declare_at_write[r] = whole[r] && !early[r] && !flow;
        if (declare_at_write[r]) continue;
        locals += std::format("vec4 {}{}{};\n", r < 32 ? 'r' : 't', r < 32 ? r : r - 32, early[r] || flow ? " = vec4(0.0)" : "");
        declared[r] = true;
    }
}

// ---- stage interface --------------------------------------------------------------------------------
// Location of a shader model 3 semantic; those outside the common set are numbered from 11 in the order of (usage, index).
unsigned location_of(const Shader& s, Usage usage, unsigned index) {
    if (usage == Usage::Color && index < 2) return index;
    if (usage == Usage::TexCoord && index < 8) return 2 + index;
    if (usage == Usage::Fog && index == 0) return 10;
    unsigned lower = 0;
    std::map<unsigned, bool> seen;
    for (const Instruction& i : s.code) {
        if (i.op != Op::Dcl || i.dest.type != (s.vertex ? Reg::Output : Reg::Input)) continue;
        const bool common = (i.usage == Usage::Color && i.usage_index < 2) || (i.usage == Usage::TexCoord && i.usage_index < 8) || (i.usage == Usage::Fog && !i.usage_index)
                            || (s.vertex && (i.usage == Usage::Position || i.usage == Usage::PointSize) && !i.usage_index);
        const unsigned rank = static_cast<unsigned>(i.usage) << 4 | i.usage_index;
        if (!common && rank < (static_cast<unsigned>(usage) << 4 | index) && seen.emplace(rank, true).second) ++lower;
    }
    return 11 + lower;
}

void Translator::vertex_epilogue(std::string& prologue) {
    std::map<std::string, uint8_t> written; // by every run of the shader
    if (s.major < 3) {
        for (const Instruction& i : s.code) {
            if (!i.has_dest || (i.dest.type != Reg::RastOut && i.dest.type != Reg::AttrOut && i.dest.type != Reg::Output)) continue;
            uint8_t& w = written[target(i).name];
            if (!flow && !i.predicated) w |= i.dest.mask;
        }
    } else {
        for (const Instruction& i : s.code) {
            if (i.op != Op::Dcl || i.dest.type != Reg::Output) continue;
            const std::string from = element('o', i.dest.index, relative_outputs);
            const std::string part = i.dest.mask == kAll || !i.dest.mask ? "" : std::string(".") + kSwizzles[i.dest.mask];
            const uint8_t mask = i.dest.mask ? i.dest.mask : kAll;
            const char first = kLetters[std::countr_zero(mask)];
            if (i.usage == Usage::PointSize && !i.usage_index) {
                line(std::format("gl_PointSize = {}.{} * draw.viewport_depth.z;", from, first));
                written["gl_PointSize"] = kAll;
                continue;
            }
            std::string to;
            const unsigned location = location_of(s, i.usage, i.usage_index);
            if (i.usage == Usage::Position && !i.usage_index) to = "gl_Position";
            else if (location == 10) {
                line(std::format("oFog.x = {}.{};", from, first));
                written["oFog.x"] = kAll;
                continue;
            } else if (location > 15) { fail("too many outputs"); return; }
            else to = location < 2 ? std::format("oD{}", location) : location < 10 ? std::format("oT{}", location - 2) : std::format("oE{}", location);
            if (location > 10 && to[0] == 'o') outputs[location] = to;
            line(std::format("{0}{1} = {2}{1};", to, part, from));
            written[to] |= mask;
        }
    }
    auto start = [&](const std::string& name, const char* unwritten, const char* partial) {
        const auto w = written.find(name);
        if (w == written.end()) prologue += std::format("    {} = {};\n", name, unwritten);
        else if (w->second != kAll) prologue += std::format("    {} = {};\n", name, partial);
    };
    if (auto w = written.find("oFog.x"); w != written.end() && w->second) w->second = kAll;
    if (auto w = written.find("gl_PointSize"); w != written.end() && w->second) w->second = kAll;
    start("gl_Position", "vec4(0.0, 0.0, 0.0, 1.0)", "vec4(0.0, 0.0, 0.0, 1.0)");
    start("gl_PointSize", "draw.viewport_depth.z", "draw.viewport_depth.z");
    start("oD0", "vec4(1.0)", "vec4(1.0)");
    start("oD1", "vec4(0.0)", "vec4(0.0)");
    for (unsigned n = 0; n < 8; ++n) start(std::format("oT{}", n), "vec4(0.0)", "vec4(0.0, 0.0, 0.0, 1.0)"); // w = 1: a projected read stays valid
    for (const auto& [location, name] : outputs) start(name, "vec4(0.0)", "vec4(0.0, 0.0, 0.0, 1.0)");
    start("oFog.x", "1.0", "1.0");
    line("oFog.y = gl_Position.w;");
    if (vertex_key.clip_planes) body += clip_distances("gl_Position");
}

void Translator::pixel_epilogue() {
    if (uses_kill) line("if (killed) discard;");
    if (s.major == 1) {
        const Values& r0 = values[0];
        const bool colour = std::ranges::all_of(r0, [](const Value& v) { return inside(v.range, {0, 1}); });
        line(colour ? "oC0 = r0;" : "oC0 = clamp(r0, 0.0, 1.0);");
    }
    if (!(info.color_outputs & 1)) return;
    if (s.major < 3) line("oC0.rgb = fogged(oC0.rgb);");
    if (key.alpha_test) line("if (!alpha_passes(oC0.a)) discard;");
}

std::string Translator::header() {
    std::string out;
    const char* stage = s.vertex ? "Vs" : "Ps";
    const char prefix = s.vertex ? 'v' : 'p';
    if (info.float_constants) out += std::format("layout(XMN_UBO({}), std140) uniform {}Float {{ vec4 {}c[{}]; }};\n", s.vertex ? 0 : 2, stage, prefix, info.float_constants);
    if (info.int_constants) out += std::format("layout(XMN_UBO({}), std140) uniform {}Int {{ ivec4 {}i[16]; uvec4 {}b; }};\n", s.vertex ? 1 : 3, stage, prefix, prefix);
    if (uses_draw) out += kDrawBlock;
    for (unsigned n = 0; n < 16; ++n) {
        if (!(samplers_used >> n & 1)) continue;
        const unsigned dims = dimension(n);
        const char* type = dims == 1 ? "samplerCube" : dims ? "sampler3D" : !s.vertex && key.shadow >> n & 1 ? "sampler2DShadow" : "sampler2D";
        out += std::format("layout(XMN_TEX({})) uniform {} {}s{};\n", s.vertex ? 16 + n : n, type, s.vertex ? "v" : "", n);
    }
    out += "\n";
    if (s.vertex) {
        for (unsigned n = 0; n < 16; ++n)
            if (inputs_used >> n & 1) out += std::format("layout(location = {0}) in vec4 {1}{0};\n", n, relative_inputs ? "in" : "v");
        const char* flat = vertex_key.flat ? "flat " : "";
        out += std::format("layout(location = 0) {0}out vec4 oD0;\nlayout(location = 1) {0}out vec4 oD1;\n", flat);
        for (unsigned n = 0; n < 8; ++n) out += std::format("layout(location = {}) out vec4 oT{};\n", 2 + n, n);
        out += "layout(location = 10) out vec2 oFog; // factor, view-space depth\n";
        for (const auto& [location, name] : outputs) out += std::format("layout(location = {}) out vec4 {};\n", location, name);
        out += "invariant gl_Position;\n";
        if (vertex_key.clip_planes) out += "out float gl_ClipDistance[6];\n";
    } else {
        for (const auto& [location, declaration] : varyings)
            if (!declaration.empty()) out += std::format("layout(location = {}) {};\n", location, declaration);
        for (unsigned n = 0; n < 4; ++n)
            if (info.color_outputs >> n & 1) out += std::format("layout(location = {0}) out vec4 oC{0};\n", n);
        if (s.major < 3 && info.color_outputs & 1) out += kFogFunction;
        if (key.alpha_test && info.color_outputs & 1) out += kAlphaFunction;
    }
    out += "\n";
    for (const auto& [helper, text] : kHelpers)
        if (helpers & helper) out += text;
    if (relative_constants) {
        out += "vec4 constant(int n) {\n";
        for (const auto& [index, v] : info.immediates)
            out += std::format("    if (n == {}) return vec4({}, {}, {}, {});\n", index, number(v[0]), number(v[1]), number(v[2]), number(v[3]));
        out += std::format("    return uint(n) < {0}u ? {1}c[n] : vec4(0.0);\n}}\n", info.float_constants, prefix);
    }
    if (helpers || relative_constants) out += "\n";
    return out;
}

Result Translator::run() {
    Result result;
    result.info = info;
    for (const Instruction& i : s.code) {
        flow |= is_flow(i.op) && i.op != Op::Ret;
        huge |= i.op == Op::Rcp || i.op == Op::Rsq || i.op == Op::Exp || i.op == Op::ExpP || i.op == Op::Log || i.op == Op::LogP || i.op == Op::Pow || i.op == Op::Lit || i.op == Op::Nrm;
        relative_outputs |= i.has_dest && i.dest.relative.used;
        for (unsigned n = 0; n < i.source_count; ++n) relative_inputs |= i.source[n].type == Reg::Input && i.source[n].relative.used;
        if (i.op == Op::DefI) integers[i.dest.index] = i.immediate;
        if (i.op == Op::DefB) booleans[i.dest.index] = i.immediate[0];
        if (i.op == Op::Dcl && i.dest.type == Reg::Input) inputs_declared |= 1u << i.dest.index;
    }
    for (Values& r : values)
        for (Value& v : r) v.range = {0, 0}, v.id = next_id++; // registers start as zero
    plan_registers();
    if (!check_calls() || !walk()) return result.error = error, result;
    body = std::move(main_body);

    std::string prologue; // statements in front of the shader
    if (s.vertex) {
        vertex_epilogue(prologue);
        uses_draw = true; // gl_PointSize
    } else {
        pixel_epilogue();
        uses_draw |= s.major < 3 || key.alpha_test;
    }
    if (!error.empty()) return result.error = error, result;

    bool predicate = false, address = false, loop = false;
    uint32_t vs_outputs = 0;
    std::array<uint8_t, 4> colors{};
    bool depth_later = false;
    uint32_t misc = 0;
    for (const Instruction& i : s.code) {
        predicate |= i.has_dest && i.dest.type == Reg::Predicate;
        predicate |= i.predicated;
        address |= i.has_dest && s.vertex && i.dest.type == Reg::Addr;
        address |= i.has_dest && i.dest.relative.used && i.dest.relative.type == Reg::Addr;
        loop |= i.op == Op::Loop || (i.has_dest && i.dest.relative.used && i.dest.relative.type == Reg::Loop);
        for (unsigned n = 0; n < i.source_count; ++n) {
            predicate |= i.source[n].type == Reg::Predicate;
            loop |= i.source[n].relative.used && i.source[n].relative.type == Reg::Loop;
            address |= i.source[n].relative.used && i.source[n].relative.type == Reg::Addr;
            if (i.source[n].type == Reg::Misc) misc |= 1u << i.source[n].index;
        }
        if (!i.has_dest) continue;
        if (s.vertex && i.dest.type == Reg::Output) vs_outputs |= 1u << i.dest.index;
        const bool always = !flow && !i.predicated;
        if (i.dest.type == Reg::ColorOut && always) colors[i.dest.index] |= i.dest.mask;
        depth_later |= !always && i.dest.type == Reg::DepthOut;
    }
    for (unsigned n = 0; n < 8; ++n)
        if (constants_used >> n & 1) locals += std::format("vec4 c{0} = clamp(pc[{0}], -1.0, 1.0);\n", n);
    if (predicate) locals += "bvec4 p0 = bvec4(false);\n";
    if (address) locals += "ivec4 a0 = ivec4(0);\n";
    if (loop) locals += "int aL = 0;\n";
    if (uses_kill) locals += "bool killed = false;\n";
    if (misc & 1) locals += "vec4 vPos = vec4(floor(gl_FragCoord.xy), gl_FragCoord.z, 1.0);\n";
    if (misc & 2) locals += "vec4 vFace = vec4(gl_FrontFacing ? 1.0 : -1.0);\n";
    if (s.vertex && s.major == 3) {
        if (relative_outputs) locals += "vec4 o[12];\n", prologue += "    for (int n = 0; n < 12; ++n) o[n] = vec4(0.0);\n";
        else for (unsigned n = 0; n < 12; ++n)
            if (vs_outputs >> n & 1) locals += std::format("vec4 o{} = vec4(0.0);\n", n);
    }
    if (depth_later) prologue += "    gl_FragDepth = gl_FragCoord.z;\n";
    if (!s.vertex && s.major >= 2)
        for (unsigned n = 0; n < 4; ++n)
            if (info.color_outputs >> n & 1 && colors[n] != kAll) prologue += std::format("    oC{} = vec4(0.0);\n", n);
    if (!s.vertex && s.major == 3) {
        // A register can hold several semantics with different masks.
        std::array<unsigned, 16> count{};
        std::map<unsigned, std::string> names;
        for (const Instruction& i : s.code)
            if (i.op == Op::Dcl && i.dest.type == Reg::Input) ++count[i.dest.index];
        for (const Instruction& i : s.code) {
            if (i.op != Op::Dcl || i.dest.type != Reg::Input || (!relative_inputs && !(inputs_used >> i.dest.index & 1))) continue;
            const unsigned location = location_of(s, i.usage, i.usage_index);
            if (location > 15) return result.error = "too many inputs", result;
            const bool fog = location == 10, direct = count[i.dest.index] == 1 && !fog && !relative_inputs && !names.contains(location);
            const std::string name = names.try_emplace(location, direct ? std::format("v{}", i.dest.index) : std::format("in{}", location)).first->second;
            varying(location, (fog ? "vec2 " : "vec4 ") + name, i.dest.centroid);
            if (direct) { count[i.dest.index] = 99; continue; }
            const std::string to = element('v', i.dest.index, relative_inputs);
            const uint8_t mask = i.dest.mask ? i.dest.mask : kAll;
            if (!relative_inputs && count[i.dest.index] < 50) locals += std::format("vec4 {} = vec4(0.0);\n", to), count[i.dest.index] = 50;
            if (count[i.dest.index] == 99) return result.error = "input declared twice", result;
            const std::string part = mask == kAll ? "" : std::string(".") + kSwizzles[mask];
            if (fog) prologue += std::format("    {}.x = {}.x;\n", to, name);
            else prologue += std::format("    {0}{1} = {2}{1};\n", to, part, name);
        }
        if (relative_inputs) locals += "vec4 v[16];\n", prologue.insert(0, "    for (int n = 0; n < 16; ++n) v[n] = vec4(0.0);\n");
    }
    if (s.vertex && relative_inputs) {
        inputs_used = inputs_declared;
        locals += "vec4 v[16];\n";
        for (unsigned n = 0; n < 16; ++n) prologue += inputs_declared >> n & 1 ? std::format("    v[{0}] = in{0};\n", n) : std::format("    v[{}] = vec4(0.0, 0.0, 0.0, 1.0);\n", n);
    }

    std::string& out = result.text;
    out = header();
    if (labels) out += locals + "\n" + subroutines + "void main() {\n";
    else {
        out += "void main() {\n";
        for (size_t at = 0; at < locals.size();) {
            const size_t end = locals.find('\n', at) + 1;
            out.append("    ").append(locals, at, end - at);
            at = end;
        }
    }
    out += prologue + body + "}\n";
    result.info.uses_discard |= key.alpha_test;
    result.ok = true;
    return result;
}

Result translate(std::span<const uint32_t> bytecode, bool vertex, const VertexKey& v, const PixelKey& p) {
    Shader s;
    Result r;
    if (!parse(bytecode, s, r.error)) return r;
    if (s.vertex != vertex) return r.error = vertex ? "not a vertex shader" : "not a pixel shader", r;
    for (Instruction& i : s.code)
        if (i.has_dest) i.dest.mask &= writable(i.op);
    std::erase_if(s.code, [](const Instruction& i) { return i.has_dest && !i.dest.mask && writable(i.op) != kAll; });
    return Translator(s, v, p).run();
}
} // namespace

Result translate_vertex(std::span<const uint32_t> bytecode, const VertexKey& key) { return translate(bytecode, true, key, {}); }
Result translate_pixel(std::span<const uint32_t> bytecode, const PixelKey& key) { return translate(bytecode, false, {}, key); }
} // namespace xmn::shader
