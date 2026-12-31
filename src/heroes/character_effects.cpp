#include "zge/director.h"
#include "zge/libraries.h"
#include "heroes/character_effects.h"
#include "heroes/geometry.h"
#include "heroes/objects.h"
#include "world/sound_slot.h"
#include "heroes/original.h"
#include "heroes/original_scenes.h"
#include "zge/memory.h"
#include "zge/string.h"
#include "zge/xml.h"
#include "zge/xml_loader.h"

namespace xmn::heroes {
using namespace original;
using port::addr;
namespace {
using zge::x87;
enum PictureFlags : uint16_t { Follows = 3, Usual = 2, Placed = 0x200 };
void read_text(zge::String* to, const zge::XmlDocument& xml, const char* name) {
    const zge::TemporaryString raw, clean;
    xml.attribute(&*raw, name);
    zge::trimmed(&*clean, *raw);
    to->assign(*clean);
}
uint8_t* show_requested(PictureRequest* r) {
    uint8_t* const made = make_picture(r);
    r->table = kPictureRequestTable;
    if (uint32_t* const holder = r->holder.get()) port::virtual_call<void>(holder, 0, 1u);
    return made;
}
const Vector* voice_place(uint32_t model) { return guest::ptr<const Vector>(model + 0x10); }
template <class F> void take_all(zge::HashTable* table, F&& f) {
    for (zge::HashEntry* e = zge::first(table); e;) {
        zge::HashEntry* const next = zge::following(table, e);
        f(e);
        e = next;
    }
    zge::destroy(table);
}
}

CharacterEffects* effects_of(const Hero* f) { return guest::ref<Ptr<CharacterEffects>>(guest::to_guest(f) + 0xd68).get(); }
PictureRequest* PictureRequest::begin() {
    table = kPictureRequestTable;
    place = {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};
    always_0_at_80 = name = definition = 0;
    holder = {};
    zge::create(&entry);
    entry.key = 0;
    flags = Usual;
    return this;
}
PictureRequest* request_picture(PictureRequest* r, uint32_t name, uint32_t model) {
    r->table = kPictureRequestTable;
    r->place = {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};
    r->name = name;
    r->definition = 0;
    r->holder = {};
    if (uint32_t* const holder = model ? take_holder() : nullptr) {
        make_holder(holder, model, 0, 0);
        holder[0] = kModelHolderTable;
        holder[7] = model;
        r->holder = keep(holder);
    }
    r->always_0_at_80 = 0;
    zge::create(&r->entry);
    r->flags = Usual;
    return r;
}
void stand_along(Matrix* to, Vector* ahead) {
    static const float kSteep = 0.949999988f;
    const auto unit = [](Vector* v) { geometry::make_unit(v, x87(v->x) * v->x + x87(v->y) * v->y + x87(v->z) * v->z); };
    unit(ahead);
    geometry::put(&to->row[2], *ahead);
    to->row[0] = geometry::cross(*ahead, zge::absolute(ahead->y) > kSteep ? Vector{1, 0, 0, 0} : Vector{0, -1, 0, 0});
    unit(&to->row[0]);
    to->row[1] = geometry::cross(to->row[2], to->row[0]);
}
uint8_t* new_picture(const char* name, const Vector* place) {
    const StackObject<PictureRequest> r;
    with_text(name, [&](const char* text) { request_free_picture(r.get(), guest::to_guest(text), 0); });
    if (place) {
        geometry::put(&r->place.row[3], *place);
        r->flags |= Placed;
    }
    return show_requested(r.get());
}
void drop_picture(Ptr<uint8_t>* p) {
    if (!*p) return;
    --guest::ref<uint32_t>(guest::to_guest(p->get()) + 0x10c);
    forget_picture(p);
}

CharacterEffects* CharacterEffects::create(uint32_t name, const char* file) {
    zge::create(static_cast<zge::HashEntry*>(this));
    key = name;
    combat = zge::name_hash(name, ".CombatFX");
    event_scenes = zge::name_hash(name, ".EventFX");
    constexpr uint32_t kBuckets = 10;
    zge::create(&events, kBuckets);
    *events_being_read = keep(&events);
    scope = combat;
    set_scope_library(scope);
    read_effects_file(*effect_files, file, 0, 1);
    add_library(guest::ref<Ptr<uint8_t>>(guest::to_guest(the_level()) + 0xc).get(), scope, kNoText);
    if (const void* const scene = zge::find_library_script(scope, "CharacterFX"_id)) {
        Director* const made = new_free_director(scene);
        made->is_kept = 0;
        made->start();
    }
    zge::insert(&*character_effects, this);
    set_only_20 = 0;
    *events_being_read = {};
    playing = 0;
    return this;
}
void CharacterEffects::destroy() {
    zge::remove(&*character_effects, this);
    take_all(&events, [](zge::HashEntry* e) { zge::operator_delete(e); });
}
void destroy_all_character_effects() {
    take_all(&*character_effects, [](zge::HashEntry* e) {
        static_cast<CharacterEffects*>(e)->destroy();
        zge::operator_delete(e);
    });
}
uint32_t CharacterEffects::play_blocked(const uint32_t* sound, const Vector* place, const Vector* velocity, uint32_t surface, uint32_t which) {
    auto* const named = reinterpret_cast<const xmn::world::NamedSound*>(sound);
    if (named->kind() == xmn::world::NamedSound::Table) {
        const port::Temporary<SoundRequest> request;
        *request = {*sound, keep(place), keep(velocity), keep(&guest::ref<const Vector>(kUp)), surface, which, 0, 0};
        return play(&*request, true);
    }
    xmn::world::play_once(named, reinterpret_cast<const xmn::world::Vec*>(place), reinterpret_cast<const xmn::world::Vec*>(velocity), surface, 1);
    return 1;
}
uint32_t CharacterEffects::find_sounds(uint32_t name) const { return sounds_of_attack(name, combat); }
CharacterEvent* CharacterEffects::find_event(uint32_t name) const { return static_cast<CharacterEvent*>(zge::find(&events, name)); }

uint32_t CharacterEffects::show_effect(uint32_t name, const SoundRequest* s) {
    static const float kNothing = 9.99999975e-06f;
    const StackObject<PictureRequest> r;
    request_picture(r.get(), name, s->other_model);
    r->flags &= uint16_t(~Follows);
    if (const Vector* const place = s->place.get()) {
        const Vector* const v = s->velocity.get();
        if (v && x87(v->x) * v->x + x87(v->y) * v->y + x87(v->z) * v->z > kNothing) {
            const StackObject<Vector> back;
            back->x = -v->x;
            back->y = -v->y;
            back->z = -v->z;
            stand_on(&r->place, back.get());
        }
        r->place.row[3].x = place->x;
        r->place.row[3].y = place->y;
        r->place.row[3].z = place->z;
    }
    last_picture = keep(show_requested(r.get()));
    return 1;
}
uint32_t CharacterEffects::play(const SoundRequest* s, bool shows) {
    struct Sound { uint32_t voice[2], effect; };
    struct Sounds { uint32_t unknown_00; Ptr<Sound> all; uint8_t kind; };
    enum Kind : uint8_t { Only = 1, WithEffect, Many };
    const Sounds* const found = static_cast<const Sounds*>(sounds_of_surface(s->sounds, s->surface, "Default"_id));
    if (!found || found->kind < Only || found->kind > Many) return 0;
    Sound* const sound = found->all.get() + (found->kind == Many ? s->which : 0);
    play_voice(reinterpret_cast<Voice*>(sound), guest::to_guest(s->place.get()), guest::to_guest(s->velocity.get()), 0, 1);
    if (found->kind != Only && shows) show_effect(sound->effect, s);
    return 1;
}
void CharacterEffects::play_sound(uint32_t sounds, const Vector* place, const Vector* velocity, const Vector* normal, uint32_t surface, uint32_t which) {
    const StackObject<SoundRequest> s;
    *s = {sounds, {guest::to_guest(place)}, {guest::to_guest(velocity)}, {guest::to_guest(normal)}, surface, which, 0, 0};
    play(s.get(), true);
}
uint32_t CharacterEffects::show_event(const CharacterEvent* e, uint32_t model, Ptr<uint8_t>* picture, uint32_t flags) {
    if (e->picture) {
        const StackObject<PictureRequest> r;
        request_picture(r.get(), e->picture, model);
        r->flags |= uint16_t(flags);
        uint8_t* const made = show_requested(r.get());
        if (picture) *picture = keep(made);
    }
    if (e->sound) {
        const StackObject<Voice> v;
        make_voice(v.get(), 0);
        load_voice(v.get(), e->sound, 0, 1);
        play_voice(v.get(), guest::to_guest(voice_place(model)), 0, 0, 1);
        forget_voice(v.get());
    }
    return 1;
}
uint32_t CharacterEffects::play_event(uint32_t name, uint32_t model, Ptr<uint8_t>* picture, uint32_t flags) {
    if (const CharacterEvent* const e = find_event(name)) return show_event(e, model, picture, flags);
    if (picture) *picture = {};
    return 0;
}

// ---- files ----------------------------------------------------------------------------------------------------------------------------
bool read_character_events(uint32_t, zge::XmlDocument* xml, uint32_t target, uint32_t argument) {
    return xml->into() && port::virtual_call<bool>(readers(), 1, xml, target, xml->hashed_name(), argument, 1u);
}
bool read_character_scenes(uint32_t, zge::XmlDocument* xml, uint32_t, uint32_t) { // the animations for how strong the hero has become
    const uint8_t strength = upgrade_of(Who(*chosen_hero), 1);
    const zge::TemporaryString text("");
    const auto load = [&](const char* attribute) {
        read_text(&*text, *xml, attribute);
        return text->length ? guest::to_guest(zge::load_animations(zge::picture_set(), zge::name_hash(0, text->text.get()))) : 0;
    };
    if (load(strength < 2 ? "UpgradeScene1" : strength < 4 ? "UpgradeScene2" : "UpgradeScene3")) return true;
    read_text(&*text, *xml, "Scene");
    guest::to_guest(zge::load_animations(zge::picture_set(), zge::name_hash(0, text->text.get())));
    return true;
}
bool read_character_event(uint32_t, zge::XmlDocument* xml, uint32_t, uint32_t) {
    if (!*events_being_read) return true;
    const zge::TemporaryString text("");
    read_text(&*text, *xml, "name");
    auto* const e = static_cast<CharacterEvent*>(zge::operator_new(sizeof(CharacterEvent)));
    const uint32_t name = zge::name_hash(0, text->text.get());
    zge::create(static_cast<zge::HashEntry*>(e));
    e->key = name;
    e->picture = e->sound = 0;
    zge::insert(events_being_read->get(), e);
    read_text(&*text, *xml, "vfx");
    if (text->length) e->picture = zge::name_hash(0, text->text.get());
    read_text(&*text, *xml, "sound");
    if (text->length) e->sound = zge::name_hash(0, text->text.get());
    return true;
}

// ---- blur -----------------------------------------------------------------------------------------------------------------------------
void make_blur() {
    auto* const b = static_cast<Blur*>(zge::operator_new(sizeof(Blur)));
    if (b) *b = {};
    *blur = keep(b);
}
void destroy_blur() {
    if (Blur* const b = blur->get()) {
        zge::operator_delete(b);
        *blur = {};
    }
    the_camera()->stop_blur();
}
void start_blur(uint32_t strength) {
    (*blur)->fades = 0;
    the_camera()->start_blur(uint8_t(strength));
}
void stop_blur(float seconds) {
    const uint8_t strength = the_camera()->blur_strength;
    Blur* const b = blur->get();
    b->now = strength;
    b->seconds = seconds;
    b->fades = 1;
    b->from = strength;
}
void update_blur(float seconds) {
    static const float kFull = 1, kMost = 255;
    Blur* const b = blur->get();
    if (!b->fades) return;
    if (b->now == 0) {
        the_camera()->stop_blur();
        b->fades = 0;
        return;
    }
    x87 part = x87(seconds) / b->seconds;
    if (part > kFull) part = kFull;
    x87 now = part * -b->from + b->now;
    if (!(now < kMost)) now = kMost;
    else if (now < 0) now = 0;
    b->now = float(now);
    the_camera()->set_blur(uint8_t(int64_t(now)));
}
} // namespace xmn::heroes
