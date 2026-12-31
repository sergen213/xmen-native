// What scripts do with registries (property trees) and with the properties of their own resource.
#include "lua/api.h"
#include "sidecar/original_script.h"
#include "sidecar/script.h"
#include "zge/math.h"
#include "zge/text.h"
#include <cmath>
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

namespace {
// The lines of the library, told to the memory manager, where the path of a new key is taken.
constexpr uint32_t kAddNumber = 0x165, kAddDecimal = 0x171, kAddText = 0x181, kAfterTake = 6; // the release is six lines further down
// The whole path of the key `name` in the folder `path`, in a block of the memory manager, for one call.
struct KeyPath {
    Place place;
    char* text;
    // The original takes twice the length of the path, which is too little for a long name; this takes what is written.
    KeyPath(const char* path, const char* name, uint32_t line) : place{original::kScriptFile, line} {
        const uint32_t path_length = zge::text_length(path);
        text = static_cast<char*>(take(zge::text_length(name) + path_length + 2, place));
        zge::copy_text(text, path);
        if (path_length != 0) zge::append_text(text, "/");
        zge::append_text(text, name);
    }
    ~KeyPath() { release(text, {place.file, place.line + kAfterTake}); }
};
}

int32_t add_key(lua::State* l) {                            // (registry, path, name, value)
    if (!takes(l, 4)) return script_error(l, "wrong number of arguments to AddKey");
    PropertyTree* const tree = registry_argument(l);
    need_string(l, 2);
    need_string(l, 3);
    const auto failed = [l] {
        const addr name = guest::to_guest(api::to_string(l, 3));
        const addr path = guest::to_guest(api::to_string(l, 2));
        return script_error(l, "failed to add key '%s' to key '%s' in AddKey call", {name, path});
    };
    const auto add = [&](int32_t name_at, int32_t path_at, int32_t kind) {
        const char* const name = api::to_string(l, name_at);
        const char* const path = api::to_string(l, path_at);
        return ask(tree, PropertyTree::Add, path, name, kind) == 1;
    };
    if (api::type_of(l, 4) == lua::kNumber) {
        const float value = api::to_number(l, 4);
        const bool whole = value == std::floor(double(value));
        if (!add(3, 2, whole ? Property::Number : Property::Decimal)) return failed();
        const char* const path = api::to_string(l, 2);
        const KeyPath key(path, api::to_string(l, 3), whole ? kAddNumber : kAddDecimal);
        // sic: a number with a fraction makes a key for one, and then only its whole part is set
        ask(tree, PropertyTree::SetNumber, key.text, int32_t(zge::whole_towards_zero(value)));
    } else if (api::type_of(l, -1) == lua::kString) {
        const char* const from = api::to_string(l, -1);
        Held<ScriptWideText> wide;
        {
            Held<ScriptText> narrow;
            narrow->construct(from);
            wide->construct_wide(&*narrow);
        }
        if (!add(-2, -3, Property::Text)) return failed();
        const char* const path = api::to_string(l, 2);
        const KeyPath key(path, api::to_string(l, 3), kAddText);
        const char16_t* const text = wide->c_str();
        ask(tree, PropertyTree::SetText, key.text, text, wide->length());
    } else return failed();
    return 0;
}
int32_t delete_key(lua::State* l) {                         // (registry, key)
    if (!takes(l, 2)) return script_error(l, "wrong number of arguments to DeleteKey");
    PropertyTree* const tree = registry_argument(l);
    need_string(l, 2);
    if (ask(tree, PropertyTree::Remove, api::to_string(l, 2)) != 1) return script_error(l, "registry key '%s' not found in DeleteKey call", {guest::to_guest(api::to_string(l, 2))});
    return 0;
}
int32_t get_num_sub_keys(lua::State* l) {                   // (registry, key)
    if (!takes(l, 2)) return script_error(l, "wrong number of arguments to GetNumSubKeys");
    PropertyTree* const tree = registry_argument(l);
    need_string(l, 2);
    const port::Temporary<uint32_t> count;
    *count = 0;
    if (ask(tree, PropertyTree::CountChildren, api::to_string(l, 2), &*count) != 1) return script_error(l, "registry key '%s' not found in GetNumSubKeys call", {guest::to_guest(api::to_string(l, 2))});
    api::push_number(l, float(*count));
    return 1;
}
int32_t get_sub_key_name(lua::State* l) {                   // (registry, key, ordinal)
    if (!takes(l, 3)) return script_error(l, "wrong number of arguments to GetSubKeyName");
    PropertyTree* const tree = registry_argument(l);
    need_string(l, 2);
    if (!api::is_number(l, 3)) return type_error(l, 3, original::kNumberName);
    const uint32_t ordinal = uint32_t(integer(l, 3));
    const addr name = port::virtual_call<addr>(tree, PropertyTree::NameOfChild, api::to_string(l, 2), ordinal);
    if (!name) return script_error(l, "registry key '%s' not found in GetSubKeyName call", {guest::to_guest(api::to_string(l, 2))});
    api::push_string(l, guest::ptr<const char>(name));
    return 1;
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
int32_t as_property_float(lua::State* l) {                  // (properties, offset)
    if (!takes(l, 2)) return script_error(l, "wrong number of arguments to AsPropertyFloat");
    const uint8_t* const p = properties_argument(l);
    float value;
    std::memcpy(&value, p + integer(l, 2), sizeof value);
    api::push_number(l, value);
    return 1;
}
// Scripts write into the resource that was loaded.
int32_t set_property_integer(lua::State* l) {               // (properties, offset, value)
    if (!takes(l, 3)) return script_error(l, "wrong number of arguments to SetPropertyInteger");
    auto* const p = const_cast<uint8_t*>(properties_argument(l));
    const int32_t value = integer(l, 3);
    std::memcpy(p + integer(l, 2), &value, sizeof value);
    return 0;
}
int32_t set_property_float(lua::State* l) {                 // (properties, offset, value)
    if (!takes(l, 3)) return script_error(l, "wrong number of arguments to SetPropertyFloat");
    auto* const p = const_cast<uint8_t*>(properties_argument(l));
    const float value = api::to_number(l, 3);
    std::memcpy(p + integer(l, 2), &value, sizeof value);
    return 0;
}
int32_t set_property_string(lua::State* l) {                // (properties, offset, text)
    if (!takes(l, 3)) return script_error(l, "wrong number of arguments to SetPropertyString");
    auto* const p = const_cast<uint8_t*>(properties_argument(l));
    if (zge::text_length(api::to_string(l, 3)) >= 0x100) api::argument_error(l, 3, "string value must be less than or equal to 255 in length");
    const char* const from = api::to_string(l, 3);
    zge::copy_text(reinterpret_cast<char*>(p + integer(l, 2)), from);
    return 0;
}
} // namespace xmn::sidecar
