#include "zge/xml.h"
#include "zge/memory.h"
#include "zge/original.h"
#include "zge/text.h"
#include <cstdio>
#include <cstring>
#include <strings.h>

namespace xmn::zge {
using guest::ref;
// ---- places ------------------------------------------------------------------------------------------------------
PlaceArray* PlaceArray::create(uint32_t wanted, uint32_t steps) {
    capacity = wanted;
    table = original::kPlaceArrayTable;
    count = 0;
    items = ptr_to(static_cast<Ptr<ElementPlace>*>(operator_new(wanted * 4)));
    for (uint32_t i = 0; i < capacity; ++i) items.get()[i] = {};
    growth = steps;
    return this;
}
void PlaceArray::clear() {
    for (uint32_t i = 0; i < count; ++i) {
        Ptr<ElementPlace>& place = items.get()[i];
        if (!place) continue;
        operator_delete(place.get());
        place = {};
    }
    count = 0;
}
void PlaceArray::reserve(uint32_t wanted) {
    if (wanted <= capacity) return;
    capacity = wanted;
    auto* const bigger = static_cast<Ptr<ElementPlace>*>(operator_new(wanted * 4));
    for (uint32_t i = 0; i < count; ++i) bigger[i] = items.get()[i];
    operator_delete(items.get());
    items = ptr_to(bigger);
}
void PlaceArray::push_back(const ElementPlace* place) {
    if (count == capacity) reserve(growth + capacity);
    auto* const copy = static_cast<ElementPlace*>(operator_new(sizeof(ElementPlace)));
    if (copy) *copy = *place;
    items.get()[count++] = ptr_to(copy);
}
void PlaceArray::resize(uint32_t wanted) {
    if (wanted > capacity) reserve(wanted);
    if (wanted < count) {
        for (uint32_t i = wanted; i < count; ++i) operator_delete(items.get()[i].get());
        count = wanted;
    }
    const ElementPlace empty{};
    while (count < wanted) push_back(&empty);
}

// ---- document ------------------------------------------------------------------------------------------------------
XmlDocument* XmlDocument::create() {
    table = original::kXmlDocumentTable;
    text.create("");
    compiled = {};
    flags &= ~Compiled;
    error.create("");
    places.create(10, 10);
    parent = {};
    set(nullptr);
    return this;
}
void XmlDocument::destroy() {
    table = original::kXmlDocumentTable;
    set(nullptr);
    places.table = original::kPlaceArrayTable;
    places.clear();
    operator_delete(places.items.get());
    error.destroy();
    text.destroy();
}
void XmlDocument::rewind() {
    current = child = 0;
    flags &= ~Depth;
    parent = {};
}
namespace {
template <class T> void relocate(Ptr<T>& p, addr base) { if (p) p.value += base; }
void relocate(CompiledElement* e, addr base) {
    relocate(e->parent, base);
    relocate(e->attributes, base);
    for (uint32_t i = 0; i < e->attribute_count; ++i) e->attributes.get()[i].text.value += base;
    relocate(e->children, base);
    for (uint32_t i = 0; i < e->child_count; ++i) {
        Ptr<CompiledElement>& child = e->children.get()[i];
        child.value += base;
        relocate(child.get(), base);
    }
}
} // namespace
bool XmlDocument::set(const char* content) {
    used = 1;
    rewind();
    const auto empty_text = [this] {
        if (!text.text) { text.capacity = String::kLocal - 1; text.text = ptr_to(&text.local[0]); }
        *text.text = 0;
        text.length = 0;
    };
    const auto drop_compiled = [this] { engine_heap().release(compiled.get()); compiled = {}; };
    if (!content) {
        if (flags & Compiled) drop_compiled();
        empty_text();
    } else {
        if (compiled) drop_compiled();
        if (std::strncmp(content, "ZXBF", 4) == 0) {
            const uint32_t size = reinterpret_cast<const CompiledXml*>(content)->size;
            Heap& heap = engine_heap();
            compiled = ptr_to(size ? static_cast<CompiledXml*>(heap.allocate(16, size)) : nullptr);
            std::memcpy(compiled.get(), content, size);
            const addr base = guest::to_guest(compiled.get());
            for (uint32_t i = 0; i < compiled->root_count; ++i) {
                compiled->roots[i].value += base;
                relocate(compiled->roots[i].get(), base);
            }
            flags |= Compiled;
            empty_text();
        } else {
            const TemporaryString copy(content);
            text.assign(*copy);
            flags &= ~Compiled;
        }
    }
    bool good = false;
    if (flags & Compiled) good = true;
    else {
        const uint32_t wanted = (text.length >> 6) + 8;
        if (int32_t(places.count) < int32_t(wanted)) places.resize(wanted);
        if (text.length) {
            places[0] = {};
            const int32_t first = parse_element(0);
            if (first > 0) { places[0].child = first; good = true; }
        }
        if (!good) { places[0] = {}; used = 1; }
    }
    rewind();
    return good;
}
bool XmlDocument::load(const char* path) {
    struct Path { char text[256]; };
    port::Temporary<Path> beside;
    const char* const dot = std::strrchr(path, '.');
    std::snprintf(beside->text, sizeof beside->text, "%.*s.xbf", int(dot ? dot - path : 0), path);
    const char* file_name = beside->text;
    if (!ref<uint32_t>(original::kPreferCompiled)) {
        port::Temporary<int32_t> exists;
        original::file_exists(path, &*exists, 0);
        if (*exists) file_name = path;
    }
    void* const file = original::open_file(file_name, 1, 0);
    if (!file) { set(nullptr); return false; }
    port::Temporary<uint32_t> size;
    *size = 0;
    original::file_size(file, &*size);
    Heap& heap = engine_heap();
    char* const content = *size + 1 ? static_cast<char*>(heap.allocate_high(16, *size + 1)) : nullptr;
    bool good = false;
    if (original::read_file(file, content, *size, 0)) {
        content[*size] = 0;
        good = set(content);
    }
    original::close_file(file, 0);
    engine_heap().release(content);
    if (!good) set(nullptr);
    return good;
}

// ---- walk --------------------------------------------------------------------------------------------------------------
std::pair<Ptr<CompiledElement>*, int32_t> XmlDocument::level(const CompiledElement* of) const {
    if (of) return {of->children.get(), of->child_count};
    return {compiled->roots, compiled->root_count};
}
namespace {
int32_t find_compiled(std::pair<Ptr<CompiledElement>*, int32_t> level, const char* name, int32_t after) { // from 1; 0: none
    const uint32_t wanted = name ? name_hash(0, name) : 0;
    for (int32_t i = after + 1; i <= level.second; ++i) if (!wanted || level.first[i - 1]->name == wanted) return i;
    return 0;
}
} // namespace
bool XmlDocument::next(const char* name) {
    int32_t found;
    if (flags & Compiled) found = find_compiled(level(parent.get()), name, current);
    else {
        if (!places.count) return false;
        found = find_element(name, current, places[current].parent);
    }
    if (!found) return false;
    current = found;
    child = 0;
    return true;
}
bool XmlDocument::next_child(const char* name) {
    if (!current) next(nullptr);
    if (flags & Compiled) {
        const CompiledElement* const e = element();
        const int32_t found = find_compiled({e->children.get(), e->child_count}, name, child);
        if (!found) return false;
        child = found;
        return true;
    }
    const int32_t found = find_element(name, child, current);
    if (!found) return false;
    child = found;
    current = places[found].parent;
    return true;
}
bool XmlDocument::into() {
    if (!child) next_child(nullptr);
    if (!child) return false;
    if (flags & Compiled) parent = ptr_to(element());
    current = child;
    move_depth(1);
    child = 0;
    return true;
}
bool XmlDocument::out_of() {
    if (flags & Compiled) {
        CompiledElement* const from = parent.get();
        if (!from) return false;
        const auto [list, count] = level(from->parent.get());
        int32_t i = 0;
        while (i < count && list[i].get() != from) ++i;
        parent = from->parent;
        child = current;
        current = i + 1;
    } else {
        if (!current || !places[current].parent) return false;
        child = current;
        current = places[current].parent;
    }
    move_depth(-1);
    return true;
}
String* XmlDocument::name(String* to) const {
    if (!(flags & Compiled)) return name_of(to, current);
    const TemporaryString none("");                     // the compiled form has only the hashes
    return to->create(*none);
}
uint32_t XmlDocument::hashed_name() const {
    if (flags & Compiled) return current ? element()->name : 0;
    const TemporaryString text;
    name(&*text);
    return name_hash(0, text->text.get());
}
String* XmlDocument::attribute(String* to, const char* name) const {
    if (!(flags & Compiled)) return attribute_of(to, name, current);
    const TemporaryString value("");
    if (current) {
        const CompiledElement* const e = element();
        const uint32_t wanted = name ? name_hash(0, name) : 0;
        for (uint32_t i = 0; i < e->attribute_count; ++i) {
            if (wanted && e->attributes.get()[i].name != wanted) continue;
            const TemporaryString found(e->attributes.get()[i].text.get());
            value->assign(*found);
            break;
        }
    }
    return to->create(*value);
}

// ---- text form -----------------------------------------------------------------------------------------------------------
namespace {
// Two texts of the program that it makes at the first use.
const String& character_set(uint32_t flag, addr object, const char* characters, addr end) {
    auto& made = ref<uint32_t>(original::kCharacterSetsMade);
    auto& set = ref<String>(object);
    if (!(made & flag)) {
        made |= flag;
        set.create(characters);
        original::c_atexit(end);
    }
    return set;
}
bool contains(const String& set, char c) { return std::memchr(set.text.get(), c, set.length); }
struct Entity5 { char character; const char* text; };
constexpr Entity5 kEntities[] = {{'<', "lt;"}, {'&', "amp;"}, {'>', "gt;"}, {'\'', "apos;"}, {'"', "quot;"}};
} // namespace
bool XmlDocument::seek(int32_t* at, char c) const {
    const auto end = int32_t(text.length);
    if (*at < end) while (text.text.get()[*at] != c && ++*at < end) {}
    return *at != end;
}
bool XmlDocument::next_token(XmlToken* token) const {
    const String& spaces = character_set(1, original::kSpaces, " \t\n\r", original::kForgetSpaces);
    const String& signs = character_set(2, original::kSigns, "<>=\\/?!", original::kForgetSigns);
    const char* const t = text.text.get();
    const auto end = int32_t(text.length);
    int32_t at = token->next;
    while (at < end && contains(spaces, t[at])) ++at;
    token->quoted = 0;
    if (at < end && t[at] == '"') {
        token->first = ++at;
        seek(&at, '"');
        token->last = at - 1;
        if (at < end) ++at;
        token->quoted = 1;
    } else if (at < end) {
        token->first = at;
        while (at < end && !contains(signs, t[at]) && !contains(spaces, t[at])) ++at;
        if (at == token->first) ++at;                   // one of the signs
        token->last = at - 1;
    }
    token->next = at;
    return at < end;
}
bool token_is(const XmlToken& token, const char* text, const char* name) {
    const int32_t length = token.last - token.first + 1;
    if (std::strncmp(text + token.first, name, uint32_t(length)) != 0) return false;
    return !name[length] || std::strchr(" =/[", name[length]);
}
int32_t XmlDocument::fail(const char* message, const char* name, const char* more) {
    char line[512];
    std::snprintf(line, sizeof line, "%s%s%s", message, name, more);
    const TemporaryString copy(line);
    error.assign(*copy);
    --used;
    return -1;
}
int32_t XmlDocument::parse_element(int32_t of) {
    if (used == int32_t(places.count)) places.resize(uint32_t(used / 2 + used));
    const int32_t index = used++;
    const auto here = [&]() -> ElementPlace& { return places[uint32_t(index)]; };
    const auto outer = [&]() -> ElementPlace& { return places[uint32_t(of)]; };
    here().start = outer().end;
    here().next = outer().start_end + 1;
    here().parent = of;
    here().child = here().sibling = 0;

    XmlToken token{.first = 0, .last = -1, .next = 0, .quoted = 0};
    const TemporaryString name("");
    int32_t at = outer().end;
    while (name->length < 1) {                          // until a tag with a name; comments and the like are skipped
        here().start = at;
        if (!seek(&here().start, '<')) return fail("Element tag not found");
        outer().end = here().start;
        token.next = here().start + 1;
        if (!next_token(&token)) return fail("Abrupt end within tag");
        if (token.quoted) return fail("Tag starts with quote");
        const char* const t = text.text.get() + token.first;
        const char* last = ">";
        if (*t == '?') last = "?>";
        else if (*t == '!') {
            if (token.first + 1 < int32_t(text.length)) last = t[1] == '[' ? "]]>" : t[1] == '-' ? "-->" : ">";
        } else if (*t == '/') {                         // the last tag of the parent
            --used;
            return 0;
        } else {
            const TemporaryString found;
            if (token.first > token.last) found->create("");
            else part(&*found, text, uint32_t(token.first), uint32_t(token.last + 1));
            name->assign(*found);
        }
        at = text.find(uint32_t(token.next), last);
        if (at == -1) return fail("End of tag not found");
    }
    here().start_end = at;
    if (text.text.get()[at - 1] == '/') {
        here().end = at - 1;
        here().end_end = at;
    } else {
        here().end = at + 1;
        int32_t last = 0, next;
        while ((next = parse_element(index)) > 0) {
            (last ? places[uint32_t(last)].sibling : here().child) = next;
            last = next;
            here().end = places[uint32_t(next)].end_end + 1;
        }
        if (next == -1) return -1;
        if (!seek(&here().end, '<')) return fail("End tag of ", name->text.get(), " element not found");
        token.next = here().end + 1;
        token.first = 0;
        int32_t count = 0;                              // of the parts of </name>
        while (next_token(&token)) {
            ++count;
            if (token.quoted) continue;
            const char c = text.text.get()[token.first];
            if (count == 1 && c != '/') return fail("Expecting end tag of element ", name->text.get());
            if (count == 2 && !token_is(token, text.text.get(), name->text.get())) return fail("End tag does not correspond to ", name->text.get());
            if (c == '>') break;
        }
        if (token.first > token.last || count < 2) return fail("End tag not completed for element ", name->text.get());
        here().end_end = token.first;
    }
    here().next = here().end_end;
    seek(&here().next, '<');
    return index;
}
int32_t XmlDocument::find_element(const char* name, int32_t after, int32_t of) const {
    int32_t i = after ? places[uint32_t(after)].sibling : places[uint32_t(of)].child;
    if (!name || !*name) return i;
    for (; i; i = places[uint32_t(i)].sibling) {
        XmlToken token{.first = 0, .last = -1, .next = places[uint32_t(i)].start + 1, .quoted = 0};
        next_token(&token);
        if (token_is(token, text.text.get(), name)) return i;
    }
    return 0;
}
String* XmlDocument::name_of(String* to, int32_t element) const {
    XmlToken token{.first = 0, .last = -1, .next = places[uint32_t(element)].start + 1, .quoted = 0};
    if (element && next_token(&token) && token.first <= token.last) return part(to, const_cast<String&>(text), uint32_t(token.first), uint32_t(token.last + 1));
    return to->create("");
}
bool XmlDocument::find_attribute(XmlToken* token, const char* name) const {
    int32_t found = 0;                                  // number of the token with the name; the value comes two later
    for (int32_t i = 0; next_token(token); ++i) {
        if (token->quoted) {
            if (found && i == found + 2) return true;
            continue;
        }
        const char c = text.text.get()[token->first];
        if (c == '>' || c == '/') break;
        if (c == '=' || found || !i) continue;
        if (!name || !*name) return true;
        if (token_is(*token, text.text.get(), name)) found = i;
    }
    return false;
}
String* XmlDocument::attribute_of(String* to, const char* name, int32_t element) const {
    XmlToken token{.first = 0, .last = -1, .next = places[uint32_t(element)].start + 1, .quoted = 0};
    if (element && find_attribute(&token, name)) return plain_text(to, token.first, token.last - (token.last >= int32_t(text.length)));
    return to->create("");
}
String* XmlDocument::plain_text(String* to, int32_t first, int32_t last) const {
    const TemporaryString out("");
    const char* const t = text.text.get();
    for (int32_t i = first; i <= last; ++i) {
        char c = t[i];
        if (c == '&') {
            for (const auto& [character, name] : kEntities) {
                const auto length = int32_t(std::strlen(name));
                if (i > last - length || std::strncmp(t + i + 1, name, uint32_t(length)) != 0) continue;
                c = character;
                i += length;
                break;
            }
        }
        out->push_back(c);
    }
    return to->create(*out);
}

// ---- values ------------------------------------------------------------------------------------------------------------------
namespace {
// Runs `use` with the text of an attribute.
template <class Use> bool with_attribute(XmlDocument* doc, const char* name, Use use) {
    const TemporaryString value("");
    {
        const TemporaryString found;
        value->assign(*doc->attribute(&*found, name));
    }
    return use(*value);
}
} // namespace
bool read_number(XmlDocument* doc, const char* name, int32_t fallback, int32_t* to) {
    const TemporaryString value("");
    *to = fallback;
    {
        const TemporaryString found;
        value->assign(*doc->attribute(&*found, name));
    }
    return original::c_sscanf(value->text.get(), guest::ptr<const char>(original::kIntegerFormat), to) != 0;
}
bool read_byte(XmlDocument* doc, const char* name, uint8_t fallback, uint8_t* to) {
    port::Temporary<int32_t> value;
    if (!read_number(doc, name, fallback, &*value)) return false;
    *to = uint8_t(*value);
    return uint32_t(*value) < 0x100;
}
bool read_flag(XmlDocument* doc, const char* name, int32_t fallback, int32_t* to) {
    return with_attribute(doc, name, [&](const String& value) {
        const char* const text = value.text.get();
        if (*text == '1' || strcasecmp(text, "true") == 0) { *to = 1; return true; }
        if (*text == '0' || strcasecmp(text, "false") == 0) { *to = 0; return true; }
        *to = fallback;
        if (!original::c_sscanf(text, guest::ptr<const char>(original::kIntegerFormat), to)) return false;
        *to = *to != 0;
        return true;
    });
}
bool read_name(XmlDocument* doc, const char* name, uint32_t fallback, uint32_t* to, char* text) {
    *to = fallback;
    return with_attribute(doc, name, [&](const String& value) {
        if (value.length < 1) return false;
        if (text) copy_text(text, value.text.get());
        *to = name_hash(0, value.text.get());
        return true;
    });
}
int split_call(const char* text, Ptr<const char>* name, Ptr<Ptr<const char>>* arguments) {
    constexpr int kSize = 32, kMost = 4;
    char* const name_buffer = guest::ptr<char>(original::kCallName);
    char (*const buffers)[kSize] = guest::ptr<char[kSize]>(original::kCallArguments);
    auto* const pointers = guest::ptr<Ptr<const char>>(original::kCallArgumentPointers);
    name_buffer[0] = 0;
    for (int i = 0; i < kMost; ++i) {
        pointers[i] = ptr_to<const char>(buffers[i]);
        buffers[i][0] = 0;
    }
    *name = ptr_to<const char>(name_buffer);
    *arguments = ptr_to(pointers);
    // The name does not get a 0 behind it: a longer one of an earlier call shows through, "rand" after "random" stays "random".
    int length = 0;
    for (; *text && *text != '('; ++text) {
        if (*text == ' ' || *text == '\t') continue;
        name_buffer[length++] = *text;
        if (length >= kSize) return 0;
    }
    if (!*text++) return 0;
    int count = 0;
    length = 0;
    for (; *text && *text != ')'; ++text) {
        if (*text == ' ' || *text == '\t') continue;
        if (*text == ',') {
            buffers[count++][length] = 0;
            length = 0;
            if (count >= kMost) return 0;
            continue;
        }
        buffers[count][length++] = *text;
        if (length >= kSize) return 0;
    }
    if (!length) return 0;
    buffers[count][length] = 0;
    return *text == ')' ? count + 1 : 0;
}
bool read_range(XmlDocument* doc, const char* name, float fallback, float* to, float* spread) {
    const TemporaryString value("");
    *to = fallback;
    if (spread) *spread = 0;
    {
        const TemporaryString found;
        value->assign(*doc->attribute(&*found, name));
    }
    if (value->length < 1) return false;
    const auto number = [](const char* text, float* n) { return original::c_sscanf(text, guest::ptr<const char>(original::kFloatFormat), n) != 0; };
    if (number(value->text.get(), to)) return true;
    port::Temporary<Ptr<const char>> function;
    port::Temporary<Ptr<Ptr<const char>>> arguments;
    const int count = split_call(value->text.get(), &*function, &*arguments);
    if (!count) return false;
    const uint32_t hash = name_hash(0, (*function).get());
    if ((hash != name_hash(0, "rand") && hash != name_hash(0, "random")) || count != 2) return false;
    port::Temporary<float> low, high;
    if (!number((*arguments).get()[0].get(), &*low) || !number((*arguments).get()[1].get(), &*high)) return false;
    *to = *high * 0.5f + *low * 0.5f;
    if (spread) *spread = *high - *to;
    return true;
}
} // namespace xmn::zge
