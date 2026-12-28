// What the player collects: technology of the Sentinels and files about Weapon X.
#include "world/aiming.h"
#include "zge/physics_world.h"
#include "world/level_things.h"
#include "world/original.h"
#include "zge/shape_phantom.h"
#include "zge/entity.h"
#include "zge/original.h"
#include "zge/text.h"

namespace xmn::world {
using zge::name_hash;
namespace {
namespace old = original;
addr properties(Pickup* p) {
    const addr own = p->call<addr>(12);
    return own ? own : p->call<addr>(11);
}
// The level can name an effect of its own.
uint32_t effect_name(Pickup* p, uint32_t at, const char* technology, const char* dossier) {
    if (const uint32_t own = zge::whole_property(properties(p), 4, at)) return own;
    return p->kind == Pickup::SentinelTech ? name_hash(0, technology) : p->kind == Pickup::WeaponXDossier ? name_hash(0, dossier) : 0;
}
uint32_t bit_of(const Pickup* p) { return 1u << (p->number & 31); }
bool is_taken(const Pickup* p) { return old::saved_game().pickups & bit_of(p); }
bool is_there(const Pickup* p) { return p->phantom && old::is_in_world(p->phantom); }
void show(Pickup* p, uint32_t name) {
    const addr definition = name ? old::find_effect(name) : 0;
    if (!definition) return;
    const addr memory = old::ending_effect_memory(0xc0);
    const addr effect = memory ? old::construct_ending_effect(memory, definition, 1) : 0;
    if (p->effect) port::virtual_call<void>(guest::ptr(effect), 19, p->effect);
    guest::ref<addr>(effect + 0x94) = p->call<addr>(6);
    guest::ref<uint32_t>(effect + 0x3c) = 0;
    port::virtual_call<void>(guest::ptr(effect), 3, 0);
}
void end(addr& effect) { if (effect) old::release_object(effect), effect = 0; }
void leave_world(Pickup* p) {
    if (!is_there(p)) return;
    old::remove_phantom(guest::to_guest(zge::physics_world()), p->phantom);
    if (!p->taken_effect) Pickup::show_disabled(p);
}
uint32_t starts_enabled(Pickup* p) { return zge::has_property(properties(p), 1, 0); }
}
Pickup* Pickup::construct(Pickup* p, const char* name, const void* source) {
    old::construct_entity(p, name, source);
    p->table = old::kPickupTable;
    p->contact_listener = old::kPickupListenerTable;
    p->number = 0;
    p->shape = p->phantom = p->effect = p->taken_effect = 0;
    p->from_checkpoint = 0;
    const addr from = properties(p);
    p->kind = zge::flag_property(from, 2, 1);
    p->number = zge::flag_property(from, 2, 2);
    create_body(p);
    start_effect(p);
    if (p->number && is_taken(p)) {
        p->wanted = 0;
        leave_world(p);
    } else enable(p, zge::has_property(from, 1, 0), 1);
    return p;
}
Pickup* Pickup::create(const char* name, const void* source) { return construct(guest::ptr<Pickup>(old::allocate(sizeof(Pickup))), name, source); }
void Pickup::destruct(Pickup* p) {
    p->table = old::kPickupTable;
    p->contact_listener = old::kPickupListenerTable;
    p->wanted = 0;
    leave_world(p);
    end(p->taken_effect);
    end(p->effect);
    if (p->phantom) {
        old::remove_phantom_listener(p->phantom, &p->contact_listener);
        old::remove_user(p->phantom);
        p->phantom = 0;
    }
    if (p->shape) port::virtual_call<void>(guest::ptr(p->shape), 0, 1), p->shape = 0;
    p->contact_listener = old::kNoTriggerListenerTable;
    p->table = old::kGameEntityTable;
    old::destruct_entity(p);
}
Pickup* Pickup::destroy(Pickup* p, uint32_t with_memory) {
    destruct(p);
    if (with_memory & 1) zge::operator_delete(p);
    return p;
}
void Pickup::create_body(Pickup* p) {
    struct Box { Vec low, high; };
    const addr object = guest::to_guest(reinterpret_cast<zge::Entity*>(p)->object());
    const addr owner = old::owner_of_bodies(object);
    old::update_body_owner(owner, 0, 0);
    const addr body = guest::ref<addr>(owner + 0xa0);
    const auto* const place = static_cast<const Matrix*>(old::transform_of_body(body));
    Local<Box> box;
    port::virtual_call<void>(guest::ptr(old::shape_of(body)), 3, place, 0.0f, &*box);
    Local<Vec> half;
    for (uint32_t i = 0; i < 4; ++i) (*half)[i] = 0.5f * (box->high[i] - box->low[i]);
    p->shape = old::construct_box(old::allocate_counted(0x20, 0x24), &*half, old::skin_of_boxes());
    Local<Matrix> at;
    at->right.x = at->up.y = at->forward.z = 1;
    at->position = place->position;
    p->phantom = guest::to_guest(guest::ptr<zge::EntityShapePhantom>(old::allocate_counted(zge::EntityShapePhantom::kBytes, zge::original::kPhantoms))
        ->create(reinterpret_cast<zge::Entity*>(p), guest::ptr<zge::Shape>(p->shape), reinterpret_cast<const zge::Matrix*>(&*at), old::collision_filter(body)));
    old::add_phantom_listener(p->phantom, &p->contact_listener);
    zge::destroy_body_of(guest::ptr<zge::GraphicObject>(object));
    old::show_instance(object, 0, 1);
}
void Pickup::end_effect(Pickup* p) { end(p->effect); }
void Pickup::end_taken_effect(Pickup* p) { end(p->taken_effect); }
void Pickup::start_effect(Pickup* p) {
    const uint32_t name = effect_name(p, 4, "Pickup_SentinelTech_Create", "Pickup_WeaponXDossier_Create");
    if (!name) return end(p->effect);
    const addr definition = old::find_effect(name);
    if (!definition) return;
    if (p->effect) old::release_object(p->effect);
    const addr memory = old::effect_memory(0xb0);
    p->effect = memory ? old::construct_effect(memory, definition, 1) : 0;
    guest::ref<uint32_t>(p->effect + 0x3c) = 1;
    guest::ref<addr>(p->effect + 0x94) = p->call<addr>(6);
    port::virtual_call<void>(guest::ptr(p->effect), 3, 0);
}
void Pickup::show_enabled(Pickup* p) { show(p, effect_name(p, 0xc, "Pickup_SentinelTech_Enable", "Pickup_WeaponXDossier_Enable")); }
void Pickup::show_disabled(Pickup* p) { show(p, effect_name(p, 0x10, "Pickup_SentinelTech_Disable", "Pickup_WeaponXDossier_Disable")); }
void Pickup::enable(Pickup* p, uint32_t on, uint32_t at_once) {
    if (on && is_taken(p)) return;
    p->wanted = on;
    if (!at_once || !p->phantom) return;
    if (!on) return leave_world(p);
    if (is_there(p)) return;
    old::add_phantom(guest::to_guest(zge::physics_world()), p->phantom);
    show_enabled(p);
}
void Pickup::take(Pickup* p) {
    auto& saved = old::saved_game();
    if (p->number) {
        if (is_taken(p)) return;
        saved.pickups |= bit_of(p);
    }
    if (p->kind == SentinelTech) old::show_count_of_pickups(old::pickup_display(), 0, ++saved.technology);
    else if (p->kind == WeaponXDossier) old::show_count_of_pickups(old::pickup_display(), 1, ++saved.dossiers);
    const uint32_t name = effect_name(p, 8, "Pickup_SentinelTech_Attained", "Pickup_WeaponXDossier_Attained");
    if (!name) return;
    const addr definition = old::find_effect(name), memory = old::ending_effect_memory(0xc0);
    p->taken_effect = memory ? old::construct_ending_effect(memory, definition, 1) : 0;
    if (p->effect) port::virtual_call<void>(guest::ptr(p->taken_effect), 19, p->effect);
    guest::ref<uint32_t>(p->taken_effect + 0x3c) = 1;
    guest::ref<addr>(p->taken_effect + 0x94) = p->call<addr>(6);
    port::virtual_call<void>(guest::ptr(p->taken_effect), 3, 0);
}
// After a restart: what was not saved lies there again.
void Pickup::restore(Pickup* p) {
    if (!p->number) return;
    auto& saved = old::saved_game();
    if (!is_taken(p)) return;
    const uint32_t kept = p->from_checkpoint ? old::checkpoint().pickups : old::pickups_of_slot(old::current_slot());
    if (kept & bit_of(p)) return;
    saved.pickups &= ~bit_of(p);
    if (p->kind == SentinelTech) --saved.technology;
    else if (p->kind == WeaponXDossier) --saved.dossiers;
    end(p->taken_effect);
    end(p->effect);
    start_effect(p);
    enable(p, starts_enabled(p), 1);
}
int Pickup::message(Pickup* p, uint32_t name, void* data) {
    constexpr uint32_t kStep = 0, kEnd = 2, kForgetCheckpoint = 0x1696605, kCheckpoint = 0x42a17b4, kHeroDied = 0x7282044;
    switch (name) {
    case kStep: p->call<void>(18, *static_cast<const float*>(data)); return 1;
    case kEnd:
        p->wanted = 0;
        leave_world(p);
        end_taken_effect(p);
        end_effect(p);
        return 0;
    case kForgetCheckpoint:
        p->from_checkpoint = 0;
        old::clear_checkpoint();
        restore(p);
        return 1;
    case kCheckpoint:
        p->from_checkpoint = 1;
        old::save_checkpoint();
        return 1;
    case kHeroDied: restore(p); return 0;
    case name_hash(0, "Enable"):
        if (!is_taken(p)) p->wanted = 1;
        return 1;
    case name_hash(0, "Disable"): p->wanted = 0; return 1;
    case name_hash(0, "Pickup"):
        if (is_there(p) && p->wanted) p->wanted = 0, take(p);
        return 1;
    default: return 0;
    }
}
void Pickup::step(Pickup* p, float) {
    if (p->wanted != uint32_t(is_there(p))) enable(p, p->wanted, 1);
    if (p->taken_effect && port::virtual_call<bool>(guest::ptr(p->taken_effect), 18)) end(p->taken_effect);
}
void Pickup::touched(addr listener, const original::PhantomTouches* news) {
    void* const who = entity_of_place(news->shape_place);
    if (!who || !old::cast<void>(who, old::kCharacterType)) return;
    Pickup* const p = guest::ptr<Pickup>(listener - offsetof(Pickup, contact_listener));
    p->wanted = 0;
    take(p);
}
namespace {
void tell_pickups(uint32_t message) { if (const addr all = old::named_objects()) old::send_to_class(all, name_hash(0, "Pickup"), message, nullptr); }
}
void collect_checkpoint_pickups() { tell_pickups(0x42a17b4); }
void forget_checkpoint_pickups() { tell_pickups(0x1696605); }
} // namespace xmn::world
