#include "zge/tuning.h"
#include "zge/memory.h"
#include "zge/original.h"
#include "zge/text.h"
#include <cmath>
#include <cstring>
#include <xmmintrin.h>
#include <strings.h>

namespace xmn::zge {
namespace {
enum TableSlot : uint32_t { Count = 0, At = 2, Add = 4, Remove = 7, HideGroup = 8, Added = 9 };
enum VariableSlot : uint32_t { Destroy = 0, Set = 1 };
constexpr uint32_t kGroup = name_hash(0, "Menu"), kValue = name_hash(0, "Variable");
void hide_group(TuningTable* t, const char* name, uint32_t hidden) { port::virtual_call<void>(t, HideGroup, name, hidden); }
void join(String* to, const String& a, const String& b) { // makes a new one
    const TemporaryString whole;
    whole->create(a);
    whole->append(b);
    to->create(*whole);
}
} // namespace
// One "Variable" of the file: it goes to the variable of that name, or one is made for it.
void read_tuning_variable(TuningTable* t, XmlDocument* xml, const String& group) {
    const TemporaryString name, whole("");
    xml->attribute(&*name, "Name");
    struct { const char* attribute; float number; } numbers[] = {{"Value", 0}, {"Min", 0}, {"Max", 0}, {"Increment", 0}};
    for (auto& n : numbers) {
        const TemporaryString text;
        const port::Temporary<float> to;
        xml->attribute(&*text, n.attribute);
        original::c_sscanf(text->text.get(), guest::ptr<char>(original::kFloatFormat), &*to);
        n.number = *to;
    }
    if (group.length) {
        const TemporaryString point("."), all;
        {
            const TemporaryString path;
            join(&*path, group, *point);
            path->append(*name);
            all->create(*path);
        }
        whole->assign(*all);
    } else whole->assign(*name);
    const TuningRange range{numbers[0].number, numbers[1].number, numbers[2].number, numbers[3].number};
    if (TuningVariable* const v = find(t, whole->text.get())) {
        const port::Temporary<TuningVariable> loaded;
        *loaded = {original::kTuningTables[int(TuningKind::Float)], {whole->text.value}, range};
        port::virtual_call<void>(v, Set, &*loaded);
        return;
    }
    auto* const v = static_cast<LoadedTuning*>(engine_heap().allocate(16, sizeof(LoadedTuning)));
    if (!v) return;
    create(v, TuningKind::Float, whole->text.get(), range, t);
    v->table = original::kLoadedTuningTable;
    v->own_name.create(whole->text.get());
    v->name = {v->own_name.text.value};
}
int read_group(TuningTable* t, XmlDocument* xml, const String* group, uint32_t* error) {
    do {
        const uint32_t tag = xml->hashed_name();
        if (tag == kValue) read_tuning_variable(t, xml, *group);
        if (tag != kGroup) continue;
        const TemporaryString name, visible;
        xml->attribute(&*name, "Name");
        xml->attribute(&*visible, "Visible");
        const char first = *visible->text;
        const bool hidden = visible->length && (first == '0' || first == 'n' || first == 'N' || first == 'f' || first == 'F');
        if (group->length) {
            const TemporaryString point("."), path, all;
            join(&*path, *group, *point);
            join(&*all, *path, *name);
            name->assign(*all);
        }
        hide_group(t, name->text.get(), hidden);
        if (xml->into()) {
            read_group(t, xml, &*name, error);
            xml->out_of();
        }
    } while (xml->next(nullptr));
    return 1;
}
int load(TuningTable* t, const char* path, uint32_t* error) {
    if (error) *error = 0;
    const port::Temporary<XmlDocument> room;
    XmlDocument* const xml = &*room;
    xml->create();
    xml->load(path);
    xml->next("TuningMenu");
    hide_group(t, guest::ptr<char>(original::kEmptyText), 0);
    if (xml->into()) {
        const TemporaryString top("");
        read_group(t, xml, &*top, error);
        xml->out_of();
    }
    xml->destroy();
    return 1;
}
TuningVariable* find(TuningTable* t, const char* name) {
    const int count = port::virtual_call<int>(t, Count);
    for (int i = 0; i < count; ++i) {
        auto* const v = port::virtual_call<TuningVariable*>(t, At, i);
        if (v->name && !strcasecmp(v->name.get(), name)) return v;
    }
    return nullptr;
}
void add(TuningTable* t, TuningVariable* v) {
    if (TuningVariable* const loaded = find(t, v->name.get())) { // a LoadedTuning: two variables never have the same name
        port::virtual_call<void>(v, Set, loaded);
        port::virtual_call<void>(t, Remove, loaded);
        port::virtual_call<void>(loaded, Destroy, 1u);
    } else {                                            // its group can be seen
        struct Group { char name[1024]; };
        const port::Temporary<Group> group;
        copy_part(group->name, v->name.get(), sizeof(Group) - 1);
        char* const point = std::strrchr(group->name, '.');
        if (point) *point = 0;
        hide_group(t, point ? group->name : guest::ptr<char>(original::kEmptyText), 0);
    }
    port::virtual_call<void>(t, Add, v);
    port::virtual_call<void>(t, Added, v);
}
void set(TuningVariable* v, const TuningVariable* from) { v->number = from->number; }
namespace {
float number(const Number& n) { return std::bit_cast<float>(n.bits); }
template <class To> void set_as(TuningVariable* v, const TuningVariable* from) {
    const TuningRange& r = from->number;
    const auto whole = [](const Number& n) { return Number(uint32_t(To(_mm_cvttss_si32(_mm_set_ss(number(n)))))); };
    v->number = {whole(r.value), whole(r.low), whole(r.high), whole(r.step)};
}
} // namespace
void set_unsigned(TuningVariable* v, const TuningVariable* from) { set_as<uint32_t>(v, from); }
void set_signed(TuningVariable* v, const TuningVariable* from) { set_as<int32_t>(v, from); }
void set_bool(TuningVariable* v, const TuningVariable* from) { reinterpret_cast<uint8_t&>(v->number) = !(1e-05f > std::fabs(number(from->number.value))); }

TuningVariable* create(TuningVariable* v, TuningKind kind, const char* name, const TuningRange& range, TuningTable* table) {
    v->table = original::kTuningTables[int(kind)];
    v->name = {guest::to_guest(name)};
    if (kind == TuningKind::Bool) reinterpret_cast<uint8_t&>(v->number) = uint8_t(range.value.bits);
    else v->number = range;
    if (table) add(table, v);
    return v;
}
void forget(TuningVariable* v) {
    v->table = original::kTuningBaseTable;
    v->name = {};
}
} // namespace xmn::zge
