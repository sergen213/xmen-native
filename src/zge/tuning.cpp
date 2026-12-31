#include "zge/tuning.h"
#include "zge/bindings.h"
#include "zge/math.h"
#include "zge/memory.h"
#include "zge/original.h"
#include "zge/text.h"
#include "core/c_library.h"
#include <algorithm>
#include <array>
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
        c_library::scan(text->text.get(), "%f", &*to);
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
TuningVariable* delete_tuning(TuningVariable* v, uint32_t release) {
    forget(v);
    if (release & 1) operator_delete(v);
    return v;
}
TuningVariable* delete_loaded_tuning(LoadedTuning* v, uint32_t release) {
    v->own_name.destroy();
    return delete_tuning(v, release);
}

namespace {
constexpr uint32_t kDescriptionRoom = 256;
char* description() { return guest::ptr<char>(original::kTuningDescription); }
// As the original converts it: fild of the signed word, then 2^32 is added with the precision of the x87 of the moment.
x87 as_unsigned(uint32_t bits) {
    static const float kTwo32 = 4294967296.0f;
    const x87 value = x87(int32_t(bits));
    return int32_t(bits) < 0 ? value + x87(kTwo32) : value;
}
// The name without its groups.
const char* short_name(const TuningVariable* v) {
    const char* const name = v->name.get();
    if (!name) return nullptr;
    const char* const point = std::strrchr(name, '.');
    return point ? point + 1 : name;
}
char* describe_range(const TuningVariable* v, const double (&numbers)[4]) { // smallest, largest, step, value
    uint32_t words[9] = {guest::to_guest(short_name(v))};
    std::memcpy(words + 1, numbers, sizeof numbers);
    c_library::format(description(), "<Variable Name=\"%s\" Min=\"%f\" Max=\"%f\" Increment=\"%f\" Value=\"%f\" />", words);
    return description();
}
template <class T> char* describe_as(const TuningVariable* v) {
    const auto number = [](const Number& n) {
        if constexpr (std::is_same_v<T, uint32_t>) return double(as_unsigned(n.bits));
        else return double(std::bit_cast<T>(n.bits));
    };
    return describe_range(v, {number(v->number.low), number(v->number.high), number(v->number.step), number(v->number.value)});
}
// Between smallest and largest, as the original compares.
void keep_float(TuningVariable* v, float next) {
    const float low = number(v->number.low), high = number(v->number.high);
    const float capped = high > next ? next : high;
    v->number.value = capped > low ? (high > next ? next : high) : low;
}
template <class T> void keep_whole(TuningVariable* v, uint32_t next) {
    const T low = T(v->number.low.bits), high = T(v->number.high.bits), now = T(next);
    v->number.value = uint32_t(std::min(now, high) <= low ? low : now < high ? now : high);
}
uint32_t signed_steps(const TuningVariable* v, float steps) {
    return uint32_t(_mm_cvttss_si32(_mm_set_ss(float(int32_t(v->number.step.bits)) * steps)));
}
uint32_t unsigned_steps(const TuningVariable* v, float steps) {
    return uint32_t(whole_towards_zero(as_unsigned(v->number.step.bits) * steps));
}
char* value_as(const char* form, uint32_t first, uint32_t second) {
    const port::Temporary<std::array<uint32_t, 2>> words;
    *words = {first, second};
    return format_in_turn(form, guest::to_guest(words->data()));
}
} // namespace
char* describe_float(const TuningVariable* v) { return describe_as<float>(v); }
char* describe_unsigned(const TuningVariable* v) { return describe_as<uint32_t>(v); }
char* describe_signed(const TuningVariable* v) { return describe_as<int32_t>(v); }
char* describe_bool(const TuningVariable* v) {
    const uint32_t words[2] = {guest::to_guest(short_name(v)), reinterpret_cast<const uint8_t&>(v->number)};
    char* const to = guest::ptr<char>(original::kBoolDescription);
    c_library::format(to, "<Variable Name=\"%s\" Min=\"0\" Max=\"1\" Increment=\"1\" Value=\"%d\" />", words);
    return to;
}
void raise_float(TuningVariable* v, float steps) { keep_float(v, number(v->number.step) * steps + number(v->number.value)); }
void lower_float(TuningVariable* v, float steps) { keep_float(v, number(v->number.value) - number(v->number.step) * steps); }
void raise_unsigned(TuningVariable* v, float steps) { keep_whole<uint32_t>(v, v->number.value.bits + unsigned_steps(v, steps)); }
void lower_unsigned(TuningVariable* v, float steps) { keep_whole<uint32_t>(v, v->number.value.bits - unsigned_steps(v, steps)); }
void raise_signed(TuningVariable* v, float steps) { keep_whole<int32_t>(v, v->number.value.bits + signed_steps(v, steps)); }
void lower_signed(TuningVariable* v, float steps) { keep_whole<int32_t>(v, v->number.value.bits - signed_steps(v, steps)); }
void set_true(TuningVariable* v, float) { reinterpret_cast<uint8_t&>(v->number) = 1; }
void set_false(TuningVariable* v, float) { reinterpret_cast<uint8_t&>(v->number) = 0; }
char* float_text(const TuningVariable* v) {
    const uint64_t bits = std::bit_cast<uint64_t>(double(number(v->number.value)));
    return value_as("%.4f", uint32_t(bits), uint32_t(bits >> 32));
}
char* whole_text(const TuningVariable* v) { return value_as("%d", v->number.value.bits, 0); }
const char* bool_text(const TuningVariable* v) { return guest::ptr<const char>(reinterpret_cast<const uint8_t&>(v->number) ? original::kTrueText : original::kFalseText); }
TuningVariable* find_starting(TuningTable* t, const char* prefix, int32_t start, int32_t* found) {
    const int32_t count = port::virtual_call<int32_t>(t, Count);
    const size_t length = std::strlen(prefix);
    for (int32_t i = start; i < count; ++i) {
        auto* const v = port::virtual_call<TuningVariable*>(t, At, i);
        if (v->name && !strncasecmp(v->name.get(), prefix, length)) {
            if (found) *found = i;
            return v;
        }
    }
    if (found) *found = -1;
    return nullptr;
}
} // namespace xmn::zge
