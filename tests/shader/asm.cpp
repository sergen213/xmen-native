#include "asm.h"
#include "shader/bytecode.h"
#include <algorithm>
#include <bit>
#include <cstdlib>
#include <cstring>
#include <map>
#include <optional>
#include <set>
#include <stdexcept>

namespace xmn::shader::test {
namespace {
struct Error : std::runtime_error { using std::runtime_error::runtime_error; };

const std::map<std::string, Op, std::less<>> kNames = {
    {"nop", Op::Nop}, {"mov", Op::Mov}, {"add", Op::Add}, {"sub", Op::Sub}, {"mad", Op::Mad}, {"mul", Op::Mul}, {"rcp", Op::Rcp}, {"rsq", Op::Rsq},
    {"dp3", Op::Dp3}, {"dp4", Op::Dp4}, {"min", Op::Min}, {"max", Op::Max}, {"slt", Op::Slt}, {"sge", Op::Sge}, {"exp", Op::Exp}, {"log", Op::Log},
    {"lit", Op::Lit}, {"dst", Op::Dst}, {"lrp", Op::Lrp}, {"frc", Op::Frc}, {"m4x4", Op::M4x4}, {"m4x3", Op::M4x3}, {"m3x4", Op::M3x4},
    {"m3x3", Op::M3x3}, {"m3x2", Op::M3x2}, {"call", Op::Call}, {"callnz", Op::CallNz}, {"loop", Op::Loop}, {"ret", Op::Ret}, {"endloop", Op::EndLoop},
    {"label", Op::Label}, {"pow", Op::Pow}, {"crs", Op::Crs}, {"sgn", Op::Sgn}, {"abs", Op::Abs}, {"nrm", Op::Nrm}, {"sincos", Op::SinCos},
    {"rep", Op::Rep}, {"endrep", Op::EndRep}, {"if", Op::If}, {"else", Op::Else}, {"endif", Op::EndIf}, {"break", Op::Break}, {"mova", Op::MovA},
    {"defb", Op::DefB}, {"defi", Op::DefI}, {"def", Op::Def}, {"texcoord", Op::TexCoord}, {"texcrd", Op::TexCoord}, {"texkill", Op::TexKill},
    {"tex", Op::Tex}, {"texld", Op::Tex}, {"texldp", Op::Tex}, {"texldb", Op::Tex}, {"texbem", Op::TexBem}, {"texbeml", Op::TexBemL},
    {"texreg2ar", Op::TexReg2AR}, {"texreg2gb", Op::TexReg2GB}, {"texreg2rgb", Op::TexReg2RGB}, {"texm3x2pad", Op::TexM3x2Pad},
    {"texm3x2tex", Op::TexM3x2Tex}, {"texm3x3pad", Op::TexM3x3Pad}, {"texm3x3tex", Op::TexM3x3Tex}, {"texm3x3spec", Op::TexM3x3Spec},
    {"texm3x3vspec", Op::TexM3x3VSpec}, {"expp", Op::ExpP}, {"logp", Op::LogP}, {"cnd", Op::Cnd}, {"texdp3tex", Op::TexDp3Tex},
    {"texm3x2depth", Op::TexM3x2Depth}, {"texdp3", Op::TexDp3}, {"texm3x3", Op::TexM3x3}, {"texdepth", Op::TexDepth}, {"cmp", Op::Cmp},
    {"bem", Op::Bem}, {"dp2add", Op::Dp2Add}, {"dsx", Op::Dsx}, {"dsy", Op::Dsy}, {"texldd", Op::TexLdd}, {"setp", Op::SetP}, {"texldl", Op::TexLdl},
    {"breakp", Op::BreakP}, {"phase", Op::Phase},
};
const std::map<std::string, unsigned, std::less<>> kUsages = {
    {"position", 0}, {"blendweight", 1}, {"blendindices", 2}, {"normal", 3}, {"psize", 4}, {"texcoord", 5}, {"tangent", 6}, {"binormal", 7},
    {"tessfactor", 8}, {"positiont", 9}, {"color", 10}, {"fog", 11}, {"depth", 12}, {"sample", 13},
};
const std::map<std::string, unsigned, std::less<>> kCompare = {{"gt", 1}, {"eq", 2}, {"ge", 3}, {"lt", 4}, {"ne", 5}, {"le", 6}};

bool word(char c) { return std::isalnum(static_cast<unsigned char>(c)) || c == '_'; }
bool space(char c) { return c == ' ' || c == '\t' || c == '\r'; }
std::string trim(std::string_view t) {
    while (!t.empty() && space(t.front())) t.remove_prefix(1);
    while (!t.empty() && space(t.back())) t.remove_suffix(1);
    return std::string(t);
}
bool take(std::string_view& t, std::string_view prefix) {
    if (!t.starts_with(prefix)) return false;
    t.remove_prefix(prefix.size());
    return true;
}
unsigned take_number(std::string_view& t) {
    if (t.empty() || !std::isdigit(static_cast<unsigned char>(t[0]))) throw Error("number expected in \"" + std::string(t) + "\"");
    unsigned v = 0;
    while (!t.empty() && std::isdigit(static_cast<unsigned char>(t[0]))) v = std::min(v * 10 + (t[0] - '0'), 100000u), t.remove_prefix(1);
    return v;
}

class Assembler {
public:
    std::vector<uint32_t> run(std::string_view text) {
        std::string clean;
        for (size_t n = 0; n < text.size();) { // comments; line breaks stay
            if (text[n] == ';' || text.substr(n, 2) == "//") while (n < text.size() && text[n] != '\n') ++n;
            else if (text.substr(n, 2) == "/*") {
                for (n += 2; n < text.size() && text.substr(n, 2) != "*/"; ++n) if (text[n] == '\n') clean += '\n';
                n = std::min(n + 2, text.size());
            } else clean += text[n++];
        }
        for (size_t at = 0; at < clean.size();) {
            const size_t end = std::min(clean.find('\n', at), clean.size());
            ++number;
            std::string l = trim(std::string_view(clean).substr(at, end - at));
            at = end + 1;
            if (l.starts_with("#define")) define(std::string_view(l).substr(7));
            else if (!l.empty() && l[0] != '#') instruction(expand(l, {}));
        }
        if (!version) throw Error("no version");
        out.push_back(0xffff);
        return std::move(out);
    }
    unsigned number = 0;

private:
    std::vector<uint32_t> out;
    std::map<std::string, std::string, std::less<>> macros;
    bool version = false, vertex = false;
    unsigned major = 0, minor = 0;

