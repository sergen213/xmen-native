#pragma once
// Properties: slots with a value, which scripts and the game read and write by path.
#include "menus/slot.h"

namespace xmn::menus {
struct ScriptReader;

struct Property : Slot {                                    // "CZguiProperty"
    void construct(const char* name, Slot* in, addr with_table);
    void read_value(ScriptReader*);                         // one token
    void interpolate_whole(Slot* in, ScriptReader*);        // from, to, part of the way
    void interpolate_number(Slot* in, ScriptReader*);
    void interpolate_colour(Slot* in, ScriptReader*);
    void interpolate_vector(Slot* in, ScriptReader*);
    void skip_interpolation(Slot* in, ScriptReader*);
    bool is_fixed() const { return flags & ReadOnly; }
};
struct WholeProperty : Property {
    using Value = int32_t;
    int32_t value;
    WholeProperty* construct(const char* name, Slot* in, int32_t v);
    void set(int32_t v) { if (!is_fixed()) value = v; }
    void set_number(float v) { if (!is_fixed()) value = int32_t(v); }
    void set_text(const char* v);
    int32_t whole() const { return value; }
    x87 number() const { return value; }
    const char* text() const;
};
struct BoolProperty : WholeProperty {
    BoolProperty* construct(const char* name, Slot* in, int32_t v);
};
template <class T> struct PointerProperty : Property {      // the value belongs to somebody else
    using Value = T*;
    Ptr<T> value;
    void set(int32_t v) { if (!is_fixed()) *value = T(v); }
    void set_number(float v) { if (!is_fixed()) *value = T(int32_t(v)); }
    void set_text(const char* v);
    int32_t whole() const { return int32_t(*value); }
    x87 number() const { return *value; }
    const char* text() const;
};
struct WholePointerProperty : PointerProperty<int32_t> { WholePointerProperty* construct(const char* name, Slot* in, int32_t* v); };
struct BytePointerProperty : PointerProperty<uint8_t> { BytePointerProperty* construct(const char* name, Slot* in, uint8_t* v); };
struct NumberPointerProperty : PointerProperty<float> { NumberPointerProperty* construct(const char* name, Slot* in, float* v); };
template <> inline void PointerProperty<float>::set_number(float v) { if (!is_fixed()) *value = v; }
struct NumberProperty : Property {
    using Value = float;
    float value;
    NumberProperty* construct(const char* name, Slot* in, float v);
    void set(int32_t v) { if (!is_fixed()) value = float(v); }
    void set_number(float v) { if (!is_fixed()) value = v; }
    void set_text(const char* v);
    int32_t whole() const { return int32_t(value); }
    x87 number() const { return value; }
    const char* text() const;
};
struct ColourProperty : Property {
    using Value = Colour;
    Colour value;
    uint32_t palette_name;                                  // its first four letters; 0: the value counts
    ColourProperty* construct(const char* name, Slot* in, Colour v);
    void make_children();                                   // red, green, blue, alpha
    void set(int32_t v);
    void set_number(float v);
    void set_colour(const Colour* v) { if (!is_fixed()) value = *v; }
    void set_vector(const zge::Vector* v);
    void set_text(const char* v);                           // four numbers, or the name of a colour in the palette
    void read(ScriptReader*);
    int32_t whole() const { return value.red; }
    x87 number() const { return value.red; }
    Colour* colour(Colour* to) const;
    const char* text() const;
    const zge::Vector* vector() const;                      // in static memory
    Colour current();                                       // also takes the colour of the palette as its own
};
struct Triple { float x, y, z; };
struct alignas(16) VectorProperty : Property {
    using Value = Triple;
    uint32_t unknown_48[2];
    zge::Vector value;
    VectorProperty* construct(const char* name, Slot* in, Triple v);
    void make_children();                                   // x, y, z
    void set(int32_t v) { if (!is_fixed()) value.x = float(v); }
    void set_number(float v) { if (!is_fixed()) value.x = v; }
    void set_colour(const Colour* v);
    void set_vector(const zge::Vector* v);
    void set_text(const char* v);
    void read(ScriptReader*);
    int32_t whole() const { return int32_t(value.x); }
    x87 number() const { return value.x; }
    Colour* colour(Colour* to) const;
    const char* text() const;
    const zge::Vector* vector() const { return &value; }
};
struct TextProperty : Property {
    using Value = const char*;
    Ptr<char> value;                                        // may be 0
    uint8_t owns_text, unknown_4d[3];                       // see also the flag ForeignText
    TextProperty* construct(const char* name, Slot* in, const char* v);
    void destruct();
    TextProperty* destroy(uint32_t with_memory);
    void set(int32_t v);
    void set_number(float v);
    void set_colour(const Colour* v);
    void set_vector(const zge::Vector* v);
    void set_text(const char* v);                           // by way of assign() of the class
    void assign_part(const char* from, uint32_t length);    // keeps the memory where it is large enough
    void assign(const char* from);
    int32_t whole() const;
    x87 number() const;
    Colour* colour(Colour* to) const;
    const char* text() const;                               // never 0
    const zge::Vector* vector() const;                      // in static memory
};
struct AssetItem;
struct AssetProperty : TextProperty {                       // the path of a picture or font in the libraries
    Ptr<AssetItem> asset;                                   // 0: not looked for, or not there
    AssetProperty* construct(const char* name, Slot* in, const char*);
    void read(ScriptReader*);
    void assign_part_and_find(const char* from, uint32_t length);
    void assign_and_find(const char* from);
    bool look_for_asset();
    addr object_of(uint32_t kind);
    addr material() { return object_of(1); }                // 0 if there is none
    addr font() { return object_of(2); }
};
struct TextListProperty : Property {
    using Value = std::nullptr_t;
    int32_t count;
    int32_t current;                                        // of which the next line comes
    Ptr<Ptr<TextProperty>> items;
    TextListProperty* construct(const char* name, Slot* in, std::nullptr_t);
    void destruct();
    TextListProperty* destroy(uint32_t with_memory);
    void create(int32_t count);
    void clear();
    void set_text(const char* lines);
    void read(ScriptReader*);
    bool run_statement(ScriptReader*);
    const char* text() { return items.get()[current]->Slot::text(); }
    const char* text_of(int32_t i) { return items.get()[i]->Slot::text(); }
};
struct ReferenceProperty : Property {                       // names another slot
    using Value = std::nullptr_t;
    Ptr<const char> path;                                   // or, if 0, a place in a script
    Ptr<ScriptReader> reader;
    int32_t position;                                       // -1: none
    ReferenceProperty* construct(const char* name, Slot* in, std::nullptr_t);
    void read(ScriptReader*);
    Slot* slot();
    Component* component() { return menus::component(slot()); } // 0 if it is none
    Property* property() { return menus::property(slot()); }
    bool is_empty() const { return !reader && !path; }
};
struct ScriptProperty : Property {                          // "OnCreate" and the like
    using Value = std::nullptr_t;
    int32_t start, end;                                     // in the script
    Ptr<ScriptReader> reader;
    Ptr<Slot> object;                                       // whose names the script uses
    zge::Callback<void(Slot*)> native;                      // instead of a script
    ScriptProperty* construct(const char* name, Slot* in, std::nullptr_t);
    void forget() { start = end = 0, reader = {}, object = {}, native = {}; }
    void read(ScriptReader*);
    int run_for(uint32_t, Slot* instead);                   // instead 0: for `object`. 0: there is nothing to run
    int run_now(Slot* instead = nullptr, uint32_t passed_on = 0) { return port::virtual_call<int>(this, 16, passed_on, instead); }
};
static_assert(sizeof(WholeProperty) == 0x4c && sizeof(WholePointerProperty) == 0x4c && sizeof(NumberProperty) == 0x4c && sizeof(ColourProperty) == 0x50 && sizeof(VectorProperty) == 0x60 && offsetof(VectorProperty, value) == 0x50);
static_assert(sizeof(TextProperty) == 0x50 && sizeof(AssetProperty) == 0x54 && sizeof(TextListProperty) == 0x54 && sizeof(ReferenceProperty) == 0x54 && sizeof(ScriptProperty) == 0x5c);

// The class of the property decides what else happens.
inline void assign_part_as_class(TextProperty* t, const char* from, uint32_t length) { port::virtual_call<void>(t, 16, from, length); }
inline void assign_as_class(TextProperty* t, const char* from) { port::virtual_call<void>(t, 17, from); }

// Numbers in texts, as the menus read them: spaces and "{" may stand in front. They return the place behind the number, or 0.
const char* read_whole(const char* from, int32_t* to);
const char* read_number(const char* from, float* to);
uint32_t palette_name(const char*);                         // its first four letters in one number

// Interpolation takes each number from the next token, or from the property that the token names.
int32_t next_whole(Slot* in, ScriptReader*);
bool next_number(Slot* in, ScriptReader*, float* to);       // false: it was a property
} // namespace xmn::menus
