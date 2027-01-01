#include "zge/runtime_types.h"
#include "image/classes.h"
#include "zge/memory.h"
#include <cstring>
#include <string>

namespace xmn::zge {
namespace {
using guest::addr;
using guest::ref;

struct TypeInfo { addr table, text; char decorated[1]; };              // text: what name() returns, once it was asked
struct Where { int32_t in_class, table_of_bases, in_table; };          // of a base in its object; table_of_bases < 0: not a virtual base
struct Base { addr type; uint32_t bases_inside; Where where; uint32_t flags; };
struct Hierarchy { uint32_t signature, flags, count; addr bases; };
struct Locator { uint32_t signature, offset, construction_offset; addr type, hierarchy; };
constexpr uint32_t kNotVisible = 1, kAmbiguous = 2;                    // of a base
constexpr uint32_t kSeveralBases = 1, kVirtualBases = 2;               // of a hierarchy

const Locator& locator_of(const void* object) { return ref<Locator>(ref<addr>(*static_cast<const addr*>(object) - 4)); }
const Base& base(const Hierarchy& h, uint32_t i) { return ref<Base>(ref<addr>(h.bases + i * 4)); }
bool same_type(addr a, addr b) { return a == b || !std::strcmp(ref<TypeInfo>(a).decorated, ref<TypeInfo>(b).decorated); }
int32_t offset_in(const Base& b, addr complete) {
    int32_t offset = 0;
    if (b.where.table_of_bases >= 0)
        offset = b.where.table_of_bases + ref<int32_t>(ref<addr>(complete + b.where.table_of_bases) + b.where.in_table);
    return b.where.in_class + offset;
}
// The first base of the type that may be named.
const Base* first_of_type(const Hierarchy& h, addr type, uint32_t excluded) {
    for (uint32_t i = 0; i < h.count; ++i)
        if (const Base& b = base(h, i); same_type(b.type, type) && !(b.flags & excluded)) return &b;
    return nullptr;
}
// With several bases: the base of the target's type that holds the very subobject that the pointer points to, else one that can be named.
const Base* among_several(const Hierarchy& h, addr complete, addr from, int32_t from_offset, addr to, bool virtual_bases) {
    const Base* found = nullptr;
    for (uint32_t i = 0; i < h.count; ++i) {
        const Base& target = base(h, i);
        if (!same_type(target.type, to)) continue;
        for (uint32_t j = 0; j < target.bases_inside; ++j) {
            const Base& source = base(h, i + 1 + j);
            if (!same_type(source.type, from) || offset_in(source, complete) != from_offset) continue;
            if (!virtual_bases) return &target;
            if (found && offset_in(target, complete) != offset_in(*found, complete)) return nullptr;
            found = &target;
        }
    }
    return found ? found : first_of_type(h, to, kNotVisible | kAmbiguous);
}
// As msvcr71 reads it from the loaded program.
void* program_cast(void* object, addr from, addr to) {
    const Locator& l = locator_of(object);
    const addr at = guest::to_guest(object);
    addr complete = at - l.offset;
    if (l.construction_offset) complete += ref<uint32_t>(at - l.construction_offset);
    const Hierarchy& h = ref<Hierarchy>(l.hierarchy);
    const Base* const found = !(h.flags & kSeveralBases) ? first_of_type(h, to, kNotVisible)
                            : among_several(h, complete, from, int32_t(at - complete), to, h.flags & kVirtualBases);
    return found ? guest::ptr(complete + offset_in(*found, complete)) : nullptr;
}
} // namespace

// Without the program there are no type descriptions in game memory; nothing needs one but for the name's side effect.
addr type_of(const void* object) { return image::classes() == image::Classes::Own ? 0 : locator_of(object).type; }

void* dynamic_cast_to(void* object, addr from, addr to) {
    if (!object) return nullptr;
    if (image::classes() == image::Classes::Own) return image::cast(object, from, to);
    void* const answer = program_cast(object, from, to);
    if (image::classes() == image::Classes::Compare) image::compare_cast(object, from, to, answer);
    return answer;
}

const char* type_name(addr type) {
    if (!type) return "";
    TypeInfo& t = ref<TypeInfo>(type);
    if (!t.text) {
        // ".?AVName@Space@@" is "class Space::Name"
        std::string_view decorated(t.decorated);
        std::string name = decorated.starts_with(".?AU") ? "struct " : "class ";
        std::string_view rest = decorated.substr(4, decorated.size() - 6);
        const size_t first = name.size();
        while (!rest.empty()) {
            const size_t at = rest.find('@');
            const std::string_view part = rest.substr(0, at);
            if (name.size() > first) name.insert(first, "::");
            name.insert(first, part);
            rest = at == std::string_view::npos ? std::string_view() : rest.substr(at + 1);
        }
        char* const text = static_cast<char*>(c_malloc(uint32_t(name.size() + 1)));
        std::memcpy(text, name.c_str(), name.size() + 1);
        t.text = guest::to_guest(text);
    }
    return guest::ptr<char>(t.text);
}
} // namespace xmn::zge
