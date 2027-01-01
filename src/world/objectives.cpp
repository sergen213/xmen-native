#include "world/level_things.h"
#include "world/subtitles.h"
#include "world/game_state.h"
#include "world/level.h"
#include "world/program.h"
#include "world/music.h"
#include "world/sound_files.h"
#include "world/sound_program.h"
#include "world/target.h"
#include "world/objectives.h"
#include "world/aiming.h"
#include "world/entity.h"
#include "zge/entity.h"
#include "zge/files.h"
#include "zge/text.h"
#include "zge/text_table.h"
#include <cstring>

namespace xmn::world {
using zge::name_hash;
namespace {
namespace old = original;
using namespace objective;
addr start_effect(uint32_t name, uint32_t stays) {
    const addr definition = old::find_effect(name);
    if (!definition) return 0;
    const addr memory = old::effect_memory(0xb0);
    const addr effect = memory ? old::construct_effect(memory, definition, 1) : 0;
    guest::ref<uint32_t>(effect + 0x3c) = stays;
    port::virtual_call<void>(guest::ptr(effect), 3, 0);
    return effect;
}
template <class T> void delete_all(Trigger::Array<Ptr<T>>& a, uint32_t slot) {
    while (a.count) {
        if (a[0]) port::virtual_call<void>(a[0].get(), slot, 1);
        a.remove(0);
    }
}
template <class T> void take_out(Trigger::Array<Ptr<T>>& a, int32_t at) { // keeps the order
    --a.count;
    for (int32_t i = at; i < a.count; ++i) a[i] = a[i + 1];
}
template <class T> T* new_block() { return guest::ptr<T>(old::allocate(sizeof(T))); }
constexpr uint32_t kEmptyRoom = 0x80000000;
}

// ---- texts
uint32_t count_words(const char* text) {
    uint32_t count = 0;
    bool inside = false;
    for (; *text; ++text) {
        const bool space = *text == ' ' || *text == '\n';
        if (!inside && !space) ++count;
        inside = !space;
    }
    return count;
}
const char* Objective::fill_in(Objective* o, const char* text) {
    char* const to = old::filled_text();
    const uint32_t length = uint32_t(std::strlen(text));
    const char* sign = std::strchr(text, '$');
    if (!sign) return std::strcpy(to, text);
    uint32_t from = 0, at = 0;
    do {
        const uint32_t before = uint32_t(sign - text) - from;
        std::strncpy(to + at, text + from, before);
        from += before, at += before;
        if (from > length - 2) {                           // a sign at the end stays
            to[at] = '$', to[at + 1] = 0;
            return to;
        }
        const auto put = [&](uint32_t number) { std::snprintf(to + at, 12, "%u", number), from += 2; };
        switch (sign[1]) {
        case 'r': put(o->wanted - o->count); break;
        case 'n': put(o->count); break;
        case 'N': put(o->wanted); break;
        default: std::strcpy(to + at, "$"), ++from; break;
        }
        at = uint32_t(std::strlen(to));
        sign = std::strchr(text + from, '$');
    } while (sign);
    zge::copy_part(to + at, text + from, length - from);
    return to;
}
const char* name_of_control(const char* action) {
    uint32_t key = 0x1c;                                   // INFERENCE: none
    for (const auto& known : old::actions_of_texts()) if (!std::strcmp(action, known.name)) key = known.key;
    port::Temporary<uint32_t> a, b;
    old::binding_of_key(old::key_bindings() + 0x18, key, &*a, &*b);
    for (uint32_t device = 0; device < 6; ++device) {
        const addr bindings = old::key_bindings();
        if (key >= guest::ref<uint32_t>(bindings + 0x18)) continue;
        if (const char* const name = old::name_of_binding(old::user_interface(), 0, key, device, bindings)) return name;
    }
    return nullptr;
}
const char* with_controls(const char* text) {
    char* const to = old::text_with_controls();
    if (text == to) return to;
    to[0] = 0;
    const uint32_t length = uint32_t(std::strlen(text));
    uint32_t at = 0;
    for (uint32_t i = 0; i < length; ++i, ++at) {
        if (text[i] != '#') { to[at] = text[i]; continue; }
        if (std::strncmp(text + i + 1, "BTN", 3) != 0) continue; // the original leaves what stood in this place
        uint32_t end = i + 1;
        while (text[end] != '}') ++end;
        struct Name { char text[0x100]; };
        port::Temporary<Name> name;
        std::memcpy(name->text, text + i + 5, end - i - 5);
        name->text[end - i - 5] = 0;
        const auto is = [&](const char* other) { return !std::strcmp(name->text, other); };
        const char* const control = is("RightStick") || is("Rightstick") ? old::menu_text(old::menu_texts(), text::kCameraControl)
            : is("LeftStick") || is("Leftstick") ? old::menu_text(old::menu_texts(), text::kMovementControl) : name_of_control(name->text);
        if (control) {
            const uint32_t size = uint32_t(std::strlen(control));
            to[at] = '"';
            std::memcpy(to + at + 1, control, size);
            to[at + 1 + size] = '"';
            at += size + 1;
        } else {
            std::strcpy(to + at, old::menu_text(old::menu_texts(), text::kNoKeyBound));
            at += uint32_t(std::strlen(old::menu_text(old::menu_texts(), text::kNoKeyBound))) - 1;
        }
        i = end;
    }
    to[at] = 0;
    return to;
}
ScreenText* ScreenText::construct(ScreenText* t, const char* text, uint32_t words, uint32_t stops_game, uint32_t status, addr done, Objective* about, uint32_t is_replaced, uint32_t kind) {
    t->words = words;
    t->stops_game = stops_game;
    t->status = status;
    t->done = done;
    t->table = old::kScreenTextTable;
    t->about = to_ptr(about);
    t->is_replaced = is_replaced;
    t->kind = kind;
    if (about && about->name == name_hash(0, "StormCall")) text = old::menu_text(old::menu_texts(), text::kObjectiveStorm);
    else if (about && about->name == name_hash(0, "StormHintObj")) text = old::menu_text(old::menu_texts(), text::kCallStorm);
    const char* const shown = with_controls(text);
    const size_t length = strnlen(shown, sizeof t->text);
    std::memcpy(t->text, shown, length);
    std::memset(t->text + length, 0, sizeof t->text - length);
    return t;
}
ScreenText* ScreenText::destroy(ScreenText* t, uint32_t with_memory) {
    t->table = old::kScreenTextTable;
    if (with_memory & 1) zge::operator_delete(t);
    return t;
}
void next_end_step() { ++old::end_step(); }
void text_was_shown() { old::may_show_text() = 1; }

// ---- marks on the radar
ObjectiveMark* ObjectiveMark::construct(ObjectiveMark* m, uint32_t place) {
    m->table = old::kNoRadarMarkTable;
    m->is_listed = 1;
    port::Temporary<addr> mark;                            // the list copies the address from here
    *mark = guest::to_guest(m);
    add_radar_mark(old::radar(), &*mark);
    m->objective = {};
    m->is_shown = 1;
    m->table = old::kObjectiveMarkTable;
    m->place = place;
    return m;
}
ObjectiveMark* ObjectiveMark::destroy(ObjectiveMark* m, uint32_t with_memory) {
    leave_radar(&m->table);
    if (with_memory & 1) zge::operator_delete(m);
    return m;
}
int ObjectiveMark::is_on_radar(ObjectiveMark* m) { return m->objective->status == Active && m->is_shown && port::virtual_call<bool>(m, 6); }
void ObjectiveMark::get_place(ObjectiveMark* m, float* to) {
    const zge::Vector& p = zge::find_place(name_hash(0, "OBJECTIVE"), m->place, 0)->place;
    to[0] = p.x, to[1] = p.y, to[2] = p.z;
}

// ---- reading
Objective* Objective::construct(Objective* o) {
    o->name = 0;
    o->marks = {{}, 0, kEmptyRoom};
    o->priority = o->shows_start = o->shows_end = o->shows_failure = o->shows_count = 1;
    o->start = o->end = o->progress = {};
    o->menu_start = o->menu_end = o->menu_progress = 0;
    o->wanted = o->count = 0;
    o->reminder = o->since = 0;
    o->has_changed = o->was_counted = o->stops_game = 0;
    o->type = Mission;
    o->relevance = kRequired;
    o->status = o->first_status = Inactive;
    o->complete_effect = o->failure_effect = o->start_effect = o->count_effect = o->reminder_effect = 0;
    return o;
}
void Objective::destruct(Objective* o) {
    delete_all(o->marks, 5);
    o->marks.release();
}
namespace {
uint32_t number_in(const Value& v) { return uint32_t(old::to_number(v.text(), 10)); }
bool is_called(const zge::XmlDocument* xml, const char* name) { return name_hash(0, name) == xml->hashed_name(); }
Objective::Text shown_text(uint32_t name) { return {name, count_words(zge::text(name))}; }
uint32_t effect_name(const OriginalText& format, const Value& name) { return name_hash(0, old::format_text_of_text(format, name.text())); }
// The console's text comes first; if there is one, that of the menu is taken from the console as well.
void read_screen_texts(Objective* o, zge::XmlDocument* xml, bool& of_console) {
    xml->into();
    do {
        if (is_called(xml, "ActivateText"))
            if (const Value v(xml, "string"); v) {
                const uint32_t special = name_hash(0, old::format_text_of_text(text::kConsoleText, v.text()));
                if (*zge::text(special)) of_console = true;
                o->start = shown_text(of_console ? special : v.hash());
            }
        if (is_called(xml, "CompletedText")) if (const Value v(xml, "string"); v) o->end = shown_text(v.hash());
        if (is_called(xml, "InProgressText")) if (const Value v(xml, "string"); v) o->progress = shown_text(v.hash());
    } while (xml->next(nullptr));
    xml->out_of();
}
void read_menu_texts(Objective* o, zge::XmlDocument* xml, bool of_console) {
    xml->into();
    do {
        if (is_called(xml, "ActivateText")) {
            const Value v(xml, "string");
            if (of_console) o->menu_start = name_hash(0, old::format_text_of_text(text::kConsoleText, v.text()));
            else if (v) o->menu_start = v.hash();
        }
        if (is_called(xml, "CompletedText")) if (const Value v(xml, "string"); v) o->menu_end = v.hash();
        if (is_called(xml, "InProgressText")) if (const Value v(xml, "string"); v) o->menu_progress = v.hash();
    } while (xml->next(nullptr));
    xml->out_of();
}
}
void Objective::read(Objective* o, zge::XmlDocument* xml) {
    const auto number = [&](const char* attribute, uint32_t& to) { if (const Value v(xml, attribute); v) to = number_in(v); };
    if (const Value v(xml, "name"); v) {
        o->name = v.hash();
        o->complete_effect = effect_name(text::kObjectiveComplete, v);
        o->failure_effect = effect_name(text::kObjectiveFailure, v);
        o->start_effect = effect_name(text::kObjectiveActivation, v);
        o->count_effect = effect_name(text::kObjectiveIncrement, v);
        o->reminder_effect = effect_name(text::kObjectiveReminder, v);
    }
    if (const Value v(xml, "type"); v) o->type = v.hash();
    if (const Value v(xml, "relevance"); v) o->relevance = v.hash();
    if (const Value v(xml, "defaultstatus"); v) o->status = o->first_status = v.hash(), o->has_changed = 1;
    number("menupriority", o->priority);
    if (const Value v(xml, "remindertime"); v) o->reminder = old::to_double(v.text());
    if (const Value v(xml, "targetcount"); v) o->wanted = number_in(v), o->count = 0;
    number("displayactivation", o->shows_start);
    number("displaycompletion", o->shows_end);
    number("displayfailure", o->shows_failure);
    number("displayincrement", o->shows_count);
    if (const Value v(xml, "scenepoint"); v) {
        ObjectiveMark* const mark = ObjectiveMark::construct(new_block<ObjectiveMark>(), v.hash());
        o->marks.append(to_ptr(mark));
        mark->objective = to_ptr(o);
    }
    number("forcehalt", o->stops_game);
    bool of_console = false;
    xml->into();
    o->start = o->end = o->progress = {};
    o->menu_start = o->menu_end = o->menu_progress = 0;
    do {
        if (is_called(xml, "OnScreenText")) read_screen_texts(o, xml, of_console);
        if (is_called(xml, "PauseMenuText")) read_menu_texts(o, xml, of_console);
    } while (xml->next(nullptr));
    xml->out_of();
}
void MissionState::read(MissionState* s, zge::XmlDocument* xml) {
    if (const Value v(xml, "name"); v) s->name = v.hash();
    if (const Value v(xml, "missionstate"); v) s->number = number_in(v);
    xml->into();
    do {
        uint32_t objective = 0, status = NoChange, count = 0;
        if (const Value v(xml, "name"); v) objective = v.hash();
        if (const Value v(xml, "status"); v) status = v.hash();
        if (const Value v(xml, "count"); v) count = number_in(v);
        ObjectiveChange* const change = new_block<ObjectiveChange>();
        *change = {old::kObjectiveChangeTable, objective, status, count};
        s->changes.append(to_ptr(change));
    } while (xml->next(nullptr));
    xml->out_of();
}
ObjectiveChange* ObjectiveChange::destroy(ObjectiveChange* c, uint32_t with_memory) {
    c->table = old::kObjectiveChangeTable;
    if (with_memory & 1) zge::operator_delete(c);
    return c;
}
void MissionState::destruct(MissionState* s) {
    s->table = old::kMissionStateTable;
    delete_all(s->changes, 0);
    s->changes.release();
}
MissionState* MissionState::destroy(MissionState* s, uint32_t with_memory) {
    destruct(s);
    if (with_memory & 1) zge::operator_delete(s);
    return s;
}
void ObjectiveManager::load(ObjectiveManager* m, const char* path) {
    port::Temporary<int32_t> size;
    zge::exists(path, &*size);
    if (!*size) return;
    const Document xml;
    xml->load(path);
    xml->next("MissionObjective");
    if (xml->into()) do {
        if (is_called(xml, "Objective")) {
            Objective* const o = Objective::construct(new_block<Objective>());
            Objective::read(o, xml);
            m->all.append(to_ptr(o));
        }
        if (is_called(xml, "ObjectiveState")) {
            MissionState* const s = new_block<MissionState>();
            s->table = old::kMissionStateTable;
            s->changes = {{}, 0, kEmptyRoom};
            MissionState::read(s, xml);
            m->states.append(to_ptr(s));
        }
    } while (xml->next(nullptr));
    reset(m);
}

// ---- the manager
ObjectiveManager* ObjectiveManager::construct(ObjectiveManager* m) {
    reinterpret_cast<zge::Entity*>(m)->create(text::kObjectiveManager);
    m->table = old::kObjectiveManagerTable;
    m->all = m->in_menu = {{}, 0, kEmptyRoom};
    m->texts = {{}, 0, kEmptyRoom};
    m->states = {{}, 0, kEmptyRoom};
    m->leaves_play = m->has_next = 0;
    m->next = {};
    m->is_dark = m->wanted_dark = m->dark_delay = 0;
    m->time_after_end = 0;
    m->fade_is_over = 1;
    return m;
}
void ObjectiveManager::destruct(ObjectiveManager* m) {
    m->table = old::kObjectiveManagerTable;
    if (m->is_dark) darken(m, 0);
    while (m->all.count) {
        if (Objective* const o = m->all[0].get()) Objective::destruct(o), zge::operator_delete(o);
        m->all.remove(0);
    }
    delete_all(m->texts, 0);
    delete_all(m->states, 0);
    m->states.release();
    m->texts.release();
    m->in_menu.release();
    m->all.release();
    m->table = old::kGameEntityTable;
    old::destruct_entity(m);
}
ObjectiveManager* ObjectiveManager::destroy(ObjectiveManager* m, uint32_t with_memory) {
    destruct(m);
    if (with_memory & 1) zge::operator_delete(m);
    return m;
}
Objective* ObjectiveManager::find(ObjectiveManager* m, uint32_t name) {
    for (int32_t i = 0; i < m->all.count; ++i) if (m->all[i]->name == name) return m->all[i].get();
    return nullptr;
}
void ObjectiveManager::reset(ObjectiveManager* m) {
    m->in_menu.count = 0;
    m->status = Active;
    for (int32_t i = 0; i < m->all.count; ++i) {
        Objective* const o = m->all[i].get();
        o->status = o->first_status;
        o->count = o->has_changed = o->was_counted = 0;
        if (o->status == Active) show_in_menu(m, o);
    }
    old::may_show_text() = 1;
}
void ObjectiveManager::show_in_menu(ObjectiveManager* m, Objective* o) {
    auto& list = m->in_menu;
    for (int32_t i = 0; i < list.count; ++i) if (list[i].get() == o) return;
    int32_t at = 0;
    while (at < list.count && list[at]->priority <= o->priority) ++at;
    struct One { addr items; int32_t count; uint32_t room; };
    port::Temporary<addr> item;
    port::Temporary<One> one;
    *item = guest::to_guest(o);
    *one = {guest::to_guest(&*item), 1, 0x80000001};
    old::insert_into_array(&list, at, &*one);
}
void ObjectiveManager::show_all(ObjectiveManager* m) {
    for (uint32_t i = 0; i < uint32_t(m->all.count); ++i) {
        Objective* const o = m->all[int32_t(i)].get();
        o->status = Complete;
        o->has_changed = o->was_counted = 0;
        show_in_menu(m, m->all[int32_t(i)].get());
    }
}
void ObjectiveManager::restart(ObjectiveManager* m) {
    constexpr uint32_t kHavokMemoryType = 0x8bbbc4, kFreeListMemoryType = 0x8bbbdc;
    play_director(name_hash(0, "ObjectiveMissionReset"), 1);
    play_director(name_hash(0, old::format_text_of_text(text::kMissionReset, LevelNames::short_name(names_of_levels(), old::level_kind()))), 1);
    Clocks::clear(clocks());
    old::end_all_projectiles();
    old::respawn_for_restart(old::player_character(0));
    old::clear_tracers();
    old::restart_displays();
    if (m->is_dark) {
        old::cover_screen();
        m->is_dark = m->wanted_dark = 1;
    } else {
        old::uncover_screen();
        m->is_dark = m->wanted_dark = 0;
    }
    reset(m);
    old::send_to_all(old::named_objects(), name_hash(0, "MissionReset"), nullptr);
    stop_files(1, 1, 0);
    forget_play_times_of_files();
    fade_speech(1, 1, -1);
    fade_effects(1, 1, -1);
    fade_game_sounds(1, 1, -1);
    end_subtitles();
    old::let_go_of_all_effects();
    if (void* const memory = zge::dynamic_cast_to(guest::ptr(guest::ref<addr>(zge::original::kHavokMemory)), kHavokMemoryType, kFreeListMemoryType)) old::collect_free_memory(memory);
}
void show_message(const char* text, uint32_t stops_game) {
    constexpr uint32_t kMessageKind = 5;
    ObjectiveManager::show_text(static_cast<ObjectiveManager*>(old::objective_manager()), text, stops_game, kMessageKind);
}
void ObjectiveManager::enter_numbered_state(ObjectiveManager* m, uint32_t number) {
    MissionState* best = nullptr;
    for (int32_t i = 0; i < m->states.count; ++i) {
        MissionState* const s = m->states[i].get();
        if (s->number <= number && (!best || s->number >= best->number)) best = s;
    }
    if (best) enter_state(m, best);
}
void ObjectiveManager::enter_state(ObjectiveManager* m, MissionState* s) {
    if (!s) return;
    if (!m->has_next) {
        m->next = to_ptr(s);
        m->has_next = 1;
        return;
    }
    if (m->status != Complete && m->status != Failed) m->status = Active;
    for (int32_t i = 0; i < m->all.count; ++i) {
        Objective* const o = m->all[i].get();
        const ObjectiveChange* change = nullptr;
        for (int32_t k = 0; k < s->changes.count && !change; ++k) if (find(m, s->changes[k]->objective) == o) change = s->changes[k].get();
        if (!change) o->status = o->first_status, o->count = 0;
        else if ((o->type == Mission || o->type == Training) && change->status != NoChange && (change->status != o->status || change->count != o->count)) {
            o->status = change->status;
            o->count = change->count;
            o->was_counted = o->has_changed = 0;
        }
        if (o->status != Inactive) { show_in_menu(m, o); continue; }
        for (int32_t k = 0; k < m->in_menu.count; ++k) if (m->in_menu[k].get() == o) { take_out(m->in_menu, k); break; }
    }
    m->has_next = 0;
}
int ObjectiveManager::message(ObjectiveManager* m, uint32_t name, void* data) {
    constexpr uint32_t kUpdate = 0, kStart = 1, kEnd = 2, kIsEnabled = 0x59c6ea4, kHeroDied = 0x7282044;
    const uint32_t about = guest::to_guest(data);          // some messages carry the name of an objective
    switch (name) {
    case kUpdate: update(m, *static_cast<const float*>(data)); return 1;
    case kStart:
        old::cover_screen();
        m->is_dark = 1, m->wanted_dark = 0, m->dark_delay = 2;
        play_director(name_hash(0, "ObjectiveMissionComplete"), 1);
        play_director(name_hash(0, old::format_text_of_text(text::kMissionReset, xmn::world::LevelNames::short_name(xmn::world::names_of_levels(), old::level_kind()))), 1);
        return 1;
    case kEnd: return 1;
    case kIsEnabled: *static_cast<uint32_t*>(data) = 0; return 0;
    case kHeroDied:
        m->status = Active;
        if (!m->states.count) reset(m);
        clear_texts(m);
        old::may_show_text() = 1;
        return 1;
    case name_hash(0, "setactive"): {
        Objective* const o = find(m, about);
        if (o->status != Inactive) return 1;
        o->status = Active;
        o->has_changed = 1;
        if (o->type != Message && o->type != Hidden) show_in_menu(m, o);
        return 1;
    }
    case name_hash(0, "setcomplete"):
        if (Objective* const o = find(m, about); o->type != Message) o->status = Complete, o->has_changed = 1;
        return 1;
    case name_hash(0, "setfailed"):
        if (Objective* const o = find(m, about); o->status == Active) o->status = Failed, o->has_changed = 1;
        return 1;
    case name_hash(0, "Increment"):
        if (Objective* const o = find(m, about); o->status == Active) ++o->count, o->was_counted = 1;
        return 1;
    default: return 0;
    }
}

// ---- what appears on the screen
void ObjectiveManager::add_text(ObjectiveManager* m, ScreenText* t) {
    for (int32_t i = 0; i < m->texts.count;) {
        ScreenText* const other = m->texts[i].get();
        if (other->about.value != t->about.value || !other->is_replaced) { ++i; continue; }
        port::virtual_call<void>(other, 0, 1);
        take_out(m->texts, i);
    }
    m->texts.append(to_ptr(t));
}
void ObjectiveManager::clear_texts(ObjectiveManager* m) { delete_all(m->texts, 0); }
void ObjectiveManager::fail(ObjectiveManager* m) {
    constexpr uint32_t kMissionOver = 7;                   // state of the game
    old::enter_game_state(kMissionOver);
    clear_texts(m);
    old::may_show_text() = 1;
    ScreenText* const t = new_block<ScreenText>();
    if (t) ScreenText::construct(t, "Mission Failure", 0, 0, Active, old::kTextWasShown, nullptr, 0, 0);
    add_text(m, t);
    m->status = Failed;
}
void ObjectiveManager::fail_at_once(ObjectiveManager* m) {
    clear_texts(m);
    fail(m);
}
void ObjectiveManager::show_text(ObjectiveManager* m, const char* text, uint32_t stops_game, uint32_t kind) {
    const char* const shown = with_controls(text);
    if (!shown || !*shown) return;
    ScreenText* const t = new_block<ScreenText>();
    add_text(m, ScreenText::construct(t, shown, count_words(shown), stops_game, Active, old::kTextWasShown, nullptr, 0, kind));
}
void ObjectiveManager::show_named_text(ObjectiveManager* m, uint32_t name, uint32_t stops_game, uint32_t kind) { show_text(m, zge::text(name), stops_game, kind); }
void ObjectiveManager::play(ObjectiveManager*, uint32_t effect) { start_effect(effect, 0); }
void ObjectiveManager::darken(ObjectiveManager* m, uint32_t on) {
    if (on) old::cover_screen();
    else old::uncover_screen();
    m->is_dark = m->wanted_dark = on ? 1 : 0;
}
void ObjectiveManager::fade(ObjectiveManager* m, int32_t kind, addr done) {
    const auto tell = [&] { if (done) port::Original<void(int32_t, int)>::call(done, port::Convention::Cdecl, kind, 0); }; // at once: there is no fade
    if (m->fade_effect) return tell();
    m->wanted_dark = 0;
    m->dark_delay = 2;
    old::hide_displays();
    m->after_fade = done;
    m->fade_kind = kind;
    addr effect = 0;
    if (kind >= 0 && kind <= In) effect = start_effect(kind == In ? name_hash(0, "FullScreen_Fade_In") : name_hash(0, "FullScreen_Fade_Out"), 1);
    if (!effect) return tell();
    m->fade_effect = effect;
    m->fade_is_over = 0;
}

void ObjectiveManager::restart_level(ObjectiveManager* m) {
    const addr result = old::result_display();
    if (port::virtual_call<uint8_t>(guest::ptr(result), 5)) old::close_result(result);
    xmn::world::enter_state(uint32_t(State::Won));
    constexpr addr kRestartAfterFade = 0x503ec0;
    fade(m, Out, kRestartAfterFade);
}
void ObjectiveManager::restart_after_fade(int32_t, uint32_t faded) {
    if (faded) {
        auto* m = static_cast<ObjectiveManager*>(old::objective_manager());
        restart(m);
        m = static_cast<ObjectiveManager*>(old::objective_manager());
        if (!m->fade_effect) fade(m, In, 0);
    }
    if (guest::ptr<Game>(objects_of_mode())->state->number == uint32_t(State::Won)) xmn::world::enter_state(uint32_t(State::Plays));
}
uint32_t ObjectiveManager::status_of(ObjectiveManager* m, uint32_t row) { return m->in_menu[row]->status; }
const char* ObjectiveManager::menu_text_of(ObjectiveManager* m, uint32_t row) { return Objective::menu_text(m->in_menu[row].get()); }
const char* Objective::menu_text(Objective* o) {
    const char* wording;
    if (o->status == Complete) wording = zge::text(o->menu_end);
    else if (o->wanted) {
        const char* const progress = zge::text(o->menu_progress);
        wording = old::format_two_texts(text::kTwoTexts, zge::text(0x40ea203), progress);
    } else wording = zge::text(o->menu_start);
    return std::strcpy(o->shown_in_menu, fill_in(o, wording));
}

// ---- every step
namespace {
void show(ObjectiveManager* m, Objective* o, uint32_t text, uint32_t words, uint32_t stops_game, uint32_t is_replaced, uint32_t kind) {
    ScreenText* const t = new_block<ScreenText>();
    const char* const shown = Objective::fill_in(o, zge::text(text));
    ObjectiveManager::add_text(m, ScreenText::construct(t, shown, words, stops_game, Active, old::kTextWasShown, o, is_replaced, kind));
}
void show_end(ObjectiveManager* m, const char* text, Objective* about, uint32_t status) {
    ObjectiveManager::add_text(m, ScreenText::construct(new_block<ScreenText>(), text, 0, 0, status, old::kTextWasShown, about, 0, 0));
    m->status = Inactive;
    m->leaves_play = 1;
}
void update_fade(ObjectiveManager* m) {
    const bool is_over = m->fade_effect && port::virtual_call<bool>(guest::ptr(m->fade_effect), 18);
    if (!is_over) {
        if (!m->fade_effect) m->fade_is_over = 1;
        return;
    }
    m->fade_is_over = 1;
    if (m->fade_kind == ObjectiveManager::In) old::show_displays();
    else ObjectiveManager::darken(m, 1);
    old::release_object(m->fade_effect);
    m->fade_effect = 0;
    if (m->after_fade) port::Original<void(int32_t, int)>::call(m->after_fade, port::Convention::Cdecl, m->fade_kind, 1);
}
void show_next_text(ObjectiveManager* m) {
    if (!old::may_show_text() || m->fade_effect || m->texts.count <= 0) return;
    ScreenText* const t = m->texts[0].get();
    if (t->status != Active) {
        m->status = t->status;
        old::end_step() = 0;
    } else if (t->stops_game) {
        old::show_message(old::message_display(), t->text, 1, 0, t->done, t->kind, 0);
        xmn::world::enter_state(3);
    } else {
        uint32_t time = t->words * old::time_per_word();
        if (const uint32_t most = old::most_text_time(); most && most < time) time = most;
        if (const uint32_t least = old::least_text_time(); least > time) time = least;
        old::show_text_for(0, t->text, time, t->done, t->kind);
        old::may_show_text() = 0;
    }
    if (ScreenText* const first = m->texts[0].get()) port::virtual_call<void>(first, 0, 1);
    take_out(m->texts, 0);
}
void update_objective(ObjectiveManager* m, Objective* o, bool& has_failed) {
    const bool is_hidden = o->type == Hidden;
    if (o->was_counted) {
        start_effect(o->count_effect, 0);
        if (o->shows_count && o->count < o->wanted) {
            ScreenText* const t = new_block<ScreenText>();
            const char* const progress = zge::text(o->progress.name);
            const char* const shown = Objective::fill_in(o, old::format_two_texts(text::kTwoTexts, zge::text(0x40ea203), progress));
            ObjectiveManager::add_text(m, ScreenText::construct(t, shown, o->progress.words, 0, Active, old::kTextWasShown, o, 1, 2));
            o->since = m->time;
        } else if (o->count == o->wanted) o->status = Complete, o->has_changed = 1;
    }
    if (o->has_changed) {
        if (o->status == Active) {
            ObjectiveManager::play(m, o->start_effect);
            if (o->shows_start && !is_hidden) show(m, o, o->start.name, o->start.words, o->type == Training ? 1 : o->stops_game, 0, o->type == Message ? 5 : 1);
            if (o->type == Message) o->status = Inactive, o->has_changed = 1;
            o->since = m->time;
        }
        if (o->status == Failed) {
            ObjectiveManager::play(m, o->failure_effect);
            if (o->shows_failure && !is_hidden) show(m, o, o->start.name, o->start.words, 0, 0, 3);
            if (o->relevance == kRequired && !has_failed) {
                show_end(m, "Mission Failure", o, Failed);
                has_failed = true;
            }
        }
        if (o->status == Complete) {
            ObjectiveManager::play(m, o->complete_effect);
            if (o->shows_end && !is_hidden) show(m, o, o->end.name, o->end.words, 0, 0, 4);
        }
    }
    if (!o->has_changed && !o->was_counted && o->reminder != 0 && o->status == Active && !is_hidden && o->since + x87(o->reminder) < m->time) {
        ObjectiveManager::play(m, o->reminder_effect);
        show(m, o, o->start.name, o->start.words, 0, 1, 5);
        o->since = m->time;
    }
    o->was_counted = 0;
    o->has_changed = 0;
}
void update_play(ObjectiveManager* m) {
    bool all_done = true, has_failed = false;
    uint32_t count = 0;
    for (int32_t i = 0; i < m->all.count; ++i) {
        Objective* const o = m->all[i].get();
        if (o->type == Mission || o->type == Hidden) {
            ++count;
            if (o->relevance == kRequired && o->status != Complete) all_done = false;
        }
        update_objective(m, o, has_failed);
    }
    if (!all_done || !count) return;
    m->won = 1;
    m->time_after_end = 0;
    xmn::world::give_rewards();
    old::set_mission_won(1);
    show_end(m, "Mission Complete", nullptr, Complete);
}
void tell_all(uint32_t message) { old::send_to_all(old::named_objects(), message, nullptr); }
void play_end_directors(uint32_t director, const OriginalText& of_level) {
    fade_speech(0, 0, -1);
    fade_effects(0, 0, -1);
    play_director(director, 1);
    play_director(name_hash(0, old::format_text_of_text(of_level, xmn::world::LevelNames::short_name(xmn::world::names_of_levels(), old::level_kind()))), 1);
}
void update_defeat(ObjectiveManager* m, float dt) {
    constexpr uint32_t kMissionFailed = name_hash(0, "MissionFailed");
    enum Answer : uint32_t { Again = 1, ToMenu };
    switch (old::end_step()) {
    case 0: {
        play_end_directors(name_hash(0, "ObjectiveMissionFailed"), text::kMissionFailed);
        // A script may take over; it answers 1 when it is done.
        struct Function { uint8_t entity[0x28]; addr context, call; };
        const addr found = old::find_named(old::named_objects(), 0xe1eee93);
        if (const Function* const f = old::cast<Function>(guest::ptr(found), old::kFunctionType)) {
            port::Temporary<float> time;
            *time = dt;
            if (port::Original<int(addr, float*)>::call(f->call, port::Convention::Cdecl, f->context, &*time) != 1) return;
        }
        break;
    }
    case 1:
        if (!m->is_dark) ObjectiveManager::fade(m, ObjectiveManager::OutAfterDefeat, old::kNextEndStep);
        break;
    case 3:
        xmn::world::set_time_factor(1);
        old::set_mission_won(0);
        old::show_result(1);
        break;
    case 4:
        switch (old::answer_of_player()) {
        case Again:
            send_script_message(kMissionFailed, nullptr);
            tell_all(kMissionFailed);
            xmn::world::enter_state(1);
            ObjectiveManager::restart(m);
            if (!m->fade_effect) ObjectiveManager::fade(m, ObjectiveManager::In, 0);
            break;
        case ToMenu:
            send_script_message(kMissionFailed, nullptr);
            tell_all(kMissionFailed);
            old::leave_level(1);
            break;
        default:
            port::virtual_call<void>(guest::ptr(old::result_display()), 4, 1);
            if (port::virtual_call<bool>(guest::ptr(old::result_display()), 5)) old::close_result(old::result_display());
            old::end_step() = 0;
            m->status = Inactive;
            ObjectiveManager::darken(m, 0);
            return;
        }
        break;
    default: return;
    }
    ++old::end_step();
}
void update_victory(ObjectiveManager* m, float dt) {
    constexpr float kLongestSpeech = 12;
    // A button that was not down before; read twice, as the original does.
    const auto presses = [] {
        struct Pad { uint32_t unknown_00[2], a, b, unknown_10, c; };
        const Pad &first = *old::input_of_menu<Pad>(), &second = *old::input_of_menu<Pad>();
        return (second.b & second.c & first.c & first.a & 0x80) != 0;
    };
    m->time_after_end = dt + x87(m->time_after_end);
    switch (old::end_step()) {
    case 0:
        tell_all(name_hash(0, "MissionComplete"));
        play_end_directors(name_hash(0, "ObjectiveMissionComplete"), text::kMissionComplete);
        if (m->won) old::show_result(0);
        ++old::end_step();
        if (!m->is_dark) return ObjectiveManager::fade(m, ObjectiveManager::OutAfterVictory, old::kNextEndStep);
        ++old::end_step();
        return;
    case 1:
        if (!presses()) return;
        if (m->won) old::close_victory();
        old::leave_level(1);
        old::end_step() = 3;
        return;
    case 2:
        if (music_plays() && m->time_after_end < kLongestSpeech && !presses()) return;
        if (m->won) old::close_victory();
        old::leave_level(1);
        ++old::end_step();
        return;
    default: return;
    }
}
}
void ObjectiveManager::update(ObjectiveManager* m, float dt) {
    if (old::shows_all_objectives()) ObjectiveManager::show_all(m), old::shows_all_objectives() = 0; // for developers
    if (old::fails_mission()) fail(m), old::fails_mission() = 0;
    m->time = dt + x87(m->time);
    if (m->wanted_dark != m->is_dark && !--m->dark_delay) darken(m, m->wanted_dark);
    update_fade(m);
    if (m->leaves_play) {
        m->leaves_play = 0;
        xmn::world::enter_state(7);
    }
    show_next_text(m);
    switch (m->status) {
    case Active: update_play(m); break;
    case Failed: update_defeat(m, dt); break;
    case Complete: update_victory(m, dt); break;
    default: break;
    }
    if (m->has_next) enter_state(m, m->next.get());
}
} // namespace xmn::world
