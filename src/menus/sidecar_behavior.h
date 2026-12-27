#pragma once
// What the parts of a picture of the front end do ("SidecarSDK::C...Behavior"). The library makes one for each part through a factory, and
// tells it by events when it is drawn, moved or measured.
#include "menus/sidecar_draw.h"
#include "menus/sidecar_text.h"

namespace xmn::menus::sidecar {
struct Event {
    enum Code : uint32_t { Draw = 2, SetPlace = 3, GetPlace = 4, SetText = 5, GetText = 6, StartFilm = 12, StopFilm = 13, Measure = 15, SetSize = 16, SetTextNumber = 21 };
    uint32_t code, bytes;
    union {
        Area bounds;
        struct { float x, y; } place;                       // or a size
        struct { Ptr<char16_t> text; int32_t length; } text; // length without the 0
        uint32_t text_number;
    };
    Event() : code(0), bytes(0), bounds{} {}
};
static_assert(sizeof(Event) == 0x18);
struct Resources {                                          // of the package
    enum Function : uint32_t { Context = 1, TextTable = 4, ResourceOf = 5 };
    addr table;
    RenderContext* context() { return port::virtual_call<RenderContext*>(this, Context); }
    Resource* resource(uint32_t number) { return port::virtual_call<Resource*>(this, ResourceOf, number); } // the caller has to give it back
    const uint32_t* text(uint32_t number) { return port::virtual_call<const uint32_t*>(this, TextTable, number); }
};
struct Part {                                               // of a picture
    enum Function : uint32_t { DrawIt = 0, Tell = 4, ResourcesOf = 6, Count = 11, Child = 12 };
    addr table;
    Resources* resources() { return port::virtual_call<Resources*>(this, ResourcesOf); }
    uint32_t count() { return port::virtual_call<uint32_t>(this, Count); }
    Part* child(uint32_t i) { return port::virtual_call<Part*>(this, Child, i); }
    void draw_children();
};

template <class Style> struct Behavior {
    addr table;
    Ptr<Style> style;                                       // belongs to the library
};
struct CanvasStyle { float width, height; uint32_t cuts; Tint fill; };
struct TransformStyle { float x, y, across, down; Tint tint; };
struct ImageStyle { uint32_t picture; };
struct SceneStyle { float width, height; };
struct TextStyle {
    float width;                                            // 0: does not wrap
    uint32_t unknown_04;
    int32_t across, down;
    uint32_t unknown_10, text, font;
    float shadow_x, shadow_y;
    Tint shadow;
};

struct Canvas : Behavior<CanvasStyle> { bool hear(Part*, Event*); };
struct Transform : Behavior<TransformStyle> { bool hear(Part*, Event*); };
struct Image : Behavior<ImageStyle> { bool hear(Part*, Event*); };
struct Scene : Behavior<SceneStyle> { bool hear(Part*, Event*); };
struct Model : Behavior<const uint8_t> { bool hear(Part*, Event*); };
struct FullFilm : Behavior<const uint8_t> { bool hear(Part*, Event*); };
struct WindowFilm : Behavior<const uint8_t> { bool hear(Part*, Event*); };
struct Mesh : Behavior<const uint8_t> {
    uint32_t never_set;                                     // always 0, so the original never loads what it wants to draw
    bool hear(Part*, Event*);
};
struct Nothing { addr table; bool hear(Part*, Event*) { return false; } };
struct Text {
    addr table;
    uint32_t number;                                        // in the text table
    Ptr<char16_t> own;                                      // instead of that
    Ptr<const char16_t> of_table;
    TextLayout layout;
    Ptr<const TextStyle> style;

    Text* construct(const TextStyle*);
    void destruct();
    bool hear(Part*, Event*);
    void set_font(Part*);
    void prepare(Part*);
    void text(Part*, Ptr<const char16_t>* to, int32_t* length);
    void draw(Part*, float x, float y);
};
static_assert(sizeof(Text) == 0x40 && sizeof(Mesh) == 0xc);

struct Factory {
    enum Function : uint32_t { AddUser = 0, RemoveUser = 1, Create = 2 };
    addr table;
    uint32_t users;
};
struct Kind { addr table, factory_table; OriginalText source; uint32_t made_at, deleted_at; }; // of a behavior; the last two are lines
struct Guid { uint8_t bytes[16]; void read(const char*); }; // "{834F4F07-...}"; the library compares them
void register_behaviors();
} // namespace xmn::menus::sidecar
