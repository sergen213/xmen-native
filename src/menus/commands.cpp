// The commands of the scripts. An argument is a value or the path of a property.
#include "menus/actions.h"
#include "menus/components.h"
#include "menus/library.h"
#include "menus/memory.h"
#include "menus/original.h"
#include "menus/script.h"
#include <array>
#include <cmath>
#include <cstring>
#include <utility>

namespace xmn::menus::commands {
namespace {
constexpr float kSame = 1e-5f;
bool same(float a, float b) { return std::fabs(a - b) < kSame; }
float rounded(float v) { return float(int32_t(0 > v ? v - 0.5f : v + 0.5f)); }
bool all(bool r, bool g, bool b, bool a = true) { return r && g && b && a; }

int32_t apply_colour(uint32_t operation, Property* target, Property* with) {
    const Colour w = with->colour(), t = target->colour();
    const auto each = [&](auto f) {
        return Colour{uint8_t(f(t.red, w.red)), uint8_t(f(t.green, w.green)), uint8_t(f(t.blue, w.blue)), uint8_t(f(t.alpha, w.alpha))};
    };
    const auto compared = [&](auto f) { return all(f(t.red, w.red), f(t.green, w.green), f(t.blue, w.blue), f(t.alpha, w.alpha)); };
    Colour result = t;
    switch (operation) {
        case Set: case Round: result = w; break;
        case Add: result = each([](int a, int b) { return a + b; }); break;
        case Subtract: result = each([](int a, int b) { return a - b; }); break;
        case Multiply: result = each([](int a, int b) { return a * b; }); break;
        case Divide: result = each([](int a, int b) { return a / b; }); break;
        case Equal: return compared([](uint8_t a, uint8_t b) { return a == b; });
        case NotAbove: return compared([](uint8_t a, uint8_t b) { return a <= b; });
        case Below: return compared([](uint8_t a, uint8_t b) { return a < b; });
        case NotBelow: return compared([](uint8_t a, uint8_t b) { return a >= b; });
        case Above: return compared([](uint8_t a, uint8_t b) { return a > b; });
        case NotEqual: return !compared([](uint8_t a, uint8_t b) { return a == b; });
        default: break;
    }
    target->Slot::set_colour(result);
    return 0;
}
int32_t apply_vector(uint32_t operation, Property* target, Property* with) {
    const zge::Vector t = *target->Slot::vector(), w = *with->Slot::vector();
    const port::Temporary<zge::Vector> result;
    *result = {t.x, t.y, t.z, 0};
    switch (operation) {
        case Set: *result = {w.x, w.y, w.z, 0}; break;
        case Add: *result = {t.x + w.x, t.y + w.y, t.z + w.z, 0}; break;
        case Subtract: *result = {t.x - w.x, t.y - w.y, t.z - w.z, 0}; break;
        case Multiply: *result = {t.x * w.x, t.y * w.y, t.z * w.z, 0}; break;
        case Divide: *result = {1.0f / w.x * t.x, 1.0f / w.y * t.y, 1.0f / w.z * t.z, 0}; break;
        case Round: *result = {rounded(w.x), rounded(w.y), rounded(w.z), 0}; break;
        case Equal: return all(same(t.x, w.x), same(t.y, w.y), same(t.z, w.z));
        case NotAbove: return all(w.x >= t.x, w.y >= t.y, w.z >= t.z);
        case Below: return all(w.x > t.x, w.y > t.y, w.z > t.z);
        case NotBelow: return all(t.x >= w.x, t.y >= w.y, t.z >= w.z);
        case Above: return all(t.x > w.x, t.y > w.y, t.z > w.z);
        case NotEqual: return !all(same(t.x, w.x), same(t.y, w.y), same(t.z, w.z));
        default: break;
    }
    target->Slot::set_vector(&*result);
    return 0;
}
int32_t apply_text(uint32_t operation, Property* target, Property* with) {
    char* const text = original::expanded_text();           // static memory of the original
    *text = 0;
    if (const char* const t = target->Slot::text()) zge::copy_text(text, t);
    switch (operation) {
        case Set: zge::copy_text(text, with->Slot::text()); break;
        case Add: zge::append_text(text, with->Slot::text()); break;
        case Equal: return compare_texts(text, with->Slot::text()) == 0;
        case NotEqual: return compare_texts(text, with->Slot::text());
        default: break;                                     // the original has a message for some of them that nobody sees
    }
    target->Slot::set_text(text);
    return 0;
}
int32_t apply_number(uint32_t operation, Property* target, Property* with) {
    const float w = with->Slot::number(), t = target->Slot::number();
    float result = t;
    switch (operation) {
        case Set: result = w; break;
        case Add: result = t + w; break;
        case Subtract: result = t - w; break;
        case Multiply: result = t * w; break;
        case Divide: result = t / w; break;
        case Round: result = rounded(w); break;
        case Equal: return same(w, t);
        case NotAbove: return w >= t;
        case Below: return w > t;
        case NotBelow: return t >= w;
        case Above: return t > w;
        case NotEqual: return !(t == w);                    // exactly, unlike Equal
        default: break;
    }
    target->Slot::set_number(result);
    return 0;
}
int32_t apply_whole(uint32_t operation, Property* target, Property* with) {
    const int32_t w = with->Slot::whole(), t = target->Slot::whole();
    int32_t result = t;
    switch (operation) {
        case Set: case Round: result = w; break;
        case Add: result = t + w; break;
        case Subtract: result = t - w; break;
        case Multiply: result = t * w; break;
        case Divide: result = t / w; break;
        case Equal: return t == w;
        case NotAbove: return t <= w;
        case Below: return t < w;
        case NotBelow: return t >= w;
        case Above: return t > w;
        case NotEqual: return t != w;
        default: break;
    }
    target->Slot::set(result);
    return 0;
}
// Calls `with` with the property that the next token names, or with one made for its value: 0 for something else.
template <class F> int32_t with_argument(Slot* in, ScriptReader* r, const char* made_name, F with) {
    const Token& t = r->here();
    if (t.is_name()) {
        Property* const p = property(r->find_path(in));
        return p ? with(p) : 0;
    }
    if (t.kind == Token::Text) {
        ++r->position;
        const port::Temporary<TextProperty> p;
        p->construct(made_name, nullptr, t.text.get());
        const int32_t result = with(&*p);
        p->destruct();
        return result;
    }
    if (t.kind == Token::Number) {
        ++r->position;
        const port::Temporary<NumberProperty> p;
        p->construct(made_name, nullptr, t.number);
        const int32_t result = with(&*p);
        p->destruct();
        return result;
    }
    if (t.kind == Token::Whole) {
        ++r->position;
        const port::Temporary<WholeProperty> p;
        p->construct(made_name, nullptr, t.whole);
        const int32_t result = with(&*p);
        p->destruct();
        return result;
    }
    return 0;
}
} // namespace

int32_t apply(uint32_t operation, Property* target, Property* with) {
    switch (target->table) {
        case original::kBoolTable: case original::kWholeTable: case original::kBytePointerTable: return apply_whole(operation, target, with);
        case original::kNumberTable: case original::kNumberPointerTable: return apply_number(operation, target, with);
        case original::kColourTable: return apply_colour(operation, target, with);
        case original::kVectorTable: return apply_vector(operation, target, with);
        case original::kTextTable: case original::kAssetTable: return apply_text(operation, target, with);
        default: return 0;
    }
}

// ---- values --------------------------------------------------------------------------------------------------------------------
int32_t change(Slot* in, ScriptReader* r, uint32_t operation) {
    Property* const target = property(r->find_path(in));
    return with_argument(in, r, name::temp, [&](Property* with) { return target ? apply(operation, target, with) : 0; });
}
void set(Slot* in, ScriptReader* r) { change(in, r, Set); }
void add(Slot* in, ScriptReader* r) { change(in, r, Add); }
void subtract(Slot* in, ScriptReader* r) { change(in, r, Subtract); }
void multiply(Slot* in, ScriptReader* r) { change(in, r, Multiply); }
void divide(Slot* in, ScriptReader* r) { change(in, r, Divide); }
void interpolate(Slot* in, ScriptReader* r) {
    if (Slot* const target = r->find_path(in)) target->interpolate(in, r);
    else r->skip_statement();
}
void run_if(Slot* in, ScriptReader* r) {
    Property* const target = property(r->find_path(in));
    if (!target) return;
    const uint32_t sign = r->next().name;
    const uint32_t operation = sign == word("<=") ? NotAbove : sign == word(">=") ? NotBelow : sign == word("<") ? Below : sign == word(">") ? Above
        : sign == word("=") || sign == word("==") ? Equal : sign == word("<>") || sign == word("!=") ? NotEqual : Set;
    if (with_argument(in, r, name::arg2, [&](Property* with) { return apply(operation, target, with); })) in->run(r);
    else r->skip_statement();
}
void load(Slot* in, ScriptReader* r) {
    if (Slot* const s = r->find_path(in)) s->read(r);
    else r->skip_statement();
}
void declare(Slot* in, ScriptReader* r) {
    const Token &type = r->next(), &own_name = r->next();
    Component* const c = component(in);
    if (!c || !type.is_name() || !own_name.is_name()) return;
    const auto make = [&]<class P>(P*, auto value) -> Slot* {
        auto* const p = static_cast<P*>(take(sizeof(P)));
        return p ? p->construct(name::declared, c, value) : nullptr;
    };
    Slot* made = nullptr;
    if (type.name == word("BOOL")) made = make(static_cast<BoolProperty*>(nullptr), 1);
    else if (type.name == word("SINT32")) made = make(static_cast<WholeProperty*>(nullptr), 0);
    else if (type.name == word("ZFLOAT")) made = make(static_cast<NumberProperty*>(nullptr), 0.0f);
    else if (type.name == word("STRING")) made = make(static_cast<TextProperty*>(nullptr), nullptr);
    else if (type.name == word("ZRGBA") || type.name == word("ZRGBA_PAL")) made = make(static_cast<ColourProperty*>(nullptr), kWhite);
    else if (type.name == word("ASSETID")) made = make(static_cast<AssetProperty*>(nullptr), nullptr);
    else if (type.name == word("Z3DVECTOR")) made = make(static_cast<VectorProperty*>(nullptr), Triple{0, 0, 0});
    else if (type.name == word("EVENT")) made = make(static_cast<ScriptProperty*>(nullptr), nullptr);
    if (made) made->set_name(own_name.name);
}
void undeclare(Slot* in, ScriptReader* r) {
    if (Property* const p = property(r->find_path(in)); p && !(p->flags & Slot::NotDeleted)) p->remove();
}
void format(Slot* in, ScriptReader* r) {
    Slot* const target = r->find_path(in);
    const char* from = r->next().text.get();
    struct Text { std::array<char, 2032> text; std::array<char, 32> field; };
    const port::Temporary<Text> made;
    char* to = made->text.data();
    for (; *from; ++from) {
        if (*from != '%') {
            if (*from == '\\') ++from;
            *to++ = *from;
            continue;
        }
        uint32_t length = 0;
        for (made->field[length++] = *from; !std::strchr("fids", *from); made->field[length++] = *from) ++from;
        made->field[length] = 0;
        Slot* const s = r->find_path(in);
        if (!s) continue;
        if (*from == 'f') to += original::print_number(to, made->field.data(), s->number());
        else if (*from == 's') to += original::print_text(to, made->field.data(), s->text());
        else to += original::print_whole(to, made->field.data(), s->whole());
    }
    *to = 0;
    if (target) target->set_text(made->text.data());
}
void add_colour(Slot*, ScriptReader* r) {
    const uint32_t colour_name = r->next().name;
    const auto part = [&] { return uint8_t(r->next().whole); };
    const uint8_t red = part(), green = part(), blue = part(), alpha = part();
    set_colour_of_palette(colour_name, {red, green, blue, alpha});
}

// ---- what runs -----------------------------------------------------------------------------------------------------------------
void play(Slot* in, ScriptReader* r) {
    Slot* const s = r->find_path(in);
    if (!s) return;
    if (Action* const a = action(s)) menus::play(a, s->parent.get());
    else if (s->table == original::kScriptTable) static_cast<ScriptProperty*>(s)->run_now();
}
void play_from(Slot* in, ScriptReader* r) {
    Action* const a = action(r->find_path(in));
    Slot* const caller = r->find_path(in);
    if (a) menus::play(a, caller ? caller : a->parent.get());
}
void stop(Slot* in, ScriptReader* r) {
    if (Action* const a = action(r->find_path(in))) menus::stop(a, a->parent.get());
}
void note_event(Slot*, ScriptReader* r) {
    const Token& t = r->next();
    if (!t.is_name()) return;
    for (Event& e : original::events()) if (e.name == t.name) {
        e.reader = {guest::to_guest(r)};
        e.position = r->position;
        break;
    }
    r->skip_statement();
}
void go_to(Slot* in, ScriptReader* r) {
    uint32_t wanted;
    if (const Token& t = r->here(); t.kind == Token::Text) {
        ++r->position;
        wanted = t.name;
    } else {
        Slot* const s = r->find_path(in);
        if (!s) return;
        wanted = word(s->text());
    }
    if (!wanted) return;
    const int32_t kept = std::exchange(r->position, r->block + 1);
    for (;;) {
        const Token& t = r->next();
        if (t.kind == Token::Label) {
            if (t.name == wanted) return;
        } else if (t.name == word("{")) {
            --r->position;
            r->skip_statement();
        } else if (t.name == word("}")) {
            r->position = kept;
            return;
        }
    }
}
void refresh(Slot* in, ScriptReader* r) {
    if (Component* const c = component(r->find_path(in))) c->rebuild_as_class(0);
}
void call(Slot* in, ScriptReader* r) {
    constexpr uint32_t kMost = 16;
    const uint32_t function = r->next().name;
    const auto* const known = zge::find<NativeFunction>(original::native_functions(), function);
    if (!known) {
        r->skip_statement();
        return;
    }
    const port::Temporary<std::array<Ptr<Slot>, kMost>> values;
    bool made[kMost] = {};
    for (uint32_t i = 0; i < kMost; ++i) {
        const Token& t = r->next();
        if (t.name == word(";")) break;
        if (t.is_name()) {
            --r->position;
            (*values)[i] = {guest::to_guest(r->find_path(in))};
            continue;
        }
        made[i] = true;
        Slot* value = nullptr;
        if (t.kind == Token::Text) {
            auto* const p = static_cast<TextProperty*>(take(sizeof(TextProperty)));
            assign_as_class(p->construct(name::call_param_string, nullptr, nullptr), t.text.get());
            value = p;
        } else if (t.kind == Token::Number) {
            if (auto* const p = static_cast<NumberProperty*>(take(sizeof(NumberProperty)))) value = p->construct(name::call_param_float, nullptr, t.number);
        } else if (t.kind == Token::Whole) {
            if (auto* const p = static_cast<WholeProperty*>(take(sizeof(WholeProperty)))) value = p->construct(name::call_param_int, nullptr, t.whole);
        }
        (*values)[i] = {guest::to_guest(value)};
    }
    known->run(values->data());
    for (uint32_t i = 0; i < kMost; ++i) if (Slot* const s = (*values)[i].get(); s && made[i]) s->remove();
}
void set_focus(Slot* in, ScriptReader* r) {
    if (Component* const c = component(r->find_path(in))) application()->set_focus(Application::kEverybody, c);
}
void drop_focus(Slot*, ScriptReader*) { application()->set_focus(Application::kEverybody, nullptr); }
void print(Slot* in, ScriptReader* r) {                     // for the developers: does nothing any more
    if (r->here().is_name()) r->find_path(in);
    else if (r->here().kind == Token::Text) ++r->position;
}

// ---- libraries -------------------------------------------------------------------------------------------------------------------
void load_library(Slot*, ScriptReader* r) {
    const uint32_t library = r->next().name;
    load_library_file(original::menu_library(), library, r->next().text.get(), nullptr, original::kReadLibrary);
}
void load_image(Slot*, ScriptReader* r) {
    const Token &library = r->next(), &path = r->next();
    if (library.is_name() && path.kind == Token::Text) load_library_file(original::menu_library(), library.name, path.text.get(), nullptr, original::kReadImage);
}
void unload_library(Slot*, ScriptReader* r) {
    const uint32_t wanted = r->next().name;
    for (Slot* s = original::menu_library()->first.get(); s; s = s->next.get()) if (s->name == wanted) {
        auto* const l = static_cast<Library*>(s);
        if (l->is_loading) l->is_unwanted = 1;
        else {
            l->remove();
            application()->rebuild_as_class(1);
        }
        return;
    }
}
} // namespace xmn::menus::commands
