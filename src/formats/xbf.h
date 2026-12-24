#pragma once
#include "formats/reader.h"

namespace xmn::formats {
struct XbfAttribute {
    std::uint32_t name = 0; // name_hash
    std::string value;
};
struct XbfNode {
    std::uint32_t name = 0;
    std::uint32_t depth = 0;
    std::vector<XbfAttribute> attributes;
};
// Compiled .xml (.xbf): the elements in document order. Names are only hashes, text between elements is lost.
Result<std::vector<XbfNode>> read_xbf(Bytes file);

struct XmlNode {
    std::string name;
    std::uint32_t depth = 0;
    std::vector<std::pair<std::string, std::string>> attributes;
};
// The subset of XML that the game's files use.
Result<std::vector<XmlNode>> read_xml(std::string_view text);

// Empty if both have the same elements and attribute values, otherwise the first difference. White space inside values counts as
// one blank, because the compiler of the game shortened it.
std::string compare_xml(const std::vector<XbfNode>&, const std::vector<XmlNode>&);
} // namespace xmn::formats
