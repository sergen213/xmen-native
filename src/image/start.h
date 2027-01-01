#pragma once
// The start values that the program's data held, declared where our code reads them (docs/port-guide.md, "start values"). Every
// declaration notes itself; the own start (XMN_IMAGE=own) and the comparison walk over them. There is no second list.
#include "image/writer.h"
#include <algorithm>
#include <cstddef>
#include <vector>

namespace xmn::image {
struct Declared {
    using Write = void (*)(const Declared&, Writer&);
    explicit Declared(Write w) : write(w), next(first) { first = this; }
    Declared(const Declared&) = delete;
    Write write;
    const Declared* next;
    static inline constinit const Declared* first = nullptr;
};
void write_declared(Writer&);

// A variable: where it lies and what it holds at the start. Stands for its address where the code asks for one.
template <class T> struct Start : Declared {
    addr at;
    T value;
    Start(addr a, const T& v) : Declared(&put), at(a), value(v) {}
    operator addr() const { return at; }
    T& operator*() const { return guest::ref<T>(at); }
    T* operator->() const { return &guest::ref<T>(at); }
    static void put(const Declared& d, Writer& w) {
        const auto& s = static_cast<const Start&>(d);
        w.put(s.at, &s.value, sizeof s.value);
    }
};
// The head of a list that starts empty: both of its pointers name the head itself.
struct EmptyList : Start<std::array<addr, 2>> {
    explicit EmptyList(addr a) : Start(a, {a, a}) {}
};
// A text whose address the game keeps in its memory, so that it has a place of its own. Others are plain literals.
struct Text : Declared {
    addr at;
    const char* value;
    Text(addr a, const char* v) : Declared(&put), at(a), value(v) {}
    operator addr() const { return at; }
    static void put(const Declared& d, Writer& w) {
        const auto& t = static_cast<const Text&>(d);
        w.put(t.at, t.value, uint32_t(std::strlen(t.value) + 1));
    }
};
// The same for an address that has to be a constant, such as a member of a constant table: image::text<0x7d1e38, "Small">().
template <size_t N> struct FixedText {
    char value[N];
    consteval FixedText(const char (&t)[N]) { std::copy_n(t, N, value); }
};
template <addr At, FixedText Value> inline const Text kTextAt{At, Value.value};
template <addr At, FixedText Value> consteval addr text() {
    static_cast<void>(&kTextAt<At, Value>);         // declares it
    return At;
}
// A slot of the program's import table that the code calls through: it holds our function of Windows of that name.
struct Import : Declared {
    addr at;
    const char* library;
    const char* name;
    Import(addr a, const char* l, const char* n) : Declared(&put), at(a), library(l), name(n) {}
    operator addr() const { return at; }
    static void put(const Declared& d, Writer& w) {
        const auto& i = static_cast<const Import&>(d);
        const addr function = guest::find_export(i.library, i.name);
        w.put(i.at, &function, 4);
    }
};

// ---- classes -------------------------------------------------------------------------------------------------------------------------------
// A class as dynamic_cast sees it: its decorated name and all its direct bases. `at` is given only for a type that a cast names by
// address. Nothing of it is written into game memory: image/classes.h answers from these declarations.
struct Type;
struct Base { const Type* type; int32_t offset = 0; };
struct Type {
    const char* name;
    std::vector<Base> bases;
    addr at;
    const Type* next_named = nullptr;
    static inline constinit const Type* first_named = nullptr;
    Type(const char* n, std::vector<Base> b = {}, addr a = 0) : name(n), bases(std::move(b)), at(a) {
        if (at) {
            next_named = first_named;
            first_named = this;
        }
    }
    Type(const Type&) = delete;
};
struct Library;
// An entry of a class table: a bound function by its C++ function (port::Binding::function), or, for one of another module, by the
// name of its binding (no link to that module), or one of the two markers.
template <auto Fn> inline constexpr char kKey = 0;
struct Method {
    const void* key;
    const char* name = nullptr;
};
template <auto Fn> constexpr Method fn{&kKey<Fn>};
constexpr Method bound(const char* name) { return {nullptr, name}; }
inline constexpr char kPureKey = 0, kNoneKey = 0;
inline constexpr Method pure{&kPureKey};            // a pure virtual function
inline constexpr Method none{&kNoneKey};            // the original's function, not rewritten: only code that is not ours would call it

// A class table where the code expects it, and the class whose objects point to it. `offset`: of the base subobject that this
// table belongs to.
struct Table : Declared {
    addr at;
    const Type* type;                               // nullptr: nobody asks for the class of these objects
    uint32_t offset;
    std::vector<Method> functions;
    const Table* next_table;
    static inline constinit const Table* first_table = nullptr;
    Table(addr a, const Type* t, std::initializer_list<Method> f, uint32_t o = 0)
        : Declared(&put), at(a), type(t), offset(o), functions(f), next_table(first_table) {
        first_table = this;
    }
    operator addr() const { return at; }
    static void put(const Declared&, Writer&);
};
// A library of Lua's standard functions: pairs of a name and a function, ended by two zeros. Each name has its own place.
struct Library : Declared {
    struct Row { addr text; const char* name; Method function; };
    addr at;
    std::vector<Row> rows;
    Library(addr a, std::initializer_list<Row> r) : Declared(&put), at(a), rows(r) {}
    operator addr() const { return at; }
    static void put(const Declared&, Writer&);
};
} // namespace xmn::image
