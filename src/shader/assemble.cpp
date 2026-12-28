#include "shader/assemble.h"
#include "shader/bytecode.h"
#include <algorithm>
#include <bit>
#include <charconv>
#include <optional>
#include <unordered_map>

namespace xmn::shader {
namespace {
bool is_letter(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_'; }
bool is_digit(char c) { return c >= '0' && c <= '9'; }
bool is_blank(char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == '\f' || c == '\v'; }

struct Token {
    enum Kind : uint8_t { End, Name, Number, Sign, Mistake } kind = End;
    std::string_view text;
    bool is(char sign) const { return kind == Sign && text[0] == sign; }
};
// Words of the text, without comments, with the names of "#define" replaced. The end of a line means nothing outside "#define".
class Words {
public:
    explicit Words(std::string_view text) { open_[0] = text; }
    const Token& next() { return token_; }
    Token take() { const Token t = token_; token_ = read(); return t; }
    void start() { token_ = read(); }

private:
    static constexpr uint32_t kMostNested = 16;
    std::unordered_map<std::string_view, std::string_view> names_;
    std::string_view open_[kMostNested];       // the text, and in it the replacements that are being read
    uint32_t nested_ = 0;
    Token token_;

    static std::string_view cut(std::string_view& from, size_t n) { const auto part = from.substr(0, n); from.remove_prefix(n); return part; }
    static bool starts_comment(std::string_view s) { return s[0] == ';' || s.starts_with("//"); }
    template <class Is> static size_t length(std::string_view s, Is is) { return size_t(std::ranges::find_if_not(s, is) - s.begin()); }
    static bool in_name(char c) { return is_letter(c) || is_digit(c); }
    void skip_blanks(std::string_view& s) {
        for (;;) {
            s.remove_prefix(length(s, is_blank));
            if (s.empty() || !starts_comment(s)) return;
            s.remove_prefix(std::min(s.find('\n'), s.size()));
        }
    }
    bool define(std::string_view line) {
        constexpr std::string_view kDefine = "define";
        line.remove_prefix(length(line, is_blank));
        if (!line.starts_with(kDefine)) return false;
        line.remove_prefix(kDefine.size());
        line.remove_prefix(length(line, is_blank));
        const auto name = cut(line, length(line, in_name));
        if (name.empty() || is_digit(name[0])) return false;
        names_[name] = line;                   // the later one of two counts
        return true;
    }
    Token read() {
        for (;;) {
            std::string_view& s = open_[nested_];
            skip_blanks(s);
            if (s.empty()) {
                if (!nested_) return {};
                --nested_;
            } else if (s[0] == '#') {
                const auto line = cut(s, std::min(s.find('\n'), s.size()));
                if (!define(line.substr(1))) return {Token::Mistake, line};
            } else if (is_letter(s[0])) {
                const auto name = cut(s, length(s, in_name));
                const auto found = names_.find(name);
                if (found == names_.end()) return {Token::Name, name};
                if (nested_ + 1 == kMostNested) return {Token::Mistake, name};
                open_[++nested_] = found->second;
            } else if (is_digit(s[0])) return {Token::Number, cut(s, length(s, [](char c) { return is_digit(c) || c == '.' || c == 'f'; }))};
            else return {Token::Sign, cut(s, 1)};
        }
    }
};

struct Named {
    std::string_view name;
    Op op;
    uint8_t sources;
    bool vertex, pixel, has_dest = true;
    uint8_t written = kAll;                    // components, when the text names none
    bool one_number = false;                   // of the source: the last one, when the text names none
};
constexpr Named kInstructions[] = {
    {"nop", Op::Nop, 0, true, true, false}, {"mov", Op::Mov, 1, true, true}, {"add", Op::Add, 2, true, true}, {"sub", Op::Sub, 2, true, true},
    {"mad", Op::Mad, 3, true, true}, {"mul", Op::Mul, 2, true, true}, {"rcp", Op::Rcp, 1, true, false, true, kAll, true}, {"rsq", Op::Rsq, 1, true, false, true, kAll, true},
    {"dp3", Op::Dp3, 2, true, true}, {"dp4", Op::Dp4, 2, true, false}, {"min", Op::Min, 2, true, false}, {"max", Op::Max, 2, true, false},
    {"slt", Op::Slt, 2, true, false}, {"sge", Op::Sge, 2, true, false}, {"exp", Op::Exp, 1, true, false, true, kAll, true}, {"log", Op::Log, 1, true, false, true, kAll, true},
    {"lit", Op::Lit, 1, true, false}, {"dst", Op::Dst, 2, true, false}, {"lrp", Op::Lrp, 3, false, true}, {"frc", Op::Frc, 1, true, false},
    {"m4x4", Op::M4x4, 2, true, false}, {"m4x3", Op::M4x3, 2, true, false, true, 7}, {"m3x4", Op::M3x4, 2, true, false}, {"m3x3", Op::M3x3, 2, true, false, true, 7},
    {"m3x2", Op::M3x2, 2, true, false, true, 3}, {"expp", Op::ExpP, 1, true, false, true, kAll, true}, {"logp", Op::LogP, 1, true, false, true, kAll, true}, {"cnd", Op::Cnd, 3, false, true},
    {"texcoord", Op::TexCoord, 0, false, true}, {"texkill", Op::TexKill, 0, false, true}, {"tex", Op::Tex, 0, false, true},
    {"texbem", Op::TexBem, 1, false, true}, {"texbeml", Op::TexBemL, 1, false, true}, {"texreg2ar", Op::TexReg2AR, 1, false, true},
    {"texreg2gb", Op::TexReg2GB, 1, false, true}, {"texm3x2pad", Op::TexM3x2Pad, 1, false, true}, {"texm3x2tex", Op::TexM3x2Tex, 1, false, true},
    {"texm3x3pad", Op::TexM3x3Pad, 1, false, true}, {"texm3x3tex", Op::TexM3x3Tex, 1, false, true}, {"texm3x3spec", Op::TexM3x3Spec, 2, false, true},
    {"texm3x3vspec", Op::TexM3x3VSpec, 1, false, true},
};
constexpr std::pair<std::string_view, Usage> kUsages[] = {
    {"position", Usage::Position}, {"blendweight", Usage::BlendWeight}, {"blendindices", Usage::BlendIndices}, {"normal", Usage::Normal},
    {"psize", Usage::PointSize}, {"texcoord", Usage::TexCoord}, {"tangent", Usage::Tangent}, {"binormal", Usage::Binormal}, {"color", Usage::Color},
};
struct Register { Reg type; uint16_t index; bool scalar = false; };

class Assembler {
public:
    Assembler(std::string_view text, std::vector<uint32_t>& code) : words_(text), code_(code) {}
    bool run() {
        words_.start();
        if (!version()) return false;
        while (words_.next().kind != Token::End) if (!instruction()) return false;
        code_.push_back(uint32_t(Op::End));
        return true;
    }

private:
    static constexpr uint32_t kParameter = 0x80000000, kCoissue = 0x40000000;
    Words words_;
    std::vector<uint32_t>& code_;
    bool vertex_ = false;

    bool sign(char c) {
        if (!words_.next().is(c)) return false;
        words_.take();
        return true;
    }
    static std::optional<uint32_t> number(std::string_view s) {
        uint32_t n = 0;
        const auto [end, mistake] = std::from_chars(s.data(), s.data() + s.size(), n);
        if (mistake != std::errc{} || end != s.data() + s.size()) return {};
        return n;
    }
    bool version() {
        const auto kind = words_.take();
        vertex_ = kind.text == "vs";
        if ((!vertex_ && kind.text != "ps") || !sign('.') || words_.take().text != "1.1") return false;
        code_.push_back(vertex_ ? 0xfffe0101 : 0xffff0101);
        return true;
    }
    static constexpr uint32_t type_bits(Reg type) { return (uint32_t(type) & 7) << 28 | (uint32_t(type) & 0x18) << 8; }

    std::optional<Register> find_register(std::string_view name) const {
        if (vertex_ && name == "oPos") return Register{Reg::RastOut, 0};
        if (vertex_ && name == "oFog") return Register{Reg::RastOut, 1, true};
        if (vertex_ && name == "oPts") return Register{Reg::RastOut, 2, true};
        const auto digits = size_t(std::ranges::find_if(name, is_digit) - name.begin());
        const auto letters = name.substr(0, digits);
        const auto index = number(name.substr(digits));
        if (!index || *index > 0x7ff) return {};
        const auto n = uint16_t(*index);
        if (letters == "r") return Register{Reg::Temp, n};
        if (letters == "v") return Register{Reg::Input, n};
        if (letters == "c") return Register{Reg::Const, n};
        if (letters == (vertex_ ? "a" : "t")) return Register{Reg::Addr, n};
        if (vertex_ && letters == "oD") return Register{Reg::AttrOut, n};
        if (vertex_ && letters == "oT") return Register{Reg::Output, n};
        return {};
    }
    // The part behind a point: numbers of the components, at most four.
    struct Components { uint8_t at[4]; uint32_t count; };
    std::optional<Components> components() {
        const auto t = words_.take();
        if (t.kind != Token::Name || t.text.size() > 4) return {};
        Components c{{}, uint32_t(t.text.size())};
        for (uint32_t i = 0; i < c.count; ++i) {
            const auto xyzw = std::string_view("xyzw").find(t.text[i]), rgba = std::string_view("rgba").find(t.text[i]);
            const auto at = std::min(xyzw, rgba);
            if (at == std::string_view::npos) return {};
            c.at[i] = uint8_t(at);
        }
        return c;
    }
    static bool take_ending(std::string_view& name, std::string_view ending) {
        if (!name.ends_with(ending)) return false;
        name.remove_suffix(ending.size());
        return true;
    }

    bool destination(uint32_t modifiers, uint32_t mask = kAll) {
        const auto name = words_.take();
        const auto r = name.kind == Token::Name ? find_register(name.text) : std::nullopt;
        if (!r) return false;
        if (sign('.')) {
            const auto c = components();
            if (!c || r->scalar) return false;
            mask = 0;
            for (uint32_t i = 0; i < c->count; ++i) {
                if (mask >> c->at[i]) return false; // each once, in their order
                mask |= 1u << c->at[i];
            }
        }
        code_.push_back(kParameter | type_bits(r->type) | mask << 16 | modifiers | r->index);
        return true;
    }
    // "c[a0.x + 4 + 1]": the number of the register, and whether a0.x is added while the shader runs.
    bool indexed(uint32_t& index, bool& relative) {
        index = 0;
        do {
            const auto t = words_.take();
            if (t.kind == Token::Number) {
                const auto n = number(t.text);
                if (!n) return false;
                index += *n;
            } else {
                if (t.text != "a0" || relative || !sign('.') || words_.take().text != "x") return false;
                relative = true;
            }
        } while (sign('+'));
        return index <= 0x7ff && sign(']');
    }
    bool source(bool subtracted, uint32_t swizzle) {
        const bool negative = sign('-') != subtracted;
        bool complement = false;
        if (!vertex_ && !negative && words_.next().text == "1") {
            words_.take();
            if (!sign('-')) return false;
            complement = true;
        }
        const auto token = words_.take();
        if (token.kind != Token::Name) return false;
        auto name = token.text;
        auto modifier = complement ? Mod::Comp : Mod::None;
        if (!vertex_ && !complement) modifier = take_ending(name, "_bias") ? Mod::Bias : take_ending(name, "_bx2") ? Mod::Sign : take_ending(name, "_x2") ? Mod::X2 : Mod::None;
        if (negative) modifier = Mod(uint32_t(modifier) + 1); // the negative one follows each
        Reg type = Reg::Const;
        uint32_t index = 0;
        bool relative = false;
        if (vertex_ && name == "c" && sign('[')) {
            if (!indexed(index, relative)) return false;
        } else {
            const auto r = find_register(name);
            if (!r) return false;
            type = r->type, index = r->index;
        }
        if (sign('.')) {
            const auto c = components();
            if (!c) return false;
            swizzle = 0;
            for (uint32_t i = 0; i < 4; ++i) swizzle |= uint32_t(c->at[std::min(i, c->count - 1)]) << i * 2; // the last one is repeated
        }
        code_.push_back(kParameter | type_bits(type) | uint32_t(modifier) << 24 | swizzle << 16 | uint32_t(relative) << 13 | index);
        return true;
    }
    bool declaration(std::string_view name) {
        const auto letters = std::min(size_t(std::ranges::find_if(name, is_digit) - name.begin()), name.size());
        const auto* const usage = std::ranges::find(kUsages, name.substr(0, letters), &std::pair<std::string_view, Usage>::first);
        const auto index = letters == name.size() ? 0 : number(name.substr(letters));
        if (!vertex_ || usage == std::end(kUsages) || !index || *index > 15) return false;
        code_.push_back(uint32_t(Op::Dcl));
        code_.push_back(kParameter | uint32_t(usage->second) | *index << 16);
        return destination(0);
    }
    bool constant() { // def c0, 1.0, 0.5, 0.0, 1.0
        code_.push_back(uint32_t(Op::Def));
        if (!destination(0)) return false;
        for (uint32_t i = 0; i < 4; ++i) {
            if (!sign(',')) return false;
            const bool negative = sign('-');
            const auto t = words_.take();
            float value = 0;
            if (t.kind != Token::Number || std::from_chars(t.text.data(), t.text.data() + t.text.size(), value).ec != std::errc{}) return false;
            code_.push_back(std::bit_cast<uint32_t>(negative ? -value : value));
        }
        return true;
    }
    bool instruction() {
        const bool coissue = sign('+');
        if (coissue && vertex_) return false;
        const auto token = words_.take();
        if (token.kind != Token::Name) return false;
        auto name = token.text;
        if (name.starts_with("dcl_")) return declaration(name.substr(4));
        if (name == "def") return constant();
        uint32_t modifiers = 0;
        if (!vertex_) for (bool more = true; more;) {
            if (take_ending(name, "_sat")) modifiers |= 1u << 20;
            else if (take_ending(name, "_x2")) modifiers |= 1u << 24;
            else if (take_ending(name, "_x4")) modifiers |= 2u << 24;
            else if (take_ending(name, "_d2")) modifiers |= 15u << 24;
            else more = false;
        }
        const auto* const known = std::ranges::find(kInstructions, name, &Named::name);
        if (known == std::end(kInstructions) || !(vertex_ ? known->vertex : known->pixel)) return false;
        const bool subtracts = vertex_ && known->op == Op::Sub; // vertex shaders have no such instruction
        code_.push_back(uint32_t(subtracts ? Op::Add : known->op) | (coissue ? kCoissue : 0));
        if (known->has_dest && !destination(modifiers, known->written)) return false;
        for (uint32_t i = 0; i < known->sources; ++i) if (!sign(',') || !source(subtracts && i == 1, known->one_number ? 0xff : kNoSwizzle)) return false;
        return true;
    }
};
} // namespace

bool assemble(std::string_view text, std::vector<uint32_t>& code) {
    code.clear();
    if (const auto end = text.find('\0'); end != std::string_view::npos) text = text.substr(0, end);
    if (Assembler(text, code).run()) return true;
    code.clear();
    return false;
}
} // namespace xmn::shader
