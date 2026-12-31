// What scripts do with registries (property trees) and with the properties of their own resource.
#include "lua/api.h"
#include "sidecar/original_script.h"
#include "sidecar/script.h"
#include "zge/math.h"
#include <cstring>

namespace xmn::sidecar {
namespace api = lua::api;
namespace {
bool takes(lua::State* l, int32_t arguments) { return api::get_top(l) == arguments; }
void need_string(lua::State* l, int32_t argument) {
    if (!api::is_string(l, argument)) type_error(l, argument, original::kStringName);
}
int32_t integer(lua::State* l, int32_t argument) { return int32_t(zge::whole_towards_zero(zge::x87(api::to_number(l, argument)))); }
PropertyTree* registry_argument(lua::State* l) {
    auto* const tree = static_cast<PropertyTree*>(private_of(l, 1));
    if (!tree) argument_error(l, 1, original::kInvalidRegistry);
    return tree;
}
// A call through the table of the tree; the key is the text of the argument.
template <class... A> int32_t ask(PropertyTree* tree, PropertyTree::Function f, A... args) { return port::virtual_call<int32_t>(tree, f, args...); }
// A text of the library that is released when it goes out of use, as the program releases it when an error leaves the function.
template <class Text> struct Held {
    port::Temporary<Text> text;
    ~Held() { text->release(); }
    Text* operator->() const { return &*text; }
    Text& operator*() const { return *text; }
};
}

void push_wide_text(lua::State* l, const char16_t* from) {
    Held<ScriptWideText> wide;
    wide->construct(from);
    Held<ScriptText> narrow;
    wide->narrow(&*narrow);
    Held<ScriptText> copy;
    copy->construct_copy(&*narrow);
    api::push_string(l, copy->c_str());
}

int32_t get_value(lua::State* l) {                          // (registry, key)
    if (!takes(l, 2)) return script_error(l, "wrong number of arguments to GetValue");
    PropertyTree* const tree = registry_argument(l);
    need_string(l, 2);
    const port::Temporary<int32_t> kind;
    if (!ask(tree, PropertyTree::KindOf, api::to_string(l, 2), &*kind)) return script_error(l, "registry key '%s' not found in GetValue call", {guest::to_guest(api::to_string(l, 2))});
    switch (*kind) {
    case Property::Decimal: {
        const port::Temporary<float> value;
        ask(tree, PropertyTree::DecimalOf, api::to_string(l, 2), &*value);
        api::push_number(l, *value);
        break;
    }
    case Property::Number: {
        const port::Temporary<int32_t> value;
        ask(tree, PropertyTree::Number, api::to_string(l, 2), &*value);
        api::push_number(l, float(*value));
        break;
    }
    case Property::Text: {
        struct Room {
            char16_t text[0x400];
            uint32_t room;
        };
        const port::Temporary<Room> value;
        value->room = 0x400;
        ask(tree, PropertyTree::Text, api::to_string(l, 2), &value->text[0], &value->room);
        push_wide_text(l, value->text);
        break;
    }
    default: break;                                        // sic: nothing is pushed, one result all the same
    }
    return 1;
}
int32_t set_value(lua::State* l) {                          // (registry, key, value)
    if (!takes(l, 3)) return script_error(l, "wrong number of arguments to SetValue");
    PropertyTree* const tree = registry_argument(l);
    need_string(l, 2);
    const char* const key = api::to_string(l, 2);
    if (api::type_of(l, 3) != lua::kNumber && api::type_of(l, 3) != lua::kString) return type_error(l, 3, original::kNumberOrStringName);
    const port::Temporary<int32_t> kind;
    if (!ask(tree, PropertyTree::KindOf, key, &*kind)) return script_error(l, "registry key '%s' not found in SetValue call", {guest::to_guest(key)});
    constexpr const char* kFailed = "error in setting registry key '%s' in SetValue call";
    switch (*kind) {
    case Property::Decimal:
        if (ask(tree, PropertyTree::SetDecimal, key, api::to_number(l, 3)) != 1) return script_error(l, kFailed, {guest::to_guest(key)});
        break;
    case Property::Number:
        if (ask(tree, PropertyTree::SetNumber, key, integer(l, 3)) != 1) return script_error(l, kFailed, {guest::to_guest(key)});
        break;
    case Property::Text: {
        const char* const from = api::to_string(l, 3);
        Held<ScriptWideText> wide;
        {
            Held<ScriptText> narrow;
            narrow->construct(from);
            wide->construct_wide(&*narrow);
        }
        const char16_t* const text = wide->c_str();
        if (ask(tree, PropertyTree::SetText, key, text, wide->length()) != 1) return script_error(l, kFailed, {guest::to_guest(key)});
        break;
    }
    default: break;
    }
    return 0;
}
int32_t set_watch(lua::State* l) {                          // (registry, key, element)
    if (!takes(l, 3)) return script_error(l, "wrong number of arguments to SetWatch");
    PropertyTree* const tree = registry_argument(l);
    need_string(l, 2);
    auto* const e = static_cast<Element*>(private_of(l, 3));
    if (!e) return argument_error(l, 1, original::kInvalidElement); // sic: names the first argument
    if (ask(tree, PropertyTree::Attach, api::to_string(l, 2), e) != 1) return script_error(l, "failed to set watch on key '%s' in SetWatch call", {guest::to_guest(api::to_string(l, 2))});
    return 0;
}
int32_t clear_watch(lua::State* l) {
    if (!takes(l, 3)) return script_error(l, "wrong number of arguments to ClearWatch");
    PropertyTree* const tree = registry_argument(l);
    need_string(l, 2);
    auto* const e = static_cast<Element*>(private_of(l, 3));
    if (!e) return argument_error(l, 1, original::kInvalidElement);
    if (ask(tree, PropertyTree::Detach, api::to_string(l, 2), e) != 1) return script_error(l, "failed to clear watch on key '%s' in ClearWatch call", {guest::to_guest(api::to_string(l, 2))});
    return 1;                                               // sic
}

// ---- the properties of the script's resource ----------------------------------------------------------------------------------------
namespace {
const uint8_t* properties_argument(lua::State* l) {
    const auto* const p = static_cast<const uint8_t*>(private_of(l, 1));
    if (!p) argument_error(l, 1, original::kInvalidProperties);
    return p;
}
}
int32_t as_property_integer(lua::State* l) {                // (properties, offset)
    if (!takes(l, 2)) return script_error(l, "wrong number of arguments to AsPropertyInteger");
    const uint8_t* const p = properties_argument(l);
    int32_t value;
    std::memcpy(&value, p + integer(l, 2), sizeof value);
    api::push_number(l, float(value));
    return 1;
}
int32_t as_property_string(lua::State* l) {
    if (!takes(l, 2)) return script_error(l, "wrong number of arguments to AsPropertyString");
    const uint8_t* const p = properties_argument(l);
    api::push_string(l, reinterpret_cast<const char*>(p + integer(l, 2)));
    return 1;
}
} // namespace xmn::sidecar
