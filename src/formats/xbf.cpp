#include "formats/xbf.h"

#include "formats/chunk.h"

#include <algorithm>
#include <ranges>
#include <unordered_set>

namespace xmn::formats {
Result<std::vector<XbfNode>> read_xbf(Bytes file) {
    Reader in(file);
    const auto magic = in.u32();
    const auto version = in.u32();
    const auto size = in.u32(); // rounded up to four
    const auto roots = in.u32();
    if (!in.ok() || magic != tag("ZXBF") || version != 0x10001 || roots != 1) return fail("not a compiled XML file");
    if (size < file.size() || size - file.size() > 3) return fail("header says {} bytes, the file has {}", size, file.size());

    struct Pending {
        std::uint32_t offset, parent, depth;
    };
    constexpr std::uint32_t root = 20;
    std::vector<Pending> pending{{root, 0, 0}};
    std::unordered_set<std::uint32_t> seen;
    std::vector<XbfNode> nodes;
    std::size_t text = 0; // elements could share one long value; the real files do not
    while (!pending.empty()) {
        const auto [offset, parent, depth] = pending.back();
        pending.pop_back();
        if (!seen.insert(offset).second) return fail("element at {} is used twice", offset);
        in.seek(offset);
        XbfNode node;
        node.name = in.u32();
        node.depth = depth;
        const auto stored_parent = in.u32();
        const std::size_t children = in.u16(), attributes = in.u16();
        const auto child_table = in.u32(), attribute_table = in.u32();
        if (!in.ok() || stored_parent != parent) return fail("element at {} is damaged", offset);
        for (std::size_t i = 0; i < attributes; ++i) {
            in.seek(attribute_table + 8 * i);
            const auto name = in.u32();
            in.seek(in.u32());
            node.attributes.push_back({name, in.terminated()});
            text += node.attributes.back().value.size();
            if (text > 4 * file.size()) return fail("element at {}: the values overlap", offset);
        }
        if (children) in.seek(child_table);
        const auto list = in.array<std::uint32_t>(children);
        if (!in.ok()) return fail("element at {} leaves the file", offset);
        for (const auto child : list | std::views::reverse) pending.push_back({child, offset, depth + 1});
        nodes.push_back(std::move(node));
    }
    return nodes;
}

namespace {
std::vector<std::string_view> words(std::string_view text) {
    std::vector<std::string_view> result;
    constexpr std::string_view blank = " \t\r\n";
    for (std::size_t start = 0; (start = text.find_first_not_of(blank, start)) != text.npos;) {
        const auto end = std::min(text.find_first_of(blank, start), text.size());
        result.push_back(text.substr(start, end - start));
        start = end;
    }
    return result;
}
} // namespace

std::string compare_xml(const std::vector<XbfNode>& xbf, const std::vector<XmlNode>& xml) {
    for (std::size_t i = 0; i < std::min(xbf.size(), xml.size()); ++i) {
        const auto& [name, depth, attributes] = xml[i];
        if (xbf[i].name != name_hash(name) || xbf[i].depth != depth) return std::format("element {} is not <{}>", i, name);
        if (xbf[i].attributes.size() != attributes.size())
            return std::format("<{}> (element {}) has {} attributes, not {}", name, i, xbf[i].attributes.size(), attributes.size());
        for (const auto& [key, value] : attributes) {
            const auto it = std::ranges::find(xbf[i].attributes, name_hash(key), &XbfAttribute::name);
            if (it == xbf[i].attributes.end()) return std::format("<{}> (element {}) lacks {}", name, i, key);
            if (words(it->value) != words(value))
                return std::format("<{}> (element {}): {} is \"{}\", not \"{}\"", name, i, key, it->value, value);
        }
    }
    if (xbf.size() != xml.size()) return std::format("{} elements, not {}", xbf.size(), xml.size());
    return {};
}
} // namespace xmn::formats
