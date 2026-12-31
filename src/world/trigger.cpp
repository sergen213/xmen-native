#include "bodies/counts.h"
#include "sounds/stream_voices.h"
#include "world/objectives.h"
#include "zge/properties.h"
#include "world/sound_slot.h"
#include "world/spline_camera.h"
#include "zge/physics_world.h"
#include "zge/paths.h"
#include "world/level_things.h"
#include "world/trigger.h"
#include "world/aiming.h"
#include "world/ai_entity.h"
#include "world/ai_task.h"
#include "world/original.h"
#include "zge/shape_phantom.h"
#include "zge/entity.h"
#include "zge/original.h"
#include "zge/text.h"
#include <cstring>

namespace xmn::world {
using zge::name_hash;
namespace {
namespace old = original;
enum Kind : int { Bits = 1, Bytes = 2, Numbers = 4, Floats = 5, Texts = 6 }; // of properties
zge::Entity* engine(Trigger* t) { return reinterpret_cast<zge::Entity*>(t); }
template <class T> T* cast(void* who, addr type) { return old::cast<T>(who, type); }
AIEntity* as_enemy(void* who) { return cast<AIEntity>(who, old::kAIEntityType); }
void* as_hero(void* who) { return cast<void>(who, old::kCharacterType); }
uint32_t name_of(const void* who) { return static_cast<const AIEntity*>(who)->name; }
uint32_t type_of(void* who) { return port::virtual_call<uint32_t>(who, 10); }
void* find(uint32_t name, uint32_t type) { return find_object(name, type); }
uint32_t number(Trigger* t, uint32_t at) { return zge::whole_property(Trigger::properties(t), Numbers, at); }
uint32_t own_number(Trigger* t, uint32_t at) { return zge::whole_property(t->call<addr>(Trigger::OtherProperties), Numbers, at); }
addr new_effect(uint32_t name) {
    const addr definition = name ? old::find_effect(name) : 0;
    if (!definition) return 0;
    const addr memory = old::ending_effect_memory(0xc0);
    return memory ? old::construct_ending_effect(memory, definition, 1) : 0;
}
// `stays`: until somebody ends it.
void start(Trigger* t, addr effect, uint32_t stays) {
    guest::ref<uint32_t>(effect + 0x3c) = stays;
    if (t->director) port::virtual_call<void>(guest::ptr(effect), 19, t->director);
    port::virtual_call<void>(guest::ptr(effect), 3, 0);
}
void show_on(Trigger* t, uint32_t name, void* who) {
    const addr effect = new_effect(name);
    if (!effect) return;
    guest::ref<addr>(effect + 0x94) = port::virtual_call<addr>(who, 6);
    start(t, effect, 0);
}
void show_if_enabled(Trigger* t, uint32_t at, void* who) { if (!t->is_ending && t->is_enabled()) show_on(t, number(t, at), who); }
bool is_seen(Trigger* t, void* who) {
    return (t->sees_heroes && as_hero(who)) || (t->sees_enemies && as_enemy(who)) || Trigger::is_seen_mobile(t, who);
}
template <class T> T* finish(T* t, uint32_t with_memory) {
    Trigger::destruct(t);
    if (with_memory & 1) zge::operator_delete(t);
    return t;
}
template <class T> T* make(const char* name, const void* source, addr table, addr listener) {
    T* const t = static_cast<T*>(Trigger::construct(guest::ptr<T>(old::allocate(sizeof(T))), name, source));
    t->table = table;
    t->contact_listener = listener;
    return t;
}
void set_tables(Trigger* t, addr table, addr listener) { t->table = table, t->contact_listener = listener; }
bool is_finished(addr effect) { return port::virtual_call<bool>(guest::ptr(effect), 18); }
void end(addr& effect) { old::release_object(effect), effect = 0; }
}

// ---- what a level says about it
addr Trigger::properties(Trigger* t) {
    const addr own = t->call<addr>(Properties);
    return own ? own : t->call<addr>(OtherProperties);
}
int Trigger::get_enabled(Trigger* t) { return t->is_enabled(); }
int Trigger::is_seen_enemy(Trigger* t, void* who) { return t->sees_enemies && as_enemy(who); }
int Trigger::is_seen_mobile(Trigger* t, void* who) { return t->sees_mobiles && cast<void>(who, old::kMobileType); }

// ---- creation and end
namespace {
// A trigger in the form of a box is a phantom around the shape of the level.
void create_box(Trigger* t, addr body, addr shape, zge::GraphicObject* object) {
    struct Box { Vec low, high; };
    Local<Box> box;
    port::virtual_call<void>(guest::ptr(shape), 3, old::transform_of_body(body), 0.0f, &*box);
    Local<Vec> half;
    Local<Matrix> at;
    for (uint32_t i = 0; i < 4; ++i) {
        (*half)[i] = 0.5f * (box->high[i] - box->low[i]);
        at->position[i] = 0.5f * (box->high[i] + box->low[i]);
    }
    const addr box_shape = old::construct_box(old::allocate_counted(0x20, 0x24), &*half, old::skin_of_boxes());
    at->right.x = at->up.y = at->forward.z = 1;
    t->phantom = guest::to_guest(guest::ptr<zge::EntityShapePhantom>(old::allocate_counted(zge::EntityShapePhantom::kBytes, zge::original::kPhantoms))
        ->create(reinterpret_cast<zge::Entity*>(t), guest::ptr<zge::Shape>(box_shape), reinterpret_cast<const zge::Matrix*>(&*at), old::collision_filter(body)));
    old::add_phantom_listener(t->phantom, &t->contact_listener);
    zge::destroy_body_of(object);
}
void create_callback(Trigger* t, addr body, addr shape) {
    const auto counted = [](uint32_t bytes, addr table) {
        const addr o = old::allocate_counted(bytes, 0x24);
        guest::ref<uint16_t>(o + 6) = 1;
        guest::ref<uint32_t>(o + 8) = 0;
        guest::ref<addr>(o) = table;
        return o;
    };
    t->shape_callback = counted(0x10, old::kTriggerCallbackTable);
    guest::ref<addr>(t->shape_callback + 0xc) = guest::to_guest(t);
    const addr both = counted(0x14, old::kTriggerShapeTable); // of the shape and the callback
    guest::ref<addr>(both + 0x10) = t->shape_callback;
    guest::ref<addr>(both + 0xc) = shape;
    old::add_user(t->shape_callback);
    old::add_user(shape);
    port::virtual_call<void>(guest::ptr(body), 2, both);
    old::remove_user(both);
    t->body = body;
    old::add_user(body);
}
void read_zone(Trigger* t, addr shape, const Matrix* axes) {
    enum ShapeKind : int { Sphere = 4, Box = 7 };
    Local<Vec> size;
    switch (port::virtual_call<int>(guest::ptr(shape), 2)) {
    case Sphere: size->w = guest::ref<float>(shape + 0xc); return old::construct_zone(t->zone, &*size, axes, 2);
    case Box: *size = {guest::ref<float>(shape + 0x10), guest::ref<float>(shape + 0x14), guest::ref<float>(shape + 0x18), 0}; return old::construct_zone(t->zone, &*size, axes, 3);
    default: return;
    }
}
}
Trigger* Trigger::construct(Trigger* t, const char* name, const void* source) {
    old::construct_entity(t, name, source);
    set_tables(t, old::kTriggerTable, old::kTriggerListenerTable);
    t->director = 0;
    t->is_ending = 0;
    t->phantom = t->body = t->shape_callback = 0;
    t->was_switched = 1;
    t->inside = {{}, 0, 0x80000000};
    t->leaving = {{}, 0, 0x80000000};
    t->entering = {{}, 0, 0x80000000};
    xmn::world::NamedSound::construct(guest::ptr<world::NamedSound>(guest::to_guest(t->sound)), 0);
    xmn::world::VoiceSlot::construct(guest::ptr<world::VoiceSlot>(guest::to_guest(t->sound_slot)));
    std::memset(t->zone, 0, sizeof(Trigger) - offsetof(Trigger, zone));
    const addr from = properties(t);
    const auto bit = [&](uint32_t n) { return uint32_t(zge::has_property(from, Bits, n)); };
    t->is_visible = zge::flag_property(from, Bytes, 0);
    t->is_box = zge::flag_property(from, Bytes, 1);
    t->leave_order = zge::flag_property(from, Bytes, 2);
    t->only_once = bit(0x62);
    t->resets_itself = bit(0x61);
    t->sees_heroes = bit(0x63);
    t->sees_enemies = bit(0x64);
    t->sees_mobiles = bit(0x65);
    zge::GraphicObject* const object = engine(t)->object();
    const addr owner = old::owner_of_bodies(guest::to_guest(object));
    old::update_body_owner(owner, 0, 0);
    const addr body = guest::ref<addr>(owner + 0xa0);
    const addr shape = old::shape_of(body);
    Local<Matrix> axes;
    engine(t)->matrix(reinterpret_cast<zge::Matrix*>(&*axes));
    axes->position.x = axes->position.y = axes->position.z = 0;
    read_zone(t, shape, &*axes);
    if (t->is_visible && t->is_box) create_box(t, body, shape, object);
    else create_callback(t, body, shape);
    old::show_instance(guest::to_guest(object), 0, 1);
    start_director(t);
    t->wanted = bit(0x60);
    switch_to(t, t->wanted);
    return t;
}
void Trigger::destruct(Trigger* t) {
    set_tables(t, old::kTriggerTable, old::kTriggerListenerTable);
    t->is_ending = 1;
    if (t->is_enabled()) switch_to(t, 0);
    if (t->phantom) {
        old::remove_phantom_listener(t->phantom, &t->contact_listener);
        old::remove_user(t->phantom);
        t->phantom = 0;
    }
    if (t->body) {
        old::remove_user(t->body);
        t->body = 0;
        guest::ref<addr>(t->shape_callback + 0xc) = 0;
        old::remove_user(t->shape_callback);
        t->shape_callback = 0;
    }
    xmn::world::VoiceSlot::destruct(guest::ptr<world::VoiceSlot>(guest::to_guest(t->sound_slot)));
    xmn::world::NamedSound::destruct(guest::ptr<world::NamedSound>(guest::to_guest(t->sound)));
    t->entering.release();
    t->leaving.release();
    t->inside.release();
    t->contact_listener = old::kNoTriggerListenerTable;
    t->table = old::kGameEntityTable;
    old::destruct_entity(t);
}
Trigger* Trigger::create(const char* name, const void* source) { return construct(guest::ptr<Trigger>(old::allocate(sizeof(Trigger))), name, source); }
Trigger* Trigger::destroy(Trigger* t, uint32_t with_memory) { return finish(t, with_memory); }
void destroy_entity(void* entity) { if (entity) port::virtual_call<void>(entity, 7, 1); }

// ---- its effects
void Trigger::show_entry(Trigger* t, void* who) { show_if_enabled(t, 4, who); }
void Trigger::show_exit(Trigger* t, void* who) { show_if_enabled(t, 8, who); }
void Trigger::start_director(Trigger* t) {
    if (t->is_ending) return;
    const uint32_t name = number(t, 0x14);
    if (!name) {
        if (t->director) old::release_object(t->director);
        t->director = 0;
        return;
    }
    const addr definition = old::find_effect(name);
    if (!definition) return;
    if (t->director) old::release_object(t->director);
    const addr memory = old::effect_memory(0xb0);
    t->director = memory ? old::construct_effect(memory, definition, 1) : 0;
    guest::ref<uint32_t>(t->director + 0x3c) = 1;
    guest::ref<addr>(t->director + 0x94) = t->call<addr>(GetModel);
    port::virtual_call<void>(guest::ptr(t->director), 3, 0);
}
void Trigger::show_start(Trigger* t) { if (!t->is_ending) show_on(t, number(t, 0x18), t); }
void Trigger::show_end(Trigger* t) { if (!t->is_ending) show_on(t, number(t, 0x1c), t); }
void Trigger::play_sound(Trigger* t, const void* sound) {
    constexpr uint32_t kStream = 5;
    constexpr uint16_t kNone = 0xffff;
    const addr slot = guest::to_guest(t->sound_slot), own = guest::to_guest(t->sound);
    xmn::world::NamedSound::assign(guest::ptr<world::NamedSound>(own), static_cast<const world::NamedSound*>(sound));
    const auto kind = [&] { return t->sound[1] & 7; };
    const auto play = [&] { old::play_in_slot(slot, own, t->call<const Vec*>(Place), 0, 0, 0, 1, -1); };
    if (kind() == kStream) {
        const uint32_t stream = t->has_zone ? old::stream_of(kind() == kStream ? t->sound[0] : 0) : kNone;
        if (uint16_t(stream) == kNone) {
            play();
            const uint32_t playing = guest::ref<uint16_t>(slot);
            if (t->has_zone && playing != kNone) xmn::sounds::add_zone(playing, reinterpret_cast<const sounds::Zone*>(t->zone));
        } else if (!xmn::sounds::has_zone(stream, reinterpret_cast<const sounds::Zone*>(t->zone))) {
            const Vec* const from = old::place_of_stream(stream);
            const Vec* const here = t->call<const Vec*>(Place);
            t->zone_offset[0] = here->x - x87(from->x), t->zone_offset[1] = here->y - x87(from->y), t->zone_offset[2] = here->z - x87(from->z);
            xmn::sounds::add_zone(stream, reinterpret_cast<const sounds::Zone*>(t->zone));
        }
    } else play();
    if (t->sound_slot[1] & 1 && kind() != 1) old::move_speech(slot, t->call<const Vec*>(Place), 0, int(own));
}
void Trigger::switch_sound(Trigger* t, uint8_t on) {
    constexpr uint32_t kStream = 5;
    const addr slot = guest::to_guest(t->sound_slot);
    if (on == (t->sound_slot[1] & 1)) return;
    if (on) return play_sound(t, t->sound);
    if ((t->sound[1] & 7) != kStream) return xmn::world::VoiceSlot::stop(guest::ptr<world::VoiceSlot>(slot));
    if (!t->has_zone) return;
    const uint32_t stream = old::stream_of(t->sound[0]);
    if (uint16_t(stream) == 0xffff || !xmn::sounds::has_zone(stream, reinterpret_cast<const sounds::Zone*>(t->zone))) return;
    xmn::sounds::remove_zone(stream, reinterpret_cast<const sounds::Zone*>(t->zone));
    if (!xmn::sounds::has_any_zone(stream)) xmn::world::VoiceSlot::stop(guest::ptr<world::VoiceSlot>(slot));
}

// ---- who is inside
void Trigger::enable(Trigger* t, uint32_t on) { t->wanted = on; }
int Trigger::message(Trigger* t, uint32_t name, void* data) {
    constexpr uint32_t kStep = 0, kEndDirector = 2, kNoAutoReset = 0x17b87a4, kHeroDied = 0x7282044;
    switch (name) {
    case kStep: t->call<void>(Step, *static_cast<const float*>(data)); return 1;
    case kEndDirector:
        if (t->director) old::release_object(t->director); // the original keeps the address
        return 0;
    case kNoAutoReset: t->resets_itself = 0; return 1;
    case kHeroDied:
        if (t->resets_itself) t->call<void>(Reset);
        return 1;
    case name_hash(0, "ENABLE_AUTO_RESET"): t->resets_itself = 1; return 1;
    case name_hash(0, "RESET"): t->call<void>(Reset); return 1;
    case name_hash(0, "Enable"): t->call<void>(Enable, 1); return 1;
    case name_hash(0, "Disable"): t->call<void>(Enable, 0); return 1;
    default: return 0;
    }
}
namespace {
// Tells who was inside last, or each one, that he is out.
bool tells_exit(const Trigger* t) { return t->leave_order == Trigger::Each || (t->leave_order == Trigger::OnlyFirstAndLast && t->inside.count == 1); }
}
void Trigger::switch_to(Trigger* t, uint32_t on) {
    if (!t->phantom && !t->body) return;
    if ((on != 0) == t->is_enabled()) return;
    const addr world = guest::to_guest(zge::physics_world());
    if (on) {
        t->inside.count = t->leaving.count = 0;
        t->was_switched = 1;
        if (t->phantom) old::add_phantom(world, t->phantom);
        else {
            old::add_body(guest::ptr(world), t->body, 1);
            old::show_instance(guest::to_guest(engine(t)->object()), 0, 1);
        }
        return show_start(t);
    }
    if (t->phantom) {
        t->inside.count = t->leaving.count = 0;
        old::remove_phantom(world, t->phantom);
        return show_end(t);
    }
    while (t->inside.count > 0) {
        if (tells_exit(t))
            if (void* const who = find(t->inside[0].name, t->inside[0].type)) {
                t->call<void>(Leaves, who);
                show_exit(t, who);
            }
        t->inside.remove(0);
    }
    t->inside.count = t->leaving.count = 0;
    port::Temporary<uint32_t> result;
    old::remove_body(guest::ptr(world), &*result, t->body);
    show_end(t);
}
void Trigger::touched(addr listener, const original::PhantomTouches* news) {
    Trigger* const t = guest::ptr<Trigger>(listener - offsetof(Trigger, contact_listener));
    const addr place = news->shape_place;
    void* const who = entity_of_place(place);
    if (!who || !is_seen(t, who)) return;
    const auto is_him = [&](const auto& v) { return v.who.value == guest::to_guest(who); };
    for (int32_t i = 0; i < t->leaving.count; ++i)
        if (is_him(t->leaving[i])) return t->leaving.remove(i); // he is back
    for (int32_t i = 0; i < t->inside.count; ++i) if (is_him(t->inside[i])) return;
    bodies::count(bodies::Told::Trigger);
    const Visitor visitor{place, {guest::to_guest(who)}, name_of(who), type_of(who)};
    if (t->leave_order == Each || (t->leave_order == OnlyFirstAndLast && !t->inside.count)) t->entering.append(visitor);
    t->inside.append(visitor);
}
void Trigger::left(addr listener, const original::PhantomTouches* news) {
    Trigger* const t = guest::ptr<Trigger>(listener - offsetof(Trigger, contact_listener));
    const addr place = news->shape_place;
    void* const who = entity_of_place(place);
    if (!who || !is_seen(t, who)) return;
    for (int32_t i = 0; i < t->leaving.count; ++i) if (t->leaving[i].who.value == guest::to_guest(who)) return;
    t->leaving.append({place, {guest::to_guest(who)}, 0});
}
void shape_touched(void* callback, addr, addr shape_place, addr) {
    Trigger* const t = guest::ref<Ptr<Trigger>>(guest::to_guest(callback) + 0xc).get();
    port::Temporary<old::PhantomTouches> news;
    news->shape_place = shape_place;
    port::virtual_call<void>(&t->contact_listener, 0, &*news);
}
void shape_left(void* callback, addr, addr shape_place) {
    Trigger* const t = guest::ref<Ptr<Trigger>>(guest::to_guest(callback) + 0xc).get();
    port::Temporary<old::PhantomTouches> news;
    news->shape_place = shape_place;
    port::virtual_call<void>(&t->contact_listener, 1, &*news);
}
void Trigger::step(Trigger* t, float dt) {
    if (t->wanted != uint32_t(t->is_enabled())) switch_to(t, t->wanted);
    if (t->sound_slot[1] & 1 && (t->sound[1] & 7) != 1) old::move_speech(guest::to_guest(t->sound_slot), t->call<const Vec*>(Place), 0, int(guest::to_guest(t->sound)));
    if (!t->is_enabled()) return;
    while (t->entering.count > 0) {
        if (void* const who = find(t->entering[0].name, t->entering[0].type)) {
            t->call<void>(Enters, who);
            show_entry(t, who);
            if (t->only_once) t->call<void>(Enable, 0);
        }
        t->entering.remove(0);
    }
    t->was_switched = 0;
    const float patience = zge::number_property(properties(t), Floats, 0x10);
    for (int32_t i = 0; i < t->leaving.count;) {
        t->leaving[i].time = dt + x87(t->leaving[i].time);
        if (!(t->leaving[i].time > patience)) { ++i; continue; }
        for (int32_t k = 0; k < t->inside.count; ++k) {
            if (t->inside[k].who.value != t->leaving[i].who.value) continue;
            if (tells_exit(t))
                if (void* const who = find(t->inside[k].name, t->inside[k].type)) {
                    show_exit(t, who);
                    t->call<void>(Leaves, who);
                }
            t->inside.remove(k);
            break;
        }
        t->leaving.remove(i);
    }
}

// ---- cameras
void destruct_camera_trigger(Trigger* t) {
    set_tables(t, old::kCameraTriggerTable, old::kCameraTriggerListenerTable);
    Trigger::destruct(t);
}
CameraTrigger* CameraTrigger::destroy(CameraTrigger* t, uint32_t with_memory) {
    set_tables(t, old::kCameraTriggerTable, old::kCameraTriggerListenerTable);
    return finish(t, with_memory);
}
void CameraTrigger::enable(CameraTrigger* t, uint32_t on) {
    if (uint32_t(t->is_enabled()) == on) return;
    if (on || t->undoes_it)
        for (uint32_t i = 0; i < uint32_t(t->inside.count); ++i)
            if (void* const who = find(t->inside[int32_t(i)].name, t->inside[int32_t(i)].type); is_seen_hero(t, who)) t->call<void>(on ? Enters : Leaves, who);
    Trigger::enable(t, on);
}
SplineTrigger* SplineTrigger::create(const char* name, const void* source) {
    SplineTrigger* const t = make<SplineTrigger>(name, source, old::kSplineTriggerTable, old::kSplineTriggerListenerTable);
    t->unknown_120[0] = 0;
    t->path = t->look_path = t->camera = 0;
    return t;
}
SplineTrigger* SplineTrigger::destroy(SplineTrigger* t, uint32_t with_memory) {
    set_tables(t, old::kSplineTriggerTable, old::kSplineTriggerListenerTable);
    destruct_camera_trigger(t);
    if (with_memory & 1) zge::operator_delete(t);
    return t;
}
void SplineTrigger::enters(SplineTrigger* t, void* who) {
    struct Name { char text[0x40]; };
    void* const hero = as_hero(who);
    if (!hero) return;
    const addr camera = old::camera_of_hero(hero);
    if (!camera || !t->is_enabled()) return;
    if (!t->path) {
        port::Temporary<Name> name;
        const addr from = t->call<addr>(OtherProperties);
        const auto path = [&](uint32_t at) {
            zge::text_property(from, Texts, at, name->text);
            return guest::to_guest(zge::find_path(name_hash(0, name->text)));
        };
        t->path = path(0x20);
        if (t->path) t->look_path = path(0x40);
    }
    if (t->path) t->camera = guest::to_guest(follow_path_with_camera(camera, t->path, t->look_path));
}

// ---- doors
namespace {
bool door_minds(DoorTrigger* t, void* who, bool leaves) {
    const addr from = t->call<addr>(Trigger::OtherProperties);
    const uint8_t kind = zge::flag_property(from, Bytes, 0x24);
    const uint32_t name = own_number(t, 0x30), item = own_number(t, 0x34);
    const auto has_name = [&](const void* e) { return !name || name_of(e) == name; };
    switch (kind) {
    case DoorTrigger::Anything: return has_name(who);
    case DoorTrigger::Heroes: {
        void* const hero = as_hero(who);
        return hero && (!item || DoorTrigger::carried(guest::ptr<const Trigger::Array<uint32_t>>(guest::to_guest(hero) + 0xac), item)) && has_name(hero);
    }
    case DoorTrigger::Enemies: {
        AIEntity* const enemy = as_enemy(who);
        return enemy && has_name(enemy);
    }
    case DoorTrigger::HeroesAndEnemies: {
        AIEntity* const enemy = as_enemy(who);
        if (!enemy && !as_hero(who)) return false;
        // The name counts only on the way in. A hero has none: the original reads address 12 when the door wants one.
        return leaves || !name || (enemy && name_of(enemy) == name);
    }
    default: return false;
    }
}
void move_door(DoorTrigger* t, uint32_t at) {
    if (const addr effect = new_effect(own_number(t, at))) {
        t->movement = effect;
        start(t, effect, 1);
    }
}
}
DoorTrigger* DoorTrigger::create(const char* name, const void* source) {
    DoorTrigger* const t = make<DoorTrigger>(name, source, old::kDoorTriggerTable, old::kDoorTriggerListenerTable);
    t->is_open = t->visitors = 0;
    t->movement = 0;
    return t;
}
DoorTrigger* DoorTrigger::destroy(DoorTrigger* t, uint32_t with_memory) {
    set_tables(t, old::kDoorTriggerTable, old::kDoorTriggerListenerTable);
    if (t->movement) end(t->movement);
    return finish(t, with_memory);
}
void DoorTrigger::enable(DoorTrigger* t, uint32_t on) {
    if (on == uint32_t(t->is_enabled())) return;
    if (on) t->visitors = t->is_open = 0;
    Trigger::enable(t, on);
}
const uint32_t* DoorTrigger::carried(const Array<uint32_t>* things, uint32_t name) {
    for (int32_t i = things->count - 1; i >= 0; --i)
        if (things->items.get()[i] == name) return &things->items.get()[i];
    return nullptr;
}
void DoorTrigger::enters(DoorTrigger* t, void* who) { if (door_minds(t, who, false)) ++t->visitors; }
void DoorTrigger::leaves(DoorTrigger* t, void* who) { if (door_minds(t, who, true)) --t->visitors; }
void DoorTrigger::step(DoorTrigger* t, float dt) {
    Trigger::step(t, dt);
    if (t->movement) {
        if (is_finished(t->movement)) end(t->movement);
        return;
    }
    if (!t->inside.count) t->visitors = 0;
    if ((t->visitors != 0) == (t->is_open != 0)) return;
    move_door(t, t->visitors ? 0x28 : 0x2c);
    t->is_open = t->visitors != 0;
}

// ---- what hurts or moves whoever stays inside
namespace {
// Forgets who has left.
void forget_absent(const Trigger* t, Victims& v) {
    if (t->inside.count == v.list.count) return;
    for (int32_t i = 0; i < v.list.count;) {
        const uint32_t name = v.list[i].name;
        bool is_inside = false;
        for (int32_t k = 0; k < t->inside.count && !is_inside; ++k) is_inside = t->inside[k].name == name;
        if (is_inside) ++i;
        else v.list.remove(i);
    }
}
template <class F> void repeat(Trigger* t, Victims& v, F act) {
    const float pause = zge::number_property(Trigger::properties(t), Floats, 0x38);
    if (!(pause > 0)) return;
    for (int32_t i = 0; i < v.list.count; ++i) {
        void* const who = find(v.list[i].name, v.list[i].type);
        if (!who) v.list.remove(i);                        // the one that takes his place waits until the next step
        else if (pause + x87(v.list[i].since) < v.age) act(v.list[i], who);
    }
}
// false: he is known already.
bool add_victim(Victims& v, void* who) {
    const uint32_t name = name_of(who), type = type_of(who);
    for (int32_t i = 0; i < v.list.count; ++i) if (v.list[i].name == name) return false;
    v.list.append({name, type, v.age});
    return true;
}
}
HurtTrigger* HurtTrigger::create(const char* name, const void* source) {
    HurtTrigger* const t = make<HurtTrigger>(name, source, old::kHurtTriggerTable, old::kHurtTriggerListenerTable);
    t->victims = {0, {{}, 0, 0x80000000}};
    return t;
}
HurtTrigger* HurtTrigger::destroy(HurtTrigger* t, uint32_t with_memory) {
    set_tables(t, old::kHurtTriggerTable, old::kHurtTriggerListenerTable);
    t->is_ending = 1;
    t->victims.list.release();
    return finish(t, with_memory);
}
void HurtTrigger::enters(HurtTrigger* t, void* who) { if (add_victim(t->victims, who)) hurt(t, who); }
void HurtTrigger::leaves(HurtTrigger* t, void* who) {
    for (int32_t i = 0; i < t->victims.list.count; ++i) if (t->victims.list[i].name == name_of(who)) t->victims.list.remove(i);
}
void HurtTrigger::step(HurtTrigger* t, float dt) {
    Trigger::step(t, dt);
    t->victims.age = dt + x87(t->victims.age);
    if (!t->is_enabled()) return;
    forget_absent(t, t->victims);
    repeat(t, t->victims, [&](Victim& v, void* who) {
        for (int32_t i = 0; i < t->leaving.count; ++i) if (t->leaving[i].who.value == guest::to_guest(who)) return;
        v.since = t->victims.age;
        hurt(t, who);
    });
}
void HurtTrigger::hurt(HurtTrigger* t, void* who) {
    void* const hero = as_hero(who);
    AIEntity* const enemy = as_enemy(who);
    void* const target = cast<void>(who, old::kDamageableType);
    const addr from = properties(t);
    const auto value = [&](uint32_t at) { return zge::number_property(from, Floats, at); };
    const float amount = value(hero ? 0x28 : 0x2c);
    if (!(amount > 0)) return;
    port::Temporary<Damage> damage;
    damage->amount = amount;
    damage->type = zge::flag_property(from, Bytes, 0x24);
    damage->from = {guest::to_guest(who)};
    damage->numbers_04[0] = std::bit_cast<uint32_t>(value(0x20));
    damage->numbers_04[1] = std::bit_cast<uint32_t>(value(0x30));
    const float force = value(0x34);
    Local<Push> push;
    clear_push(&*push);
    port::Temporary<Impact> impact;
    construct_impact(&*impact);
    impact->breaks_blocks = 1;
    damage->impact = to_ptr(&*impact);
    if (!near_zero(float(force - x87(1))) && (hero || enemy)) { // pushes him on in the direction he moves
        const Vec& v = hero ? old::character_velocity(hero) : *enemy->call<const Vec*>(26);
        push->force.x = force * x87(v.x), push->force.y = force * x87(v.y), push->force.z = force * x87(v.z);
        const Vec& p = *port::virtual_call<const Vec*>(who, 13);
        push->place.x = p.x, push->place.y = p.y, push->place.z = p.z;
        damage->push = guest::to_guest(&*push);
    }
    const int was_hurt = port::virtual_call<int>(target, 0, &*damage, 0);
    const uint32_t effect = zge::whole_property(from, Numbers, 0x3c);
    if (effect && !t->is_ending && was_hurt) show_on(t, effect, who);
}
Impact* construct_impact(Impact* i) {
    std::memset(static_cast<void*>(i), 0, sizeof *i);
    i->always_1 = 1;
    return i;
}

// ---- teleporting
int Trigger::is_seen_hero(Trigger* t, void* who) { return t->sees_heroes && as_hero(who); }
void Trigger::reset(Trigger* t) {
    constexpr uint32_t kEnabled = 0x60;                    // property
    t->call<void>(Enable, 0u);
    switch_to(t, 0);
    t->was_switched = 1;
    t->inside.count = 0;
    t->entering.count = 0;
    t->leaving.count = 0;
    t->call<void>(Enable, uint32_t(uint8_t(zge::has_property(properties(t), Bytes, kEnabled))));
}
void HurtTrigger::reset(HurtTrigger* t) {
    Trigger::reset(t);
    t->victims.list.count = 0;
}
void TeleportTrigger::reset(TeleportTrigger* t) {
    Trigger::reset(t);
    t->victims.list.count = 0;
}
TeleportTrigger* TeleportTrigger::construct(TeleportTrigger* t, const char* name, const void* source) {
    constexpr uint32_t kPlaceType = 0x1ca9ce4;
    Trigger::construct(t, name, source);
    set_tables(t, old::kTeleportTriggerTable, old::kTeleportTriggerListenerTable);
    t->victims = {0, {{}, 0, 0x80000000}};
    const addr from = properties(t);
    for (int i = 0; i < kPlaces; ++i) {
        const uint32_t place = zge::whole_property(from, Numbers, old::teleport_places(i));
        t->places[i] = {place ? guest::to_guest(zge::place_of_name(kPlaceType, place)) : 0};
    }
    return t;
}
TeleportTrigger* TeleportTrigger::create(const char* name, const void* source) {
    return construct(guest::ptr<TeleportTrigger>(old::allocate(sizeof(TeleportTrigger))), name, source);
}
TeleportTrigger* TeleportTrigger::destroy(TeleportTrigger* t, uint32_t with_memory) {
    set_tables(t, old::kTeleportTriggerTable, old::kTeleportTriggerListenerTable);
    t->is_ending = 1;
    t->victims.list.release();
    return finish(t, with_memory);
}
void TeleportTrigger::enters(TeleportTrigger* t, void* who) { if (add_victim(t->victims, who)) teleport(t, who); }
void TeleportTrigger::step(TeleportTrigger* t, float dt) {
    Trigger::step(t, dt);
    t->victims.age = dt + x87(t->victims.age);
    if (!t->is_enabled()) return;
    forget_absent(t, t->victims);
    repeat(t, t->victims, [&](Victim& v, void* who) {
        v.since = t->victims.age;
        teleport(t, who);
    });
}
void TeleportTrigger::show(TeleportTrigger* t, void* who) { show_if_enabled(t, 0x3c, who); }
Vec* TeleportTrigger::free_place(TeleportTrigger* t, uint32_t for_enemy) {
    struct Box { Vec low, high; };
    for (const Ptr<Vec>& place : t->places) {
        if (!place) continue;
        const Vec& at = *place;
        Local<Box> box;
        *box = {{-1 + at.x, -4 + at.y, -1 + at.z, 0}, {1 + at.x, 0 + at.y, 1 + at.z, 0}};
        if (room_in_physics(&*box, for_enemy ? 5 : 4, 0, nullptr, nullptr)) return place.get();
    }
    return nullptr;
}
void TeleportTrigger::teleport(TeleportTrigger* t, void* who) {
    enum : uint32_t { MovesHeroes = 0x66, MovesEnemies };
    const addr from = properties(t);
    if (is_seen_enemy(t, who)) {
        if (!zge::has_property(from, Bits, MovesEnemies)) return;
        Vec* const place = free_place(t, 1);
        if (!place) return;
        AIEntity* const enemy = as_enemy(who);
        enemy->call<void>(99, place);
        enemy->call<int>(2, place);
        enemy->call<int>(4, place + 1);
        show(t, who);
    } else if (is_seen_hero(t, who)) {
        if (!zge::has_property(from, Bits, MovesHeroes)) return;
        Vec* const place = free_place(t, 0);
        if (!place) return;
        void* const hero = as_hero(who);
        port::virtual_call<void>(hero, 23, place);
        port::virtual_call<void>(hero, 24, place + 1);
        show(t, who);
    }
}

// ---- the others
LevelTrigger* LevelTrigger::create(const char* name, const void* source) {
    LevelTrigger* const t = make<LevelTrigger>(name, source, old::kLevelTriggerTable, old::kLevelTriggerListenerTable);
    t->is_reached = 0;
    t->last_effect = 0;
    return t;
}
LevelTrigger* LevelTrigger::destroy(LevelTrigger* t, uint32_t with_memory) {
    set_tables(t, old::kLevelTriggerTable, old::kLevelTriggerListenerTable);
    return finish(t, with_memory);
}
void LevelTrigger::step(LevelTrigger* t, float dt) {
    Trigger::step(t, dt);
    if (t->is_reached) old::go_to_level(own_number(t, 0x20));
    if (!t->last_effect || !is_finished(t->last_effect)) return;
    end(t->last_effect);
    t->is_reached = 1;
}
NotifyTrigger* NotifyTrigger::create(const char* name, const void* source) {
    NotifyTrigger* const t = make<NotifyTrigger>(name, source, old::kNotifyTriggerTable, old::kNotifyTriggerListenerTable);
    t->receiver = 0;
    return t;
}
NotifyTrigger* NotifyTrigger::destroy(NotifyTrigger* t, uint32_t with_memory) {
    set_tables(t, old::kNotifyTriggerTable, old::kNotifyTriggerListenerTable);
    return finish(t, with_memory);
}
DeathTrigger* DeathTrigger::create(const char* name, const void* source) { return make<DeathTrigger>(name, source, old::kDeathTriggerTable, old::kDeathTriggerListenerTable); }
DeathTrigger* DeathTrigger::destroy(DeathTrigger* t, uint32_t with_memory) {
    set_tables(t, old::kDeathTriggerTable, old::kDeathTriggerListenerTable);
    t->is_ending = 1;
    return finish(t, with_memory);
}
EdgeTrigger* EdgeTrigger::create(const char* name, const void* source) { return make<EdgeTrigger>(name, source, old::kEdgeTriggerTable, old::kEdgeTriggerListenerTable); }
EdgeTrigger* EdgeTrigger::destroy(EdgeTrigger* t, uint32_t with_memory) {
    set_tables(t, old::kEdgeTriggerTable, old::kEdgeTriggerListenerTable);
    return finish(t, with_memory);
}
void EdgeTrigger::enters(EdgeTrigger* t, void* who) {
    void* const iceman = cast<void>(who, old::kIcemanType);
    if (!iceman) return;
    Local<Matrix> axes;
    t->call<int>(Axes, &*axes);
    port::virtual_call<void>(iceman, 97, &*axes);
}

// ---- what happens when somebody comes
void LevelTrigger::enters(LevelTrigger* t, void*) {
    constexpr uint32_t kSpawnPoint = 0x5846be, kEnd = 0x4ace4; // type and name of the place
    if (const zge::ScenePoint* const at = zge::find_place(kSpawnPoint, kEnd, 0)) {
        old::put_hero(old::player_character(0), &at->place);
        old::turn_hero_to(old::player_character(0), &at->turn);
    }
    const addr definition = old::find_effect(own_number(t, 0x24));
    if (!definition) {
        t->is_reached = 1;
        t->call<void>(Enable, 0u);
        return;
    }
    const addr memory = old::effect_memory(0xb0);
    t->last_effect = memory ? old::construct_effect(memory, definition, 1) : 0;
    guest::ref<uint32_t>(t->last_effect + 0x3c) = 1;
    port::virtual_call<void>(guest::ptr(t->last_effect), 3, 0);
    t->call<void>(Enable, 0u);
}
void* NotifyTrigger::receiver_of(NotifyTrigger* t) {
    if (!t->receiver) {
        constexpr uint32_t kTheHero = 0x665cf62;
        const addr objects = old::named_objects();
        const uint32_t name = own_number(t, 0x20);
        t->receiver = name == kTheHero ? guest::to_guest(old::player_character(0)) : old::find_named(objects, name);
    }
    return guest::ptr(t->receiver);
}
namespace {
// The properties say what to send when somebody comes or goes, and with what: a number, or the one who does.
void notify(NotifyTrigger* t, void* who, uint32_t message_at, uint32_t data_at) {
    constexpr uint32_t kTheOneWho = 0x4a38e99;
    const uint32_t message = own_number(t, message_at);
    if (message == zge::name_hash(0, "None")) return;
    uint32_t data = own_number(t, data_at);
    if (data == kTheOneWho) data = guest::to_guest(who);
    port::virtual_call<void>(NotifyTrigger::receiver_of(t), Trigger::Message, message, data);
}
}
void NotifyTrigger::enters(NotifyTrigger* t, void* who) { notify(t, who, 0x24, 0x28); }
void NotifyTrigger::leaves(NotifyTrigger* t, void* who) { notify(t, who, 0x2c, 0x30); }
void DeathTrigger::enters(DeathTrigger* t, void* who) {
    enum : uint32_t { Falls = 0x66, KillsEnemies };        // properties
    enum : uint8_t { Lost = 1, Dies, ComesBack };          // byte 0x20
    const addr from = properties(t);
    if (is_seen_enemy(t, who)) {
        if (zge::has_property(from, Bytes, KillsEnemies)) port::virtual_call<void>(cast<AIEntity>(who, old::kAIEntityType), 34, 0);
        return;
    }
    if (!is_seen_hero(t, who)) return;
    const uint8_t mode = zge::flag_property(from, Bytes, 0x20);
    const uint32_t kind = number(t, 0x24);
    const bool falls = zge::has_property(from, Bytes, Falls);
    void* const hero = as_hero(who);
    if (falls) port::virtual_call<void>(hero, 52, 0);
    switch (mode) {
    case Lost: ObjectiveManager::fail(static_cast<ObjectiveManager*>(old::objective_manager())); break;
    case Dies:
        old::send_to_all(old::named_objects(), zge::name_hash(0, "MissionReset"), nullptr);
        [[fallthrough]];
    case ComesBack: old::respawn_hero_at(hero, kind, 0); break;
    default: break;
    }
}
} // namespace xmn::world
