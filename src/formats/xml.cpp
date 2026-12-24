#include "formats/xbf.h"

#include <algorithm>

namespace xmn::formats {
namespace {
constexpr std::string_view blank = " \t\r\n";

std::string unescape(std::string_view raw) {
    static constexpr std::pair<std::string_view, char> entities[] = {
        {"&lt;", '<'}, {"&gt;", '>'}, {"&amp;", '&'}, {"&quot;", '"'}, {"&apos;", '\''}};
    std::string result;
    while (!raw.empty()) {
        const auto entity = std::ranges::find_if(entities, [&](const auto& e) { return raw.starts_with(e.first); });
        result += entity == std::end(entities) ? raw[0] : entity->second;
        raw.remove_prefix(entity == std::end(entities) ? 1 : entity->first.size());
    }
    return result;
}
} // namespace

Result<std::vector<XmlNode>> read_xml(std::string_view text) {
    std::vector<XmlNode> nodes;
    std::vector<std::string> open;
    std::size_t at = 0;
    const auto error = [&](std::string_view what) {
        return fail("line {}: {}", 1 + std::count(text.begin(), text.begin() + std::min(at, text.size()), '\n'), what);
    };
    const auto skip_past = [&](std::string_view end) {
        const auto found = text.find(end, at);
        if (found == text.npos) return false;
        at = found + end.size();
        return true;
    };
    const auto read_name = [&] {
        const auto end = std::min(text.find_first_of(" \t\r\n=/>\"'<", at), text.size());
        const auto name = text.substr(at, end - at);
        at = end;
        return std::string(name);
    };
    const auto skip_blank = [&] { at = std::min(text.find_first_not_of(blank, at), text.size()); };

    while ((at = text.find('<', at)) != text.npos) {
        const auto rest = text.substr(at);
        if (rest.starts_with("<!--")) {
            at += 4;
            if (!skip_past("-->")) return error("comment without end");
            continue;
        }
        if (rest.starts_with("<?") || rest.starts_with("<!")) {
            if (!skip_past(">")) return error("declaration without end");
            continue;
        }
        if (rest.starts_with("</")) {
            at += 2;
            const auto name = read_name();
            if (open.empty() || open.back() != name) return error(std::format("</{}> closes nothing", name));
            open.pop_back();
            if (!skip_past(">")) return error("tag without end");
            continue;
        }
        ++at;
        if (open.empty() && !nodes.empty()) return error("second root element");
        XmlNode node{read_name(), static_cast<std::uint32_t>(open.size()), {}};
        if (node.name.empty()) return error("tag without a name");
        for (;;) {
            skip_blank();
            if (at >= text.size()) return error("tag without end");
            if (text[at] == '>') {
                open.push_back(node.name);
                ++at;
                break;
            }
            if (text.substr(at).starts_with("/>")) {
                at += 2;
                break;
            }
            const auto key = read_name();
            skip_blank();
            if (key.empty() || at >= text.size() || text[at] != '=') return error("attribute without a value");
            ++at;
            skip_blank();
            const char quote = at < text.size() ? text[at] : '\0';
            if (quote != '"' && quote != '\'') return error("value without quotes");
            const auto start = ++at;
            if (!skip_past(std::string_view(&quote, 1))) return error("value without end");
            const auto same = [&](const auto& a) { return a.first == key; };
            if (std::ranges::any_of(node.attributes, same)) return error(std::format("attribute {} twice", key));
            node.attributes.emplace_back(key, unescape(text.substr(start, at - 1 - start)));
        }
        nodes.push_back(std::move(node));
    }
    at = text.size();
    if (!open.empty()) return error(std::format("<{}> is not closed", open.back()));
    if (nodes.empty()) return error("no element");
    return nodes;
}
} // namespace xmn::formats