    void define(std::string_view t) {
        const std::string line = trim(t);
        size_t n = 0;
        while (n < line.size() && word(line[n])) ++n;
        macros[line.substr(0, n)] = trim(std::string_view(line).substr(n));
    }
    std::string expand(std::string_view t, std::set<std::string> active) {
        std::string r;
        for (size_t n = 0; n < t.size();) {
            if (!word(t[n])) { r += t[n++]; continue; }
            size_t end = n;
            while (end < t.size() && word(t[end])) ++end;
            const std::string name(t.substr(n, end - n));
            const auto m = macros.find(name);
            if (m == macros.end() || active.contains(name)) r += name;
            else {
                auto inner = active;
                inner.insert(name);
                r += expand(m->second, inner);
            }
            n = end;
        }
        return r;
    }

    struct Register { Reg type; unsigned index = 0; std::optional<uint32_t> relative; };
    Register take_register(std::string_view& t) {
        static constexpr std::pair<std::string_view, std::pair<Reg, unsigned>> kFixed[] = {
            {"oPos", {Reg::RastOut, 0}}, {"oFog", {Reg::RastOut, 1}}, {"oPts", {Reg::RastOut, 2}}, {"oDepth", {Reg::DepthOut, 0}},
            {"aL", {Reg::Loop, 0}}, {"vPos", {Reg::Misc, 0}}, {"vFace", {Reg::Misc, 1}}};
        for (const auto& [name, r] : kFixed)
            if (take(t, name)) return {r.first, r.second, {}};
        static constexpr std::pair<std::string_view, Reg> kNumbered[] = {
            {"oD", Reg::AttrOut}, {"oT", Reg::Output}, {"oC", Reg::ColorOut}, {"o", Reg::Output}, {"r", Reg::Temp}, {"v", Reg::Input},
            {"c", Reg::Const}, {"a", Reg::Addr}, {"t", Reg::Addr}, {"i", Reg::ConstInt}, {"b", Reg::ConstBool}, {"s", Reg::Sampler},
            {"p", Reg::Predicate}, {"l", Reg::Label}};
        for (const auto& [name, type] : kNumbered) {
            if (!t.starts_with(name)) continue;
            std::string_view rest = t.substr(name.size());
            if (rest.empty() || (!std::isdigit(static_cast<unsigned char>(rest[0])) && rest[0] != '[')) continue;
            Register r{type, 0, {}};
            if (rest[0] != '[') r.index = take_number(rest);
            if (take(rest, "[")) {
                const size_t close = rest.find(']');
                if (close == rest.npos) throw Error("] missing");
                std::string_view inside = rest.substr(0, close);
                rest.remove_prefix(close + 1);
                while (!inside.empty()) {
                    if (std::isdigit(static_cast<unsigned char>(inside[0]))) r.index += take_number(inside);
                    else {
                        const Register base = take_register(inside);
                        if (r.relative) throw Error("two relative registers");
                        const uint32_t component = take(inside, ".") ? swizzle(inside) & 3 : 0;
                        r.relative = encode_register(base.type, base.index) | component * 0x55u << 16;
                    }
                    if (!inside.empty() && !take(inside, "+")) throw Error("+ expected in an index");
                }
            }
            t = rest;
            return r;
        }
        throw Error("register expected in \"" + std::string(t) + "\"");
    }
    static uint32_t encode_register(Reg type, unsigned index) {
        const uint32_t k = static_cast<uint32_t>(type);
        return 0x80000000u | (k & 7) << 28 | (k & 0x18) << 8 | index;
    }
    static int component(char c) {
        const char* p = std::strchr("xyzwrgba", c);
        return p && c ? static_cast<int>((p - "xyzwrgba") & 3) : -1;
    }
    static unsigned swizzle(std::string_view& t) {
        unsigned r = 0, n = 0;
        int last = 0;
        for (; !t.empty() && component(t[0]) >= 0 && n < 4; ++n) last = component(t[0]), r |= last << 2 * n, t.remove_prefix(1);
        if (!n || (!t.empty() && std::isalnum(static_cast<unsigned char>(t[0])))) throw Error("wrong swizzle");
        for (; n < 4; ++n) r |= last << 2 * n;
        return r;
    }

