#pragma once
// An element of a picture of the front end ("SidecarSDK::CElement", table 0x7f6f50). It has no look of its own: its behaviors hear what
// happens to it (drawing, moving, a changed property) and its children are drawn after them.
#include "sidecar/containers.h"

namespace xmn::sidecar {
struct Element;
struct Property;
struct UserInterface;

struct Area { float left, top, right, bottom; };

// What elements and their behaviors are told. `bytes` is the size of the used part, which a delayed event is copied by.
struct ElementEvent {
    enum Code : uint32_t { Loaded = 0, Destroy = 1, Draw = 2, SetPlace = 3, GetPlace = 4, SetText = 5, GetText = 6, Created = 10, PropertyChanged = 11, StartFilm = 12, StopFilm = 13,
        Measure = 15, SetSize = 16, SetTextNumber = 21, MoveInParent = 22 };
    uint32_t code, bytes;
    union {
        Area bounds;
        struct { float x, y; } place;                       // or a size
        struct { Ptr<char16_t> text; int32_t length; } text; // length without the 0
        struct { Ptr<const char> path; uint32_t change; } property; // change: 0 value, 1 added, 2 removed
        Ptr<Element> element;                               // Created
        uint32_t text_number;
        int32_t places;                                     // MoveInParent: forward or back
    };
    ElementEvent() : code(0), bytes(0), bounds{} {}
    ElementEvent(uint32_t of, uint32_t size) : code(of), bytes(size), bounds{} {}
};
static_assert(sizeof(ElementEvent) == 0x18);

// "IBehavior": the game's own classes (Canvas, Transform, Image, Text, ... in src/menus) and those of the library (scripts, animation,
// packages) share these two slots.
struct ElementBehavior {
    enum Function : uint32_t { Hear = 0, Release = 1 };     // Hear(element, event): true ends the event
    addr table;
};

// What Element::follow walks: steps down the tree. A step below 0 is a child with the id -1 - step, any other one the child at that place.
struct ElementPath {
    uint32_t count;
    int32_t steps[1];                                       // count of them
};

struct Element {
    enum Function : uint32_t { Draw = 0, SetVisible = 1, IsVisible = 2, IsCreated = 3, Send = 4, Post = 5, Ui = 6, Parent = 7, CreateChild = 8, Id = 9, Index = 10, ChildCount = 11,
        Child = 12, ChildById = 13, Follow = 14, Data = 15, Destroy = 16, Watch = 17, Unwatch = 18 };
    static constexpr addr kTable = 0x7f6f50, kInterfaceTable = 0x7f6ef8, kDataTable = 0x7f6f44, kWatchedTable = 0x7f6f48;
    addr table;
    uint32_t behavior_count;
    Ptr<Ptr<ElementBehavior>> behaviors;
    Map<uint32_t, Ptr<uint8_t>> data;                       // the block of each behavior, by the number of its kind
    Vector<Ptr<Element>> children;
    Ptr<UserInterface> ui;
    Ptr<Element> parent;
    uint32_t id, index;                                     // index: place among the children of the parent
    uint8_t is_visible, is_created;
    uint16_t unused_32;
    Set<addr> watched;                                      // Property*: those that tell this element of changes

    Element* construct(Element* in, uint32_t element_id, bool is_detached);
    void destruct();
    int32_t create(UserInterface*, const uint8_t* element_data); // behaviors and children from the package; 0 if one fails
    void destroy();                                         // with its children; the user interface frees it later
    void draw();
    bool send(ElementEvent*);
    void post(ElementEvent*);                               // sent later
    void set_visible(bool shown) { is_visible = shown; }
    bool visible() const { return is_visible != 0; }
    bool created() const { return is_created != 0; }
    UserInterface* owner() const { return ui.get(); }
    Element* parent_element() const { return parent.get(); }
    Element* create_child(uint32_t child_id);
    uint32_t id_number() const { return id; }
    uint32_t index_in_parent() const { return index; }
    uint32_t child_count() const { return children.count; }
    Element* child(uint32_t at) const;                      // 0 behind the last one
    Element* child_by_id(uint32_t child_id);
    void* follow(const ElementPath*);                       // 0 if a step leads nowhere
    uint8_t* data_of(uint32_t number) const;
    int32_t watch(addr property);                           // 0 if it does already
    int32_t unwatch(addr property);
};
static_assert(sizeof(Element) == 0x3c && offsetof(Element, data) == 0xc && offsetof(Element, children) == 0x14 && offsetof(Element, ui) == 0x20 && offsetof(Element, index) == 0x2c
    && offsetof(Element, is_visible) == 0x30 && offsetof(Element, watched) == 0x34);
} // namespace xmn::sidecar
