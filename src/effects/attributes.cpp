// Readers of single attributes of effects.
#include "zge/material.h"
#include "effects/containers.h"
#include "effects/definitions.h"
#include "effects/original.h"
#include "effects/system.h"
#include "zge/string.h"
#include "zge/xml.h"
#include <array>
#include <cstdio>
#include <cstring>

namespace xmn::effects {
namespace old = original;
namespace {
class AttributeText {
    const zge::TemporaryString text_{""};
public:
    AttributeText(const zge::XmlDocument* xml, const char* key) {
        const zge::TemporaryString found;
        text_->assign(*xml->attribute(&*found, key));
    }
    explicit operator bool() const { return text_->length >= 1; }
    char* text() const { return text_->text.get(); }
    uint32_t hash() const { return zge::name_hash(0, text()); }
};
constexpr addr kMustExist = ~0u;
// `find` gives the object of the name in the attribute.
template <class Find> uint32_t read_named(const zge::XmlDocument* xml, const char* key, addr usual, addr* to, Find find) {
    *to = 0;
    const AttributeText t(xml, key);
    if (!t) return kMissing;
    *to = find(t);
    return *to || usual != kMustExist ? kRead : kNotFound;
}
}
const FunctionDefinition* find_function(zge::XmlDocument* xml, const char* type, const char* key) {
    if (std::strcmp(type, "ZFloat") != 0 && std::strcmp(type, "Uint8") != 0) return nullptr;
    const AttributeText t(xml, key);
    if (!t) return nullptr;
    const char* text = t.text();
    while (*text == ' ') ++text;
    if (text != t.text() && !*text) return nullptr;
    if (*text == '.' || *text == '-' || (*text >= '0' && *text <= '9')) return nullptr;
    return FunctionDefinition::find(zge::name_hash(0, text));
}
uint32_t read_choice(zge::XmlDocument* xml, const char* key, int32_t usual, int32_t* to) {
    *to = usual;
    return AttributeText(xml, key) && zge::read_number(xml, key, usual, to) ? kRead : kMissing;
}
uint32_t read_short(zge::XmlDocument* xml, const char* key, uint16_t usual, uint16_t* to) {
    *to = usual;
    if (!AttributeText(xml, key)) return kMissing;
    const port::Temporary<int32_t> number;
    if (!zge::read_number(xml, key, usual, &*number)) return kMissing;
    *to = uint16_t(*number);
    return uint32_t(*number) < 0x10000;
}
uint32_t read_material(zge::XmlDocument* xml, const char* key, addr usual, addr* to) {
    *to = 0;
    const AttributeText t(xml, key);
    if (!t) return kMissing;
    const port::Temporary<std::array<char, 256>> path;
    std::snprintf(path->data(), path->size(), "assets/levels/Common/Textures/%s.zmp", t.text());
    zge::Texture* const texture = effect_texture(path->data());
    if (!texture && usual == kMustExist) return kNotFound;
    const addr material = guest::to_guest(xmn::zge::create_material());
    xmn::zge::add_texture(guest::ptr<zge::Material>(material), texture);
    constexpr struct { int state, value; } kStates[] = {{8, 1}, {0, 1}, {6, 2}, {5, 0}, {4, 1}};
    for (const auto& s : kStates) old::set_material_state(material, 0, s.state, s.value);
    *to = material;
    return kRead;
}
uint32_t read_definition(zge::XmlDocument* xml, const char* key, addr usual, addr* to) {
    return read_named(xml, key, usual, to, [](const AttributeText& t) { return guest::to_guest(heroes::definition_named(t.text())); });
}
uint32_t read_particles(zge::XmlDocument* xml, const char* key, addr usual, addr* to) {
    return read_named(xml, key, usual, to, [](const AttributeText& t) { return addr(heroes::original::find_particles(t.hash())); });
}
uint32_t read_geometry(zge::XmlDocument* xml, const char* key, addr usual, addr* to) {
    return read_named(xml, key, usual, to, [](const AttributeText& t) { return addr(heroes::original::select_geometry(t.hash())); });
}
uint32_t read_group(zge::XmlDocument* xml, const char* key, addr usual, addr* to) {
    *to = usual;
    const AttributeText t(xml, key);
    if (!t) return kMissing;
    void* const memory = xmn::effects::allocate_definition_memory(sizeof(heroes::NamedDefinitions), old::kElementLine, old::kGroupListText);
    *to = memory ? guest::to_guest(static_cast<heroes::NamedDefinitions*>(memory)->create(t.text())) : 0;
    return kRead;
}
uint32_t read_material_list(zge::XmlDocument* xml, const char* key, addr usual, addr* to) {
    *to = usual;
    const AttributeText t(xml, key);
    if (!t) return kMissing;
    *to = guest::to_guest(xmn::effects::allocate_definition_memory(1, old::kElementLine, old::kMaterialListText)); // the class is empty: nobody ever wrote it
    return kRead;
}
} // namespace xmn::effects