    void source(std::string_view t) {
        const std::string whole(t);
        bool negative = false, inverse = false, complement = false;
        if (take(t, "1-")) complement = true;
        else if (take(t, "-")) negative = true;
        else if (take(t, "!")) inverse = true;
        const Register r = take_register(t);
        unsigned swz = kNoSwizzle;
        Mod mod = Mod::None;
        while (!t.empty()) {
            if (take(t, ".")) { // a macro can already carry a swizzle, the next one selects from it
                const unsigned next = swizzle(t);
                unsigned both = 0;
                for (unsigned n = 0; n < 4; ++n) both |= (swz >> 2 * (next >> 2 * n & 3) & 3) << 2 * n;
                swz = both;
            } else if (take(t, "_bias")) mod = Mod::Bias;
            else if (take(t, "_bx2")) mod = Mod::Sign;
            else if (take(t, "_x2")) mod = Mod::X2;
            else if (take(t, "_dz") || take(t, "_db")) mod = Mod::Dz;
            else if (take(t, "_dw") || take(t, "_da")) mod = Mod::Dw;
            else if (take(t, "_abs")) mod = Mod::Abs;
            else throw Error("wrong operand \"" + whole + "\"");
        }
        if (complement) mod = Mod::Comp;
        if (inverse) mod = Mod::Not;
        if (negative)
            mod = mod == Mod::None ? Mod::Neg : mod == Mod::Bias ? Mod::BiasNeg : mod == Mod::Sign ? Mod::SignNeg : mod == Mod::X2 ? Mod::X2Neg : mod == Mod::Abs ? Mod::AbsNeg
                  : throw Error("modifier cannot be negated");
        out.push_back(encode_register(r.type, r.index) | swz << 16 | static_cast<uint32_t>(mod) << 24 | (r.relative ? 1u << 13 : 0));
        if (r.relative && major >= 2) out.push_back(*r.relative);
    }
    void destination(std::string_view t, uint32_t modifiers) {
        const Register r = take_register(t);
        unsigned mask = 0;
        while (take(t, ".")) {
            unsigned m = 0;
            while (!t.empty() && component(t[0]) >= 0) m |= 1u << component(t[0]), t.remove_prefix(1);
            if (!m) throw Error("wrong write mask");
            mask = mask ? mask & m : m;
        }
        if (!t.empty()) throw Error("wrong destination");
        out.push_back(encode_register(r.type, r.index) | (mask ? mask : 15u) << 16 | modifiers | (r.relative ? 1u << 13 : 0));
        if (r.relative && major >= 2) out.push_back(*r.relative);
    }

    static std::vector<std::string> split(std::string_view t) {
        std::vector<std::string> r;
        std::string part;
        for (const char c : t) {
            if (c == ',') r.push_back(std::move(part)), part.clear();
            else if (!space(c)) part += c;
        }
        if (!part.empty() || !r.empty()) r.push_back(part);
        return r;
    }

