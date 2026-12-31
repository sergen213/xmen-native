#pragma once
// The named values that pictures show and change ("Options/Audio/Music_Volume"): a tree of folders and values. A user interface has one,
// which can mount the trees of others. Elements, scripts and the program hear of changes.
#include "sidecar/containers.h"

namespace xmn::sidecar {
struct Element;
struct Property;
struct UserInterface;

struct Property {                                           // a folder; the value classes add their value
    enum Kind : int32_t { Folder = -1, Text = 0, Number = 1, Decimal = 2 };
    enum Function : uint32_t { RemoveElement = 0, Delete = 1 };
    static constexpr addr kFolderTable = 0x7f717c, kTextTable = 0x7f7194, kNumberTable = 0x7f7184, kDecimalTable = 0x7f718c, kChildrenTable = 0x7f70e4, kElementsTable = 0x7f70e8,
        kListenersTable = 0x7f70ec, kInterfaceTable = 0x7f6858;
    using Children = Map<String, Ptr<Property>>;
    addr table;
    int32_t kind;
    Children children;                                      // by name; in order, the longer of "ab" and "abc" first
    Set<addr> elements;                                     // Element*: get PropertyChanged and are told of the end
    Set<addr> listeners;                                    // PropertyListener*
    Ptr<Property> parent;
    uint32_t ordinal;                                       // how many the folder had before this one; kept without gaps

    Property* construct_folder();
    void destruct_folder();                                 // the folder's part of every destructor
    void remove_element(Element*);
};
static_assert(sizeof(Property) == 0x28 && offsetof(Property, elements) == 0x10 && offsetof(Property, parent) == 0x20);
struct TextProperty : Property {
    Ptr<char16_t> text;
    uint32_t length;                                        // without the 0
    TextProperty* construct();
    void destruct();
    void set_text(const char16_t* from, uint32_t count);
};
struct NumberProperty : Property {
    int32_t value;
    NumberProperty* construct();
    void destruct();
};
struct DecimalProperty : Property {
    float value;
    DecimalProperty* construct();
    void destruct();
};
static_assert(sizeof(TextProperty) == 0x30 && sizeof(NumberProperty) == 0x2c && sizeof(DecimalProperty) == 0x2c);

// Hears of changes: of one folder or value, or of a whole tree. The front end and the scripts have classes of their own.
struct PropertyListener {
    enum Function : uint32_t { Added = 0, Removed = 1, DecimalChanged = 2, NumberChanged = 3, TextChanged = 4 }; // Added(path, name, kind), TextChanged(path, text, length)
    addr table;
};

struct PropertyTree {
    enum Function : uint32_t { KindOf = 0, CountChildren = 1, NameOfChild = 2, Add = 3, Remove = 4, SetDecimal = 5, SetNumber = 6, SetText = 7, DecimalOf = 8, Number = 9, Text = 10,
        Listen = 11, Unlisten = 12, Attach = 13, Detach = 14, Mount = 15, Unmount = 16 };
    static constexpr addr kTable = 0x7f7138, kInterfaceTable = 0x7f70a0;
    addr table;
    Ptr<Property> root;
    Set<addr> listeners;                                    // PropertyListener*: hear of every change
    ValueList<addr> mounted;                                // PropertyTree*: looked through first
    Ptr<UserInterface> texts;                               // looks up the texts of values that a package brings

    // A call through the table, as the program does it.
    template <class... A> bool call(Function f, A... args) { return port::virtual_call<int>(this, f, args...) == 1; }

    PropertyTree* construct();
    void destruct();
    // A path is names separated by '/'; "" is the root. Each function answers 1, or 0 if it cannot.
    Property* find(const char* path);
    Property* find_below(const char* path, Property* folder);
    int32_t kind_of(const char* path, int32_t* kind);
    int32_t count_children(const char* path, uint32_t* count);
    const char* name_of_child(const char* path, uint32_t ordinal); // 0 if there is none
    int32_t add(const char* path, const char* name, int32_t kind); // `path` ends in '/' or is ""
    int32_t remove(const char* path);
    int32_t set_number(const char* path, int32_t value);
    int32_t set_decimal(const char* path, float value);
    int32_t set_text(const char* path, const char16_t* text, uint32_t length);
    int32_t number(const char* path, int32_t* value);
    int32_t decimal(const char* path, float* value);
    int32_t text(const char* path, char16_t* to, uint32_t* room); // room: of `to`; becomes the length
    int32_t listen(const char* path, PropertyListener*);      // without a path: to the whole tree
    int32_t unlisten(const char* path, PropertyListener*);    // 0 if it does not
    int32_t attach(const char* path, Element*);
    int32_t detach(const char* path, Element*);
    int32_t mount(addr tree);
    int32_t unmount(addr tree);
    int32_t notify(const char* path, Property*, uint32_t change); // the elements attached to that property

    // What a package holds, below `folder_number`, as a new tree of properties.
    int32_t load(const uint8_t* package_data, uint32_t folder_number, Ptr<Property>* made);
    int32_t load_from(UserInterface* texts_of, void* resource);
};
static_assert(sizeof(PropertyTree) == 0x1c && offsetof(PropertyTree, mounted) == 0x10 && offsetof(PropertyTree, texts) == 0x18);
} // namespace xmn::sidecar
