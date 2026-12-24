#include "editor/shader_text.h"

#include <algorithm>
#include <array>
#include <bit>
#include <charconv>
#include <cstdlib>
#include <map>

namespace xmn::editor {
using formats::fail;
using formats::Result;
namespace {
struct Instruction { std::string_view name; std::uint32_t code; int sources; };
constexpr Instruction instructions[] = {
    {"nop", 0, 0}, {"mov", 1, 1}, {"add", 2, 2}, {"sub", 3, 2}, {"mad", 4, 3}, {"mul", 5, 2}, {"rcp", 6, 1}, {"rsq", 7, 1}, {"dp3", 8, 2}, {"dp4", 9, 2}, {"min", 10, 2}, {"max", 11, 2},
    {"slt", 12, 2}, {"sge", 13, 2}, {"exp", 14, 1}, {"log", 15, 1}, {"lit", 16, 1}, {"dst", 17, 2}, {"lrp", 18, 3}, {"frc", 19, 1}, {"m4x4", 20, 2}, {"m4x3", 21, 2}, {"m3x4", 22, 2}, {"m3x3", 23, 2},
    {"m3x2", 24, 2}, {"texcoord", 64, 0}, {"texkill", 65, 0}, {"tex", 66, 0}, {"texbem", 67, 1}, {"texbeml", 68, 1}, {"texreg2ar", 69, 1}, {"texreg2gb", 70, 1}, {"texm3x2pad", 71, 1},
    {"texm3x2tex", 72, 1}, {"texm3x3pad", 73, 1}, {"texm3x3tex", 74, 1}, {"texm3x3spec", 76, 2}, {"texm3x3vspec", 77, 1}, {"expp", 78, 1}, {"logp", 79, 1}, {"cnd", 80, 3}};
constexpr std::pair<std::string_view, std::uint32_t> usages[] = {{"position", 0}, {"blendweight", 1}, {"blendindices", 2}, {"normal", 3}, {"psize", 4}, {"texcoord", 5}, {"tangent", 6}, {"binormal", 7}, {"color", 10}, {"fog", 11}};
constexpr std::uint32_t parameter = 0x80000000;

bool is_name(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_'; }
std::string_view trimmed(std::string_view s) {
    const auto first = s.find_first_not_of(" \t\r"), last = s.find_last_not_of(" \t\r");
    return first == s.npos ? std::string_view{} : s.substr(first, last - first + 1);
}

class Assembler {
public:
    Result<std::vector<std::uint32_t>> run(std::string_view text) {
        for (std::size_t line = 1; !text.empty(); ++line) {
            const auto end = std::min(text.find('\n'), text.size());
            auto s = text.substr(0, end);
            text.remove_prefix(std::min(end + 1, text.size()));
            s = trimmed(s.substr(0, std::min(s.find(';'), s.find("//"))));
            if (!s.empty()) read(s);
            if (!error_.empty()) return fail("line {}: {}", line, error_);
        }
        if (out_.empty()) return fail("there is no shader in this text");
        out_.push_back(0xffff);
        return std::move(out_);
    }

private:
    void read(std::string_view s) {
        if (s[0] == '#') {
            if (!s.starts_with("#define")) return;
            s = trimmed(s.substr(7));
            const auto end = std::min(s.find_first_of(" \t"), s.size());
            macros_[std::string(s.substr(0, end))] = trimmed(s.substr(end));
            return;
        }
        std::string line = expand(s, 0);
        s = trimmed(line);
        if (s.empty()) return;
        std::uint32_t together = 0;
        if (s[0] == '+') together = 0x40000000, s = trimmed(s.substr(1));
        const auto end = std::min(s.find_first_of(" \t"), s.size());
        std::string name(s.substr(0, end));
        for (char& c : name) c = c >= 'A' && c <= 'Z' ? char(c + 32) : c;
        std::vector<std::string_view> arguments;
        for (auto rest = trimmed(s.substr(end)); !rest.empty();) {
            const auto comma = std::min(rest.find(','), rest.size());
            arguments.push_back(trimmed(rest.substr(0, comma)));
            rest = trimmed(rest.substr(std::min(comma + 1, rest.size())));
        }
        if (name == "vs.1.1" || name == "vs_1_1") return start(true);
        if (name == "ps.1.1" || name == "ps_1_1" || name == "ps.1.2" || name == "ps.1.3") return start(false);
        if (out_.empty()) return error("the text does not begin with vs.1.1 or ps.1.1");
        if (name.starts_with("dcl_")) return declare(name.substr(4), arguments);
        if (name == "def") return define(arguments);

        std::uint32_t modifiers = 0;
        for (;;) {
            const auto cut = [&](std::string_view suffix, std::uint32_t bits) {
                if (!name.ends_with(suffix)) return false;
                name.resize(name.size() - suffix.size());
                modifiers |= bits;
                return true;
            };
            if (!cut("_sat", 1u << 20) && !cut("_x2", 1u << 24) && !cut("_x4", 2u << 24) && !cut("_d2", 0xfu << 24)) break;
        }
        const auto known = std::ranges::find(instructions, name, &Instruction::name);
        if (known == std::end(instructions)) return error("unknown instruction " + name);
        if (known->code == 0) return out_.push_back(0);
        if (int(arguments.size()) != known->sources + 1) return error(std::format("{} needs {} operands", name, known->sources + 1));
        out_.push_back(known->code | together);
        // Matrix instructions write as many parts as they have rows when nothing else is said.
        const std::uint32_t mask = name == "m3x3" || name == "m4x3" ? 7 : name == "m3x2" ? 3 : 15;
        target(arguments[0], modifiers, mask);
        for (int i = 0; i < known->sources; ++i) source(arguments[std::size_t(i + 1)]);
    }

    std::string expand(std::string_view s, int depth) {
        std::string out;
        for (std::size_t i = 0; i < s.size();) {
            if (!is_name(s[i])) {
                out += s[i++];
                continue;
            }
            std::size_t end = i;
            while (end < s.size() && is_name(s[end])) ++end;
            const std::string word(s.substr(i, end - i));
            const auto it = macros_.find(word);
            // Letters behind a dot choose parts of a register; they are no names.
            const bool part = i > 0 && s[i - 1] == '.';
            if (it != macros_.end() && !part && depth < 16) out += expand(it->second, depth + 1);
            else out += word;
            i = end;
        }
        return out;
    }

    void error(std::string text) { if (error_.empty()) error_ = std::move(text); }
    void start(bool vertex) {
        vertex_ = vertex;
        out_ = {vertex ? 0xfffe0101u : 0xffff0101u};
    }

    static std::uint32_t kind_bits(std::uint32_t kind) { return (kind & 7) << 28 | (kind & 24) << 8; }
    // The register at the start of the text; what is left of the text stays.
    bool place(std::string_view& s, std::uint32_t& bits) {
        static constexpr std::pair<std::string_view, std::uint32_t> kinds[] = {{"oPos", 4}, {"oFog", 4 | 1 << 8}, {"oPts", 4 | 2 << 8}, {"oD", 5}, {"oT", 6}, {"r", 0}, {"v", 1}, {"c", 2}, {"a", 3}, {"t", 3}};
        for (const auto& [name, code] : kinds) {
            if (!s.starts_with(name)) continue;
            const std::uint32_t kind = code & 255;
            s.remove_prefix(name.size());
            if (kind == 4) {
                bits = kind_bits(4) | code >> 8;
                return true;
            }
            std::uint32_t number = 0;
            if (kind == 2 && s.starts_with("[")) { // c[a0.x + 2]
                const auto close = s.find(']');
                if (close == s.npos) return false;
                bool address = false;
                for (auto inside = s.substr(1, close - 1); !inside.empty();) { // a sum of numbers and at most one a0.x
                    const auto plus = std::min(inside.find('+'), inside.size());
                    const auto term = trimmed(inside.substr(0, plus));
                    std::uint32_t v = 0;
                    if (term == "a0.x") address = true;
                    else if (std::from_chars(term.data(), term.data() + term.size(), v).ptr != term.data() + term.size() || term.empty()) return false;
                    number += v;
                    inside.remove_prefix(std::min(plus + 1, inside.size()));
                }
                s.remove_prefix(close + 1);
                if (number > 255) return false;
                bits = kind_bits(2) | number | (address ? 1u << 13 : 0);
                return true;
            }
            const auto [end, code2] = std::from_chars(s.data(), s.data() + s.size(), number);
            if (code2 != std::errc{} || number > 255) return false;
            s.remove_prefix(std::size_t(end - s.data()));
            bits = kind_bits(kind) | number;
            return true;
        }
        return false;
    }
    static int part_of(char c) {
        switch (c) {
        case 'x': case 'r': return 0;
        case 'y': case 'g': return 1;
        case 'z': case 'b': return 2;
        case 'w': case 'a': return 3;
        default: return -1;
        }
    }

    void target(std::string_view s, std::uint32_t modifiers, std::uint32_t mask) {
        const std::string whole(s);
        std::uint32_t bits = 0;
        if (!place(s, bits)) return error("unknown register " + whole);
        s = trimmed(s);
        if (s.starts_with(".")) {
            mask = 0;
            for (const char c : s.substr(1)) {
                const int part = part_of(c);
                if (part < 0) return error("unknown parts in " + whole);
                mask |= 1u << part;
            }
        } else if (!s.empty()) {
            return error("unknown register " + whole);
        }
        out_.push_back(parameter | bits | mask << 16 | modifiers);
    }

    void source(std::string_view s) {
        const std::string whole(s);
        std::uint32_t modifier = 0;
        if (s.starts_with("1")) { // 1 - r0
            s = trimmed(s.substr(1));
            if (!s.starts_with("-")) return error("unknown operand " + whole);
            modifier = 6;
            s = trimmed(s.substr(1));
        } else if (s.starts_with("-")) {
            modifier = 1;
            s = trimmed(s.substr(1));
        }
        std::uint32_t bits = 0;
        if (!place(s, bits)) return error("unknown operand " + whole);
        std::array<int, 4> parts{0, 1, 2, 3};
        for (s = trimmed(s); !s.empty();) {
            if (s.starts_with("_bx2")) modifier += 4, s.remove_prefix(4);
            else if (s.starts_with("_bias")) modifier += 2, s.remove_prefix(5);
            else if (s.starts_with("_x2")) modifier += 7, s.remove_prefix(3);
            else if (s[0] == '.') { // names that already choose parts can be followed by another choice
                std::array<int, 4> next{};
                std::size_t count = 0;
                s.remove_prefix(1);
                while (!s.empty() && count < 4 && part_of(s[0]) >= 0) next[count++] = parts[std::size_t(part_of(s[0]))], s.remove_prefix(1);
                if (!count) return error("unknown parts in " + whole);
                for (std::size_t i = count; i < 4; ++i) next[i] = next[count - 1];
                parts = next;
            } else {
                return error("unknown operand " + whole);
            }
        }
        std::uint32_t swizzle = 0;
        for (std::size_t i = 0; i < 4; ++i) swizzle |= std::uint32_t(parts[i]) << 2 * i;
        out_.push_back(parameter | bits | swizzle << 16 | modifier << 24);
    }

    void declare(std::string_view name, const std::vector<std::string_view>& arguments) {
        std::uint32_t index = 0;
        while (!name.empty() && name.back() >= '0' && name.back() <= '9') index = std::uint32_t(name.back() - '0'), name.remove_suffix(1);
        const auto known = std::ranges::find(usages, name, &std::pair<std::string_view, std::uint32_t>::first);
        if (known == std::end(usages) || arguments.size() != 1) return error("unknown declaration");
        out_.push_back(31);
        out_.push_back(parameter | known->second | index << 16);
        target(arguments[0], 0, 15);
    }
    void define(const std::vector<std::string_view>& arguments) {
        if (arguments.size() != 5) return error("def needs a register and four numbers");
        out_.push_back(81);
        target(arguments[0], 0, 15);
        for (std::size_t i = 1; i < 5; ++i) {
            float v = 0;
            auto s = arguments[i];
            if (s.starts_with("+")) s.remove_prefix(1);
            const auto [end, code] = std::from_chars(s.data(), s.data() + s.size(), v);
            if (code != std::errc{} || (end != s.data() + s.size() && !(end + 1 == s.data() + s.size() && (*end == 'f' || *end == '.')))) return error("unusable number " + std::string(s));
            out_.push_back(std::bit_cast<std::uint32_t>(v));
        }
    }

    std::map<std::string, std::string> macros_;
    std::vector<std::uint32_t> out_;
    std::string error_;
    bool vertex_ = false;
};
} // namespace

Result<std::vector<std::uint32_t>> assemble(std::string_view text) { return Assembler().run(text); }
} // namespace xmn::editor