    void instruction(std::string_view line) {
        std::string text = trim(line);
        std::string_view t = text;
        if (!version) {
            if (t.size() < 6 || (t[0] != 'v' && t[0] != 'p') || t[1] != 's') throw Error("version expected");
            vertex = t[0] == 'v', major = t[3] - '0', minor = t[5] == 'x' ? 1 : t[5] - '0', version = true;
            out.push_back((vertex ? 0xfffe0000u : 0xffff0000u) | major << 8 | minor);
            return;
        }
        uint32_t token = 0;
        if (take(t, "+")) token |= 1u << 30;
        while (!t.empty() && space(t[0])) t.remove_prefix(1);
        std::string predicate;
        if (take(t, "(")) {
            const size_t close = t.find(')');
            if (close == t.npos) throw Error(") missing");
            predicate = trim(t.substr(0, close)), t.remove_prefix(close + 1), token |= 1u << 28;
            while (!t.empty() && space(t[0])) t.remove_prefix(1);
        }
        size_t n = 0;
        while (n < t.size() && word(t[n])) ++n;
        std::string name(t.substr(0, n));
        std::vector<std::string> operands = split(t.substr(n));
        // name and its suffixes
        std::vector<std::string> suffixes;
        for (size_t u; (u = name.rfind('_')) != name.npos;) suffixes.insert(suffixes.begin(), name.substr(u + 1)), name.resize(u);
        const size_t start = out.size();
        out.push_back(0);
        if (name == "dcl") {
            uint32_t usage = 0x80000000u, modifiers = 0;
            for (std::string s : suffixes) {
                if (s == "pp") modifiers |= 2u << 20;
                else if (s == "centroid") modifiers |= 4u << 20;
                else if (s == "2d") usage |= 2u << 27;
                else if (s == "cube") usage |= 3u << 27;
                else if (s == "volume") usage |= 4u << 27;
                else {
                    unsigned index = 0, scale = 1;
                    while (!s.empty() && std::isdigit(static_cast<unsigned char>(s.back()))) index += (s.back() - '0') * scale, scale *= 10, s.pop_back();
                    const auto u = kUsages.find(s);
                    if (u == kUsages.end()) throw Error("unknown usage " + s);
                    usage |= u->second | index << 16;
                }
            }
            if (operands.size() != 1) throw Error("one register expected");
            out.push_back(usage);
            destination(operands[0], modifiers);
            return finish(start, token | static_cast<uint32_t>(Op::Dcl));
        }
        const auto op = kNames.find(name);
        if (op == kNames.end()) throw Error("unknown instruction " + name);
        Op o = op->second;
        uint32_t modifiers = 0;
        for (const std::string& s : suffixes) {
            if (s == "sat") modifiers |= 1u << 20;
            else if (s == "pp") modifiers |= 2u << 20;
            else if (s == "centroid") modifiers |= 4u << 20;
            else if (s == "x2") modifiers |= 1u << 24;
            else if (s == "x4") modifiers |= 2u << 24;
            else if (s == "x8") modifiers |= 3u << 24;
            else if (s == "d2") modifiers |= 15u << 24;
            else if (s == "d4") modifiers |= 14u << 24;
            else if (s == "d8") modifiers |= 13u << 24;
            else if (const auto c = kCompare.find(s); c != kCompare.end()) {
                token |= c->second << 16;
                if (o == Op::If) o = Op::IfC;
                if (o == Op::Break) o = Op::BreakC;
            } else throw Error("unknown suffix " + s);
        }
        if (name == "texldp") token |= 1u << 16;
        if (name == "texldb") token |= 2u << 16;
        size_t next = 0;
        auto operand = [&]() -> const std::string& {
            if (next == operands.size()) throw Error("operand missing");
            return operands[next++];
        };
        const bool no_dest = (o >= Op::Call && o <= Op::Label) || (o >= Op::Rep && o <= Op::BreakC) || o == Op::BreakP || o == Op::Phase || o == Op::Nop;
        if (!no_dest) destination(operand(), modifiers);
        if (!predicate.empty()) source(predicate);
        if (o == Op::Def || o == Op::DefI || o == Op::DefB)
            while (next < operands.size()) {
                const std::string& v = operand();
                if (o == Op::Def) {
                    char* end;
                    const float f = std::strtof(v.c_str(), &end);
                    if (end == v.c_str() || (*end && std::strcmp(end, "f"))) throw Error("wrong number " + v);
                    out.push_back(std::bit_cast<uint32_t>(f));
                } else out.push_back(o == Op::DefB ? v == "true" || v == "1" : static_cast<uint32_t>(std::atoi(v.c_str())));
            }
        else while (next < operands.size()) source(operand());
        finish(start, token | static_cast<uint32_t>(o));
    }
    void finish(size_t start, uint32_t token) {
        const uint32_t size = static_cast<uint32_t>(out.size() - start - 1);
        out[start] = token | (major >= 2 ? size << 24 : 0);
    }
};
} // namespace

std::vector<uint32_t> assemble(std::string_view text, std::string& error) {
    Assembler a;
    try {
        return a.run(text);
    } catch (const Error& e) {
        error = "line " + std::to_string(a.number) + ": " + e.what();
        return {};
    }
}
} // namespace xmn::shader::test
