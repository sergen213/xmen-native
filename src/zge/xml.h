#pragma once
// The XML reader of the engine. It knows two forms: text, of which it keeps the places of all elements, and "ZXBF", a compiled form that is
// used in place. Its user walks through the elements like through folders: next, into, out_of.
#include "zge/string.h"
#include <cstddef>
#include <utility>

namespace xmn::zge {
struct ElementPlace {                                   // of one element in the text
    int32_t start, start_end;                           // '<' and '>' of the first tag
    int32_t end, end_end;                               // '<' and '>' of the last tag; <a/>: '/' and '>'
    int32_t next;                                       // where the text goes on: the next '<'
    int32_t parent, child, sibling;                     // numbers of elements, 0: none
};
struct PlaceArray {                                     // pointers to places on the heap
    addr table;
    uint32_t count, capacity, growth;
    Ptr<Ptr<ElementPlace>> items;

    PlaceArray* create(uint32_t capacity, uint32_t growth);
    void clear();
    void resize(uint32_t count);                        // new ones are zero
    void push_back(const ElementPlace*);
    void reserve(uint32_t capacity);
    ElementPlace& operator[](uint32_t i) const { return *items.get()[i]; }
};
static_assert(sizeof(ElementPlace) == 0x20 && sizeof(PlaceArray) == 0x14);

struct CompiledAttribute { uint32_t name; Ptr<const char> text; };
struct CompiledElement {
    uint32_t name;                                      // name_hash
    Ptr<CompiledElement> parent;
    uint16_t child_count, attribute_count;
    Ptr<Ptr<CompiledElement>> children;
    Ptr<CompiledAttribute> attributes;
};
struct CompiledXml {                                    // the file; its offsets become pointers
    char magic[4];
    uint16_t version[2];
    uint32_t size;
    uint16_t root_count, unknown_e;
    Ptr<CompiledElement> roots[1];
};
static_assert(sizeof(CompiledElement) == 0x14 && offsetof(CompiledXml, roots) == 0x10);

struct XmlToken {                                       // a word, a text between quotes or one of <>=\/?!
    int32_t first, last, next;                          // first and last character; where to go on
    uint8_t quoted;
};

bool token_is(const XmlToken&, const char* text, const char* name); // the token of this text is the name

struct XmlDocument {
    enum Flag : uint32_t { Compiled = 1, DepthOne = 2, Depth = 0x1fffffe };
    addr table;
    String text;
    Ptr<CompiledXml> compiled;
    uint32_t flags;
    String error;
    PlaceArray places;                                  // 0 is the document itself
    int32_t current, child;                             // where the walk stands: element and its child; from 1
    int32_t used;                                       // of places
    Ptr<CompiledElement> parent;                        // of current, when compiled

    XmlDocument* create();
    void destroy();
    void rewind();
    bool load(const char* path);                        // prefers the text; without one, or when told so, the .xbf beside it
    bool set(const char* content);                      // copies it. 0: empty
    // The walk. A name of 0 takes any element.
    bool next(const char* name);                        // the next one on this level
    bool into();                                        // the child that next_child found, or the first one
    bool next_child(const char* name);
    bool out_of();
    // What the current element holds. Both strings are made at `to`.
    String* name(String* to) const;
    uint32_t hashed_name() const;                       // 0 at the start
    String* attribute(String* to, const char* name) const; // "" if there is none

    // Reading of the text form.
    bool next_token(XmlToken*) const;                   // false at the end of the text
    bool seek(int32_t* at, char) const;
    int32_t parse_element(int32_t parent);              // its number; 0: the parent ends here, -1: error
    int32_t find_element(const char* name, int32_t after, int32_t parent) const;
    bool find_attribute(XmlToken*, const char* name) const; // token: its value
    String* name_of(String* to, int32_t element) const;
    String* attribute_of(String* to, const char* name, int32_t element) const;
    String* plain_text(String* to, int32_t first, int32_t last) const; // with &lt; and the like replaced
private:
    int32_t fail(const char* message, const char* name = "", const char* more = ""); // always -1
    std::pair<Ptr<CompiledElement>*, int32_t> level(const CompiledElement* of) const;
    CompiledElement* element() const { return level(parent.get()).first[current - 1].get(); }
    void move_depth(int32_t by) { flags = (flags & ~Depth) | ((flags + uint32_t(by) * DepthOne) & Depth); }
};
static_assert(sizeof(XmlDocument) == 0xd0 && offsetof(XmlDocument, error) == 0x5c && offsetof(XmlDocument, places) == 0xac && offsetof(XmlDocument, parent) == 0xcc);

// Values of attributes. All tell whether there was a usable one.
bool read_number(XmlDocument*, const char* name, int32_t fallback, int32_t* to); // a missing attribute counts as usable
bool read_byte(XmlDocument*, const char* name, uint8_t fallback, uint8_t* to);
bool read_flag(XmlDocument*, const char* name, int32_t fallback, int32_t* to);   // 1, 0, true, false or a number
bool read_name(XmlDocument*, const char* name, uint32_t fallback, uint32_t* to, char* text); // its hash; the text only if wanted
// A number, or range(a, b), random(a, b): the middle, and in `spread` the way to either end.
bool read_range(XmlDocument*, const char* name, float fallback, float* to, float* spread);
// "name(a, b, c, d)": the number of arguments, 0 if it is none. The results lie in static memory.
int split_call(const char* text, Ptr<const char>* name, Ptr<Ptr<const char>>* arguments);
} // namespace xmn::zge
