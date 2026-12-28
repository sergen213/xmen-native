#include "menus/property.h"
#include "menus/library.h"
#include "menus/memory.h"
#include "menus/original.h"
#include "menus/script.h"
#include "zge/text.h"
#include <cstdlib>
#include <cstring>
#include <utility>

namespace xmn::menus {
namespace {
constexpr float kPartOfByte = 0.003921569f;
uint8_t byte_of(float v) { return uint8_t(int32_t(v * 255.0f)); }
const char* whole_text(int32_t v) { return world::original::format_text(original::kWhole, uint32_t(v)); }
const char* number_text(float v) { return original::format_number(original::kNumber, v); }
const char* past(const char* from, char c) {
    while (*from == c) ++from;
    return from;
}
bool is_digit(char c) { return c >= '0' && c <= '9'; }
const char* past_sign(const char* from, bool* minus) {
    from = past(past(from, ' '), '{');
    *minus = *from == '-';
    if (*minus) ++from;
    if (*from == '+') *minus = false, ++from;
    return from;
}
// A property made by the game or by a script: false without memory.
template <class P, class V> void add_child(Slot* in, const char* name, V value) {
    if (auto* const p = static_cast<P*>(take(sizeof(P)))) p->construct(name, in, value);
}
Colour four_numbers(const char* from) {
    int32_t v;
    Colour c;
    for (uint8_t* const part : {&c.red, &c.green, &c.blue, &c.alpha}) from = read_whole(from, &v), *part = uint8_t(v);
    return c;
}
} // namespace

const char* read_whole(const char* from, int32_t* to) {
    if (!to) return nullptr;
    *to = 0;
    if (!from) return nullptr;
    bool minus;
    from = past_sign(from, &minus);
    uint32_t value = 0;                                    // too large a number wraps around
    for (; is_digit(*from); ++from) value = value * 10 + uint32_t(*from - '0');
    *to = int32_t(minus ? 0 - value : value);
    return from;
}
const char* read_number(const char* from, float* to) {
    if (!to) return nullptr;
    *to = 0;
    if (!from) return nullptr;
    bool minus;
    from = past_sign(from, &minus);
    for (; is_digit(*from); ++from) *to = *to * 10.0f + float(*from - '0');
    if (*from == '.') {
        float unit = 10;
        for (++from; is_digit(*from); ++from, unit *= 10.0f) *to = float(*from - '0') / unit + *to;
    }
    *to *= minus ? -1.0f : 1.0f;
    return from;
}
uint32_t palette_name(const char* text) {
    uint32_t name = 0;
    for (uint32_t shift = 0; shift < 32 && *text; ++text, shift += 8) name |= uint32_t(int32_t(*text)) << shift;
    return name;
}

// ---- all of them ----------------------------------------------------------------------------------------------------------
void Property::construct(const char* name, Slot* in, addr with_table) {
    Slot::construct(name, AsProperty);
    if (in) attach_to(in);
    table = with_table;
}
void Property::read_value(ScriptReader* r) {
    const Token& t = r->next();
    if (t.kind == Token::Whole) Slot::set(t.whole);
    else if (t.kind == Token::Number) Slot::set_number(t.number);
    else if (t.kind == Token::Text) Slot::set_text(t.text.get());
}
void Property::skip_interpolation(Slot*, ScriptReader* r) { r->skip_statement(); }

// ---- numbers ----------------------------------------------------------------------------------------------------------------
WholeProperty* WholeProperty::construct(const char* name, Slot* in, int32_t v) {
    Property::construct(name, in, original::kWholeTable);
    value = v;
    return this;
}
BoolProperty* BoolProperty::construct(const char* name, Slot* in, int32_t v) {
    Property::construct(name, in, original::kBoolTable);
    value = v;
    return this;
}
void WholeProperty::set_text(const char* v) { if (!is_fixed()) read_whole(v, &value); }
const char* WholeProperty::text() const { return whole_text(value); }

WholePointerProperty* WholePointerProperty::construct(const char* name, Slot* in, int32_t* v) {
    Property::construct(name, in, original::kWholePointerTable);
    value = {guest::to_guest(v)};
    return this;
}
BytePointerProperty* BytePointerProperty::construct(const char* name, Slot* in, uint8_t* v) {
    Property::construct(name, in, original::kBytePointerTable);
    value = {guest::to_guest(v)};
    return this;
}
NumberPointerProperty* NumberPointerProperty::construct(const char* name, Slot* in, float* v) {
    Property::construct(name, in, original::kNumberPointerTable);
    value = {guest::to_guest(v)};
    return this;
}
template <> void PointerProperty<int32_t>::set_text(const char* v) { if (!is_fixed()) read_whole(v, value.get()); }
template <> void PointerProperty<uint8_t>::set_text(const char* v) {
    if (is_fixed()) return;
    int32_t whole;
    read_whole(v, &whole);
    *value = uint8_t(whole);
}
template <> void PointerProperty<float>::set_text(const char* v) { Slot::set_number(float(std::strtod(v, nullptr))); }
template <> const char* PointerProperty<int32_t>::text() const { return whole_text(*value); }
template <> const char* PointerProperty<uint8_t>::text() const { return whole_text(*value); }
template <> const char* PointerProperty<float>::text() const { return number_text(*value); }

NumberProperty* NumberProperty::construct(const char* name, Slot* in, float v) {
    Property::construct(name, in, original::kNumberTable);
    value = v;
    return this;
}
void NumberProperty::set_text(const char* v) { if (!is_fixed()) read_number(v, &value); }
const char* NumberProperty::text() const { return number_text(value); }

// ---- colours ----------------------------------------------------------------------------------------------------------------
ColourProperty* ColourProperty::construct(const char* name, Slot* in, Colour v) {
    Property::construct(name, in, original::kColourTable);
    value = v;
    palette_name = 0;
    return this;
}
void ColourProperty::make_children() {
    add_child<BytePointerProperty>(this, name::red, &value.red);
    add_child<BytePointerProperty>(this, name::green, &value.green);
    add_child<BytePointerProperty>(this, name::blue, &value.blue);
    add_child<BytePointerProperty>(this, name::alpha, &value.alpha);
}
void ColourProperty::set(int32_t v) { if (!is_fixed()) value = {uint8_t(v), uint8_t(v), uint8_t(v), uint8_t(v)}; }
void ColourProperty::set_number(float v) { set(byte_of(v)); }
void ColourProperty::set_vector(const zge::Vector* v) { if (!is_fixed()) value = {byte_of(v->x), byte_of(v->y), byte_of(v->z), byte_of(v->w)}; }
void ColourProperty::set_text(const char* v) {
    if (is_fixed()) return;
    v = past(v, ' ');
    if (is_digit(*v)) value = four_numbers(v);
    else palette_name = menus::palette_name(v);
}
void ColourProperty::read(ScriptReader* r) {
    const Token* t = &r->next();
    if (t->is_name()) {
        if (const Colour* const c = colour_of_palette(t->name)) value = *c;
        return;
    }
    for (uint8_t* const part : {&value.red, &value.green, &value.blue, &value.alpha}) {
        if (t->kind == Token::Whole) *part = uint8_t(t->whole);
        else if (t->kind == Token::Number) *part = uint8_t(int32_t(t->number));
        if (part != &value.alpha) t = &r->next();
    }
}
Colour* ColourProperty::colour(Colour* to) const {
    if (!palette_name) *to = value;
    else if (const Colour* const c = colour_of_palette(palette_name)) *to = *c;
    else *to = {}, port::garbage(to, sizeof *to);           // the original gives what is on its stack
    return to;
}
Colour ColourProperty::current() {
    if (palette_name) if (const Colour* const c = colour_of_palette(palette_name)) value = *c;
    return value;
}
const char* ColourProperty::text() const {
    if (!palette_name) return original::format_four_numbers(original::kFourWholes, value.red, value.green, value.blue, value.alpha);
    std::memcpy(original::text_of_palette_name(), &palette_name, 4);
    return original::text_of_palette_name();
}
const zge::Vector* ColourProperty::vector() const {
    auto* const v = original::colour_as_vector();
    *v = {value.red * kPartOfByte, value.green * kPartOfByte, value.blue * kPartOfByte, value.alpha * kPartOfByte};
    return v;
}

// ---- vectors ----------------------------------------------------------------------------------------------------------------
VectorProperty* VectorProperty::construct(const char* name, Slot* in, Triple v) {
    Property::construct(name, in, original::kVectorTable);
    value.x = v.x, value.y = v.y, value.z = v.z;
    return this;
}
void VectorProperty::make_children() {
    add_child<NumberPointerProperty>(this, name::x, &value.x);
    add_child<NumberPointerProperty>(this, name::y, &value.y);
    add_child<NumberPointerProperty>(this, name::z, &value.z);
}
void VectorProperty::set_colour(const Colour* v) { if (!is_fixed()) value = {v->red * kPartOfByte, v->green * kPartOfByte, v->blue * kPartOfByte, v->alpha * kPartOfByte}; }
void VectorProperty::set_vector(const zge::Vector* v) { if (!is_fixed()) value.x = v->x, value.y = v->y, value.z = v->z; }
void VectorProperty::set_text(const char* v) {
    if (is_fixed()) return;
    for (float* const part : {&value.x, &value.y, &value.z}) v = read_number(v, part);
    value.w = 1;
}
void VectorProperty::read(ScriptReader* r) {
    for (float* const part : {&value.x, &value.y, &value.z}) r->next().give_number(part);
    value.w = 1;
}
Colour* VectorProperty::colour(Colour* to) const {
    const auto clamped = [](float v) {
        const auto whole = int32_t(v * 255.0f);
        return uint8_t(whole >= 255 ? 255 : whole <= 0 ? 0 : whole);
    };
    *to = {clamped(value.x), clamped(value.y), clamped(value.z), clamped(value.w)};
    return to;
}
const char* VectorProperty::text() const { return original::format_three_floats(original::kThreeNumbers, value.x, value.y, value.z); }

// ---- texts --------------------------------------------------------------------------------------------------------------------
TextProperty* TextProperty::construct(const char* name, Slot* in, const char* v) {
    Property::construct(name, in, original::kTextTable);
    flags &= uint8_t(~ForeignText);
    value = {};
    if (v) assign_part(v, uint32_t(std::strlen(v)));
    owns_text = 1;
    return this;
}
void TextProperty::destruct() {
    table = original::kTextTable;
    if (value && !(flags & ForeignText) && owns_text) release(value.get());
    Slot::destruct();
}
TextProperty* TextProperty::destroy(uint32_t with_memory) {
    destruct();
    if (with_memory & 1) release(this);
    return this;
}
const char* TextProperty::text() const { return flags & ForeignText || !value ? original::kNoText : value.get(); }
namespace {
using Room = std::array<char, 64>;                          // in the memory of the game
}
void TextProperty::set(int32_t v) {
    if (is_fixed()) return;
    const port::Temporary<Room> t;
    original::print_whole(t->data(), original::kWhole, v);
    Slot::set_text(t->data());
}
void TextProperty::set_number(float v) {
    if (is_fixed()) return;
    const port::Temporary<Room> t;
    original::print_number(t->data(), original::kNumber, v);
    Slot::set_text(t->data());
}
void TextProperty::set_colour(const Colour* v) {
    if (is_fixed()) return;
    const port::Temporary<Room> t;
    original::print_four_wholes(t->data(), original::kFourWholes, v->red, v->green, v->blue, v->alpha);
    Slot::set_text(t->data());
}
void TextProperty::set_vector(const zge::Vector* v) {
    if (is_fixed()) return;
    const port::Temporary<Room> t;
    original::print_three_numbers(t->data(), original::kThreeNumbers, v->x, v->y, v->z);
    Slot::set_text(t->data());
}
void TextProperty::set_text(const char* v) { if (!is_fixed()) assign_as_class(this, v); }
void TextProperty::assign(const char* from) { if (!is_fixed() && from) assign_part_as_class(this, from, uint32_t(std::strlen(from))); }
void TextProperty::assign_part(const char* from, uint32_t length) {
    if (is_fixed()) return;
    const bool foreign = flags & ForeignText;
    if (!from || !length) {
        if (foreign) flags &= uint8_t(~ForeignText), value = {};
        else if (value) *value = 0;
        return;
    }
    if (foreign || !value || length + 1 > (reinterpret_cast<const Block*>(value.get()) - 1)->room()) {
        if (value && !foreign && owns_text) release(value.get());
        value = {guest::to_guest(static_cast<char*>(take(length + 1)))};
        flags &= uint8_t(~ForeignText);
    }
    std::memcpy(value.get(), from, length);
    value.get()[length] = 0;
}
int32_t TextProperty::whole() const {
    int32_t v = 0;
    if (!(flags & ForeignText)) read_whole(value.get(), &v);
    return v;
}
x87 TextProperty::number() const {
    float v = 0;
    if (!(flags & ForeignText)) read_number(value.get(), &v);
    return v;
}
Colour* TextProperty::colour(Colour* to) const {
    *to = {255, 255, 255, 255};
    if (flags & ForeignText || !value) return to;
    const char* const from = past(value.get(), ' ');
    if (is_digit(*from)) *to = four_numbers(from);
    else if (const Colour* const c = colour_of_palette(palette_name(from))) *to = *c;
    return to;
}
const zge::Vector* TextProperty::vector() const {
    auto* const v = original::text_as_vector();
    if (flags & ForeignText || !value) return v;
    const char* from = value.get();
    for (float* const part : {&v->x, &v->y, &v->z}) from = read_number(from, part);
    return v;
}

// ---- paths in the libraries -----------------------------------------------------------------------------------------------
AssetProperty* AssetProperty::construct(const char* name, Slot* in, const char*) {
    TextProperty::construct(name, in, nullptr);
    table = original::kAssetTable;
    asset = {};
    return this;
}
bool AssetProperty::look_for_asset() {
    const char* const path = text();
    asset = {*path ? guest::to_guest(menus::find(original::menu_library(), path)) : 0};
    return bool(asset);
}
void AssetProperty::read(ScriptReader* r) {
    const Token& t = r->next();
    if (t.kind != Token::Text) return;
    assign_as_class(this, t.text.get());
    asset = {guest::to_guest(menus::find(original::menu_library(), t.text.get()))};
}
void AssetProperty::assign_part_and_find(const char* from, uint32_t length) {
    assign_part(from, length);
    look_for_asset();
}
void AssetProperty::assign_and_find(const char* from) {
    assign(from);
    look_for_asset();
}
addr AssetProperty::object_of(uint32_t kind) {
    if (!asset && !look_for_asset()) return 0;
    return asset->object_of(kind);
}

// ---- lists of texts --------------------------------------------------------------------------------------------------------
TextListProperty* TextListProperty::construct(const char* name, Slot* in, std::nullptr_t) {
    Property::construct(name, in, original::kTextListTable);
    count = 0;
    items = {};
    return this;
}
void TextListProperty::destruct() {
    table = original::kTextListTable;
    clear();
    Slot::destruct();
}
TextListProperty* TextListProperty::destroy(uint32_t with_memory) {
    destruct();
    if (with_memory & 1) release(this);
    return this;
}
void TextListProperty::clear() {
    current = 0;
    if (!items) return;
    for (int32_t i = 0; i < count; ++i) if (TextProperty* const t = items.get()[i].get()) t->remove();
    if (items) release(items.get());
    items = {};
    count = 0;
}
void TextListProperty::create(int32_t wanted) {
    clear();
    if (!wanted) return;
    items = {guest::to_guest(take(uint32_t(wanted) * uint32_t(sizeof(TextProperty))))}; // much more than the pointers need
    count = 0;
    while (count < wanted) {
        auto* t = static_cast<TextProperty*>(take(sizeof(TextProperty)));
        if (t) t->construct(name::ArrayElement, this, nullptr);
        items.get()[count++] = {guest::to_guest(t)};
    }
}
void TextListProperty::set_text(const char* lines) {
    int32_t wanted = 0;
    bool rest = false;
    for (const char* p = lines; *p; ++p) {
        rest = *p != '\n';
        wanted += !rest;
    }
    create(wanted + rest);
    const char* line = lines;
    for (const char* p = lines; *p; ++p) if (*p == '\n') {
        assign_part_as_class(items.get()[current++].get(), line, uint32_t(p - line));
        line = p + 1;
    }
    if (rest && current < count) assign_as_class(items.get()[current++].get(), line);
}
void TextListProperty::read(ScriptReader* r) {
    clear();
    const int32_t from = r->position;
    if (const Token& t = r->here(); t.kind == Token::Whole) {
        ++r->position;
        count = t.whole;                                    // and no texts
    } else if (t.kind == Token::Text) {
        create(1);
        items.get()[0]->Slot::read(r);
        current = 0;
        return;
    } else {                                                // counts them
        run(r);
        r->position = from;
    }
    if (!current) return;
    create(current);
    run(r);
    while (current < count) assign_as_class(items.get()[current++].get(), original::kNoText);
    current = 0;
}
bool TextListProperty::run_statement(ScriptReader* r) {
    if (r->here().kind != Token::Text) return Slot::run_statement(r);
    if (items) items.get()[current]->Slot::read(r);
    else ++r->position;
    ++current;
    return true;
}

// ---- references, scripts ----------------------------------------------------------------------------------------------------
ReferenceProperty* ReferenceProperty::construct(const char* name, Slot* in, std::nullptr_t) {
    Property::construct(name, in, original::kReferenceTable);
    path = {};
    reader = {};
    position = -1;
    return this;
}
void ReferenceProperty::read(ScriptReader* r) {
    path = {};
    if (const uint32_t n = r->here().name; n == zge::name_hash(0, "NULL") || !n) {
        ++r->position;
        reader = {};
        return;
    }
    reader = {guest::to_guest(r)};
    position = r->position;
    r->find_path(this);
}
Slot* ReferenceProperty::slot() {
    Slot* const in = parent ? parent.get() : root();
    if (!reader || position == -1) return path ? menus::find(in, path.get()) : nullptr;
    const int32_t kept = std::exchange(reader->position, position);
    Slot* const s = reader->find_path(in);
    reader->position = kept;
    return s;
}
ScriptProperty* ScriptProperty::construct(const char* name, Slot* in, std::nullptr_t) {
    Property::construct(name, in, original::kScriptTable);
    forget();
    return this;
}
void ScriptProperty::read(ScriptReader* r) {
    object = action(parent.get()) ? parent->parent : parent;
    reader = {guest::to_guest(r)};
    start = r->position;
    r->skip_statement();
    end = r->position - 1;
}
int ScriptProperty::run_for(uint32_t, Slot* instead) {
    Slot* s = instead ? instead : object.get();
    if (reader && object) {
        const int32_t kept = std::exchange(reader->position, start);
        s->run(reader.get());
        reader->position = kept;
        return 1;
    }
    if (!native) return 0;
    native(s ? s : parent.get());
    return 1;
}

// ---- interpolation ------------------------------------------------------------------------------------------------------------
int32_t next_whole(Slot* in, ScriptReader* r) {
    if (r->here().is_name()) {
        Slot* const s = r->find_path(in);
        return s ? s->whole() : 0;
    }
    const Token& t = r->next();
    return t.kind == Token::Whole ? t.whole : t.kind == Token::Number ? int32_t(t.number) : 0;
}
bool next_number(Slot* in, ScriptReader* r, float* to) {
    if (!r->here().is_name()) {
        r->next().give_number(to);
        return true;
    }
    Slot* const s = r->find_path(in);
    *to = s ? s->number() : 0;
    return false;
}
void Property::interpolate_whole(Slot* in, ScriptReader* r) {
    const int32_t from = next_whole(in, r), to = next_whole(in, r);
    float part = 0;
    next_number(in, r, &part);
    Slot::set(int32_t((float(to) - float(from)) * part + float(from)));
}
void Property::interpolate_number(Slot* in, ScriptReader* r) {
    float from = 0, to = 0, part = 0;
    next_number(in, r, &from);
    next_number(in, r, &to);
    // A part that is a number in the script takes the place of `from`, and nothing of the way is done.
    if (r->here().is_name()) next_number(in, r, &part);
    else r->next().give_number(&from);
    Slot::set_number((to - from) * part + from);
}
void Property::interpolate_colour(Slot* in, ScriptReader* r) {
    // Parts that the script does not give: the original mixes what is on its stack. For a property that is not there, `je` at 0x4a51b8 and
    // 0x4a52a7 leaves out the store to [esp + 8] and [esp + 0xc]; a token of another kind leaves out the store of its byte.
    bool is_unset[4] = {};
    const auto next = [&](Colour* to) {
        if (r->here().is_name()) {
            if (Slot* const s = r->find_path(in)) *to = s->colour();
            else std::ranges::fill(is_unset, true);
            return;
        }
        uint8_t* const parts[] = {&to->red, &to->green, &to->blue, &to->alpha};
        for (uint32_t i = 0; i < std::size(parts); ++i) {
            const Token& t = r->next();
            if (t.kind == Token::Whole) *parts[i] = uint8_t(t.whole);
            else if (t.kind == Token::Number) *parts[i] = uint8_t(int32_t(t.number));
            else is_unset[i] = true;
        }
    };
    Colour from{}, to{};
    float part = 0;
    next(&from);
    next(&to);
    next_number(in, r, &part);
    const auto mixed = [part](uint8_t a, uint8_t b) { return uint8_t(int32_t(float(x87(int32_t(b) - a) * part + a))); };
    Slot::set_colour({mixed(from.red, to.red), mixed(from.green, to.green), mixed(from.blue, to.blue), mixed(from.alpha, to.alpha)});
    if (is_fixed() || table != original::kColourTable) return;
    Colour& value = static_cast<ColourProperty*>(this)->value;
    uint8_t* const parts[] = {&value.red, &value.green, &value.blue, &value.alpha};
    for (uint32_t i = 0; i < std::size(parts); ++i) if (is_unset[i]) port::garbage(parts[i], 1);
}
void Property::interpolate_vector(Slot* in, ScriptReader* r) {
    zge::Vector numbers{};                                  // of the last three in the script
    const zge::Vector *from = nullptr, *to = nullptr;
    if (r->here().is_name()) {
        if (Slot* const s = r->find_path(in)) from = s->vector();
    } else r->position += 3, to = &numbers;                 // which are not used
    if (r->here().is_name()) {
        if (Slot* const s = r->find_path(in)) to = s->vector();
    } else {
        for (float* const p : {&numbers.x, &numbers.y, &numbers.z}) r->next().give_number(p);
        to = &numbers;
    }
    float part = 0;
    next_number(in, r, &part);
    if (!from || !to) return;
    const port::Temporary<zge::Vector> v;
    *v = {(to->x - from->x) * part + from->x, (to->y - from->y) * part + from->y, (to->z - from->z) * part + from->z, 0};
    Slot::set_vector(&*v);
}
} // namespace xmn::menus
