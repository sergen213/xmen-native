#include "menus/script.h"
#include "menus/components.h"
#include "menus/memory.h"
#include "menus/original.h"
#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <span>
#include <utility>

namespace xmn::menus {
namespace {
void* work_memory(uint32_t bytes) { return bytes ? zge::engine_heap().allocate_high(16, bytes) : nullptr; }
bool belongs_to_name(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_'; }
bool is_digit(char c) { return c >= '0' && c <= '9'; }
using zge::ptr_to;
constexpr const char* kEvents[] = {"PLAY_INGAME_HIDE", "PLAY_INGAME_SHOW", "PLAY_ROOT_PAUSEMENU_CINEMATICBAR_HIDE", "PLAY_ROOT_PAUSEMENU_CINEMATICBAR_SHOW",
    "PLAY_ROOT_PAUSEMENU_CINEMATICBAR_RESHOW", "PLAY_FADEOUTANDIN", "PLAY_FADEOUT", "PLAY_FADEIN", "PLAY_HIDE", "STOP_HIDE", "PLAY_SHOW", "STOP_SHOW", "PLAY_TEXTFRAMENEW_SHOW",
    "PLAY_TEXTFRAMENEW_HIDE", "REFRESH", "PLAY_PARENT_SETCOLOR_THIS", "PLAY_PARENT_SETTEXTCOLOR_THIS", "PLAY_PARENT_SETTEXT_THIS", "PLAY_RESET", "PLAY_COMBONUMBER_HIDE",
    "PLAY_COMBONUMBER_SHOW", "PLAY_COMBONUMBERCOPY_SHOW", "PLAY_COMBONUMBERCOPY_HIDE", "PLAY_X_HIT_SHOW", "PLAY_TRAYCONTROL_POPUP_OPEN", "PLAY_TRAYCONTROL_MISSIONPOPUP", "KILLFOCUS",
    "PLAY_MENUGROUP_MENULEVEL_SHOW", "PLAY_MENUGROUP_MENULEVEL_RESHOW", "PLAY_MENUGROUP_MENULEVEL_HIDE", "PLAY_INGAME_INVENTORY_SHOW", "PLAY_INVENTORY_SHOW", "PLAY_INVENTORY_HIDE",
    "PLAY_PAUSEMENU_DEBUGMENU_HIDE", "PLAY_INGAME_CAMERACURSOR_SHOW", "", "PLAY_TOTAL", "PLAY_TRAYCONTROL_COMBOBAR_RETRACT", "PLAY_ADDPOINTS", "PLAY_ADDMULTIPLIER",
    "PLAY_POINTGROUP_OPEN", "PLAY_POINTGROUP_CLOSE", "PLAY_BOSSGROUP_OPEN", "PLAY_BOSSGROUP_CLOSE", "PLAY_MOVEBOSSTRAY", "PLAY_MOVEALLYTRAY", "SET_MATERIAL_INGAME_RADARDOT",
    "SET_MATERIAL_INGAME_RADARTRIANGLE", "SET_MATERIAL_INGAME_RADARSTAR", "PLAY_NONE", "PLAY_NORMAL", "PLAY_FADE", "PLAY_FADE_OUT", "PLAY_SCROLL", "PLAY_SCROLL_OUT"};
} // namespace

// ---- cutting ----------------------------------------------------------------------------------------------------------------
bool is_sign(char c) { return c && std::strchr("!.:;<=>@{}", c); }
int32_t count_names(const char* path) {
    int32_t n = 0;
    do {
        const char* const from = path;
        while (belongs_to_name(*path)) ++path;
        if (path == from) break;
        ++n;
    } while (*path++ == '.');
    return n;
}
int32_t hash_names(const char* path, uint32_t* to) {
    int32_t n = 0;
    do {
        const char* const from = path;
        uint32_t hash = 0;
        for (; belongs_to_name(*path); ++path) hash = zge::name_hash(hash, (const char[]){*path, 0});
        if (path == from) break;
        to[n++] = hash;
    } while (*path++ == '.');
    return n;
}
const char* read_digits(const char* from, char* to, uint8_t* has_point, int32_t* length) {
    const char* const start = to;
    *has_point = 0;
    for (; is_digit(*from) || *from == '.'; ++from) {
        *to++ = *from;
        if (*from == '.') *has_point = 1;
    }
    *to = 0;
    *length = int32_t(to - start);
    return from;
}
const char* read_quoted(const char* from, char end, char* to, int32_t* length) {
    const char* const start = to;
    while (char c = *from) {
        ++from;
        if (c == end) break;
        if (c < ' ') continue;                              // characters above 127, too
        if (c == '\\') {
            switch (*from) {
                case '"': case '\\': c = *from; break;
                case 'n': c = '\n'; break;
                case 't': c = '\t'; break;
                default: continue;                          // the character itself comes next
            }
            ++from;
        }
        *to++ = c;
    }
    *to = 0;
    *length = int32_t(to - start);
    return from;
}

ScriptReader* ScriptReader::construct() {
    const int32_t kept = block;
    *this = {};
    block = kept;
    return this;
}
void ScriptReader::release() {
    menus::release(tokens.get()), tokens = {};
    menus::release(texts.get()), texts = {};
    menus::release(order.get()), order = {};
    menus::release(names.get()), names = {};
    block = token_count = text_bytes = count = name_count = 0;
}
// The script is cut twice: first to know how much there is, while tokens is 0, and then to keep it.
void ScriptReader::add(const char* text, int32_t length, Token::Kind kind) {
    bool is_new = true;
    if (tokens) {
        uint32_t name = word(text);
        if (name == word("{{")) ++block, name = word("{");
        const int32_t open = block;
        if (open > 0) ++tokens_in_blocks;
        if (name == word("}}")) name = word("}"), block = open - 1;
        const uint32_t key = kind ? name : ~0u;
        Token* t = tokens.get();
        const Token* const all = t + token_count;
        while (t < all && !(t->kind == kind && t->name == key)) ++t;
        is_new = t == all;
        if (is_new) {
            ++token_count;
            t->name = key;
            t->kind = kind;
            t->spare[0] = 0;
            switch (kind) {
                case Token::Path:
                    t->names = {guest::to_guest(names.get() + name_count)};
                    names.get()[name_count] = uint32_t(hash_names(text, names.get() + name_count + 1));
                    break;
                case Token::Text:
                    t->text = {guest::to_guest(texts.get() + text_bytes)};
                    zge::copy_text(texts.get() + text_bytes, text);
                    break;
                case Token::Number: t->number = float(std::strtod(text, nullptr)); break;
                case Token::Whole: t->whole = int32_t(std::strtoul(text, nullptr, 10)); break;
                default: break;
            }
        }
        order.get()[count] = int16_t(t - tokens.get());
    }
    if (is_new && kind == Token::Text) text_bytes += length + 1;
    if (is_new && kind == Token::Path) name_count += count_names(text) + 1;
    ++count;
}
void ScriptReader::scan(const char* from, uint32_t bytes) {
    char text[1024];
    const char *p = from, *const end = from + bytes;
    for (;;) {
        char c = 0;
        while (p < end) {
            c = *p++;
            if (c >= ' ' || !c) break;
        }
        if (c < ' ') break;                                 // the end; also after a character above 127 as the last one
        if (belongs_to_name(c) && !is_digit(c)) {
            --p;
            int32_t length = 0;
            Token::Kind kind = Token::Name;
            for (;;) {
                while (!is_sign(*p) && *p > ' ') text[length++] = *p++;
                while (p < end && *p < ' ' && *p) ++p;
                if (p >= end || *p != '.') break;
                text[length++] = *p++;
                kind = Token::Path;
            }
            text[length] = 0;
            add(text, length, kind);
        } else if (is_digit(c) || ((c == '+' || c == '-') && is_digit(*p))) {
            const bool with_sign = !is_digit(c);
            if (with_sign) text[0] = c;
            else --p;
            uint8_t has_point;
            int32_t length;
            p = read_digits(p, text + with_sign, &has_point, &length);
            add(text, length + with_sign, has_point ? Token::Number : Token::Whole);
        } else if (c == ':') {
            while (p < end) {                               // to the character that opens the name
                const char next = *p++;
                if (next >= ' ' || !next) break;
            }
            int32_t length;
            p = read_quoted(p, '"', text, &length);
            add(text, length, Token::Label);
        } else if (is_sign(c)) {
            --p;
            int32_t length = 0;
            while (is_sign(*p)) text[length++] = *p++;
            text[length] = 0;
            add(text, length, Token::Sign);
        } else if (c == '"') {
            int32_t length;
            p = read_quoted(p, '"', text, &length);
            add(text, length, Token::Text);
        } else if (c == '/') while (*p && *p != '\n') ++p;  // a comment
    }
    add("", 0, Token::End);
}
void ScriptReader::cut(const char* script, uint32_t bytes) {
    release();
    block = 0;
    scan(script, bytes);
    if (!count) {
        position = 0;
        return;
    }
    // The tokens and their texts are put together at the end of the heap, because only then their number is known.
    char* const new_texts = static_cast<char*>(work_memory(uint32_t(text_bytes)));
    texts = ptr_to(new_texts);
    text_bytes = 0;
    Token* const new_tokens = static_cast<Token*>(work_memory(uint32_t(count) * uint32_t(sizeof(Token))));
    tokens = ptr_to(new_tokens);
    token_count = 0;
    order = ptr_to(static_cast<int16_t*>(take(uint32_t(count) * 2)));
    count = 0;
    uint32_t* const new_names = static_cast<uint32_t*>(work_memory(uint32_t(name_count) * 4));
    names = ptr_to(new_names);
    name_count = block = position = tokens_in_blocks = 0;
    scan(script, bytes);

    const auto keep = [](auto*& to, auto* from, int32_t number) {
        const uint32_t size = uint32_t(number) * uint32_t(sizeof *from);
        to = static_cast<std::remove_reference_t<decltype(to)>>(take(size));
        if (size) std::memcpy(to, from, size);
        zge::engine_heap().release(from);
    };
    Token* kept_tokens;
    keep(kept_tokens, new_tokens, token_count);
    tokens = ptr_to(kept_tokens);
    char* kept_texts;
    keep(kept_texts, new_texts, text_bytes);
    texts = ptr_to(kept_texts);
    uint32_t* kept_names;
    keep(kept_names, new_names, name_count);
    names = ptr_to(kept_names);
    for (Token& t : std::span(kept_tokens, size_t(token_count))) {
        if (t.kind == Token::Text) t.text.value += texts.value - guest::to_guest(new_texts);
        if (t.kind == Token::Path) t.names.value += names.value - guest::to_guest(new_names);
    }
    position = 0;
}

// ---- reading ----------------------------------------------------------------------------------------------------------------
Slot* ScriptReader::find_path(Slot* in) {
    const Token& t = here();
    if (!t.is_name()) return nullptr;
    if (t.kind == Token::Path) {
        ++position;
        const uint32_t* const all = t.names.get();
        return in ? in->walk(all + 1, int32_t(all[0])) : nullptr;
    }
    uint32_t found[16];
    int32_t n = 0;
    do found[n++] = next().name;
    while (next().name == word("."));
    --position;
    return in ? in->walk(found, n) : nullptr;
}
void ScriptReader::skip_statement() {
    const Token* t = &next();
    if (t->name == word("{")) {
        int32_t open = 0;
        while ((t = &next())->kind) {
            if (t->name == word("{")) ++open;
            else if (t->name == word("}") && open-- == 0) return;
        }
        return;
    }
    while (t->name != word(";") && t->kind) t = &next();
}
uint8_t Slot::run_statement(ScriptReader* r) {
    const Token& t = r->next();
    if (t.kind == Token::End || t.kind == Token::Label || t.name == word(";")) return 1;
    if (t.name == word("{")) {
        const int32_t outer = std::exchange(r->block, r->position - 1);
        while (r->here().name != word("}")) if (!run(r)) return 0; // `block` stays
        ++r->position;
        r->block = outer;
        return 1;
    }
    if (t.name == word("EXIT")) return 0;
    auto& last = original::last_command();
    addr command = 0;
    if (t.name == last.name) command = last.run;
    else for (const Command& c : original::commands()) if (c.hash == t.name) {
        last = {c.run.at, t.name};
        command = c.run.at;
        break;
    }
    if (command) {
        zge::Callback<void(Slot*, ScriptReader*)>{command}(this, r);
        return 1;
    }
    if (t.is_name()) {
        --r->position;
        if (Slot* const s = r->find_path(this)) {
            s->read(r);
            return 1;
        }
    }
    --r->position;
    r->skip_statement();
    return 0;
}
uint8_t Slot::run_event(uint32_t event) {
    const Event& e = original::events()[event];
    if (!e.name || !e.reader) return 0;
    const int32_t kept = std::exchange(e.reader->position, e.position);
    run(e.reader.get());
    e.reader->position = kept;
    return 1;
}
Slot* read_object(Slot* in, ScriptReader* r) {
    Slot* made = nullptr;
    for (const Token* t = &r->next(); t->kind; t = &r->next()) {
        if (t->name == word("}")) return made;
        if (t->name == word(";")) continue;
        if (t->name == word("OBJECT") || t->name == word("ACTION")) {
            const char* const type = r->next().text.get();
            const char* const own_name = r->next().text.get();
            const SlotClass* c = original::slot_classes().first.get();
            while (c && compare_texts(type, c->name) != 0) c = c->next.get();
            made = c ? c->create(own_name) : nullptr;
            ++r->position;                                  // "{"
            if (made) made->attach_to(in);
            read_object(made, r);
            if (Component* const seen = component(made)) {
                seen->on_create.run_now();
                seen->rebuild_as_class(0);
                seen->on_create.forget();
            }
        } else if (t->name == word("ANCHOR_TYPE")) {
            // An OBJECT of an unknown type has nothing to anchor: the original writes through address 0.
            if (const Token& where = r->next(); where.is_name() && in) in->set_anchor(where.name);
        } else if (t->name == word("COMMAND")) commands::note_event(in, r);
        else {
            --r->position;
            if (Slot* const s = r->find_path(in)) s->read(r);
        }
    }
    return made;
}
Slot* Slot::load(ScriptReader* r, zge::Pack* from, const char* script) {
    next_found = 0;
    for (uint32_t i = 0; i < 4; ++i) names_found[i] = 0, found[i] = {};
    if (!zge::select(from, word(script))) return nullptr;
    const PackedSize size = size_of_selected(from);
    void* const data = work_memory(size.room);
    zge::read_selected(from, data, 0);
    r->cut(static_cast<const char*>(data), size.bytes);
    zge::engine_heap().release(data);
    Slot* const made = read_object(this, r);
    made->build_index();
    return made;
}

// ---- classes, commands, events --------------------------------------------------------------------------------------------
int register_class(ClassList* list, const char* name, addr create, uint32_t is_action) {
    auto* const c = static_cast<SlotClass*>(take(sizeof(SlotClass)));
    std::strcpy(c->name, name);
    c->create = {create};
    c->is_action = is_action;
    c->next = {};
    c->previous = list->last;
    list->last = ptr_to(c);
    if (!list->first) list->first = ptr_to(c);
    if (c->previous) c->previous->next = ptr_to(c);
    ++list->count;
    return 1;
}
void hash_commands() { for (Command& c : original::commands()) c.hash = word(c.name); }
void name_events() {
    static_assert(std::size(kEvents) == original::kEventCount);
    for (uint32_t i = 0; i < original::kEventCount; ++i) original::events()[i] = {word(kEvents[i]), {}, 0};
}
} // namespace xmn::menus
