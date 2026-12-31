#include "world/weapons_melee.h"
#include "world/entity.h"

namespace xmn::world {
namespace {
struct Slots {
    AIEntity* entity;
    // Read again for every element, as the functions called may remove one.
    template <class F> void each(F f) const { for (int32_t i = 0; i < entity->weapon_count; ++i) f(entity->weapons.get()[i].get()); }
};
template <class R, class... A> R call(addr object, uint32_t slot, A... a) { return port::virtual_call<R>(guest::ptr(object), slot, a...); }
void set_melee(const WeaponSlot* w, uint8_t on, float time) {
    if (w->kind == kMelee) original::set_melee(w->component, on, time);
    else if (w->kind == kPhantomMelee) original::set_phantom_melee(w->component, on, time);
    else if (w->kind == kRaycastMelee) call<void>(w->component, 11, on, time);
}
}
WeaponSlot* gun_named(AIEntity* entity, uint32_t name) {
    for (int32_t i = 0; i < entity->weapon_count; ++i)
        if (WeaponSlot* const w = entity->weapons.get()[i].get(); w->kind == kRanged && (!name || w->name == name)) return w;
    return nullptr;
}
WeaponSlot* gun_with(AIEntity* entity, uint32_t projectile) {
    for (int32_t i = 0; i < entity->weapon_count; ++i)
        if (WeaponSlot* const w = entity->weapons.get()[i].get(); w->kind == kRanged && w->definition->data->projectile == projectile) return w;
    return nullptr;
}
addr weapon_component(AIEntity* entity, uint32_t name) {
    const WeaponSlot* const w = entity->call<WeaponSlot*>(58, name);
    return w ? w->component : 0;
}
int limb_of_mark(AIEntity*, uint8_t mark, uint32_t* bone, uint8_t* on) {
    static constexpr uint32_t kBones[] = {zge::name_hash(0, "Hand_R"), zge::name_hash(0, "Hand_L"), zge::name_hash(0, "Foot_R"),
        zge::name_hash(0, "Foot_L"), zge::name_hash(0, "HEAD"), zge::name_hash(0, "Butt")};
    if (mark >= std::size(kBones) * 2) return 0;
    *bone = kBones[mark / 2];
    *on = !(mark & 1);
    return 1;
}
void weapon_mark(AIEntity* entity, uint8_t mark, float time) {
    struct Limb { uint32_t bone; uint8_t on; };
    port::Temporary<Limb> limb;
    if (!entity->call<int>(47, mark, &limb->bone, &limb->on)) return;
    Slots{entity}.each([&](const WeaponSlot* w) { if (w->bone == limb->bone) set_melee(w, limb->on, time); });
}
void stop_attacks(AIEntity* entity, uint32_t bone) {
    Slots{entity}.each([&](const WeaponSlot* w) {
        if (bone && w->bone != bone) return;
        if (w->kind != kRanged) return set_melee(w, 0, entity->animation_time);
        call<void>(w->component, 15);
        guest::ref<uint32_t>(w->component + 0xb4) = 1;
    });
}
void show_weapons(AIEntity* entity, uint8_t on, uint32_t place) {
    Slots{entity}.each([&](const WeaponSlot* w) {
        if (!w->is(place)) return;
        if (w->kind == kMelee) xmn::world::show_melee_figure(guest::ptr<world::MeleeWeapon>(w->component), on);
        else if (w->kind == kRanged) set_gun_hidden(guest::ptr<ProjectileWeapon>(w->component), on);
    });
}
void light_guns(AIEntity* entity, uint8_t on, uint32_t place) {
    Slots{entity}.each([&](const WeaponSlot* w) { if (w->kind == kRanged && w->is(place)) call<void>(w->component, 8, uint32_t(on)); });
}
void change_weapon_effects(AIEntity* entity, uint8_t shown) {
    Slots{entity}.each([&](const WeaponSlot* w) {
        if (!w->effect) return;
        const WeaponData* const data = w->definition->data.get();
        const addr effect = original::find_transition(shown ? data->shown_effect : data->hidden_effect);
        if (!effect) return;
        const addr player = original::construct_transition(guest::to_guest(take(original::transition_pool())), effect, 1);
        call<void>(player, 19, w->effect);
        guest::ref<uint32_t>(player + 0x3c) = 0;
        call<void>(player, 3, 0);
    });
}
void light_weapon(AIEntity*, uint32_t on, WeaponSlot* w) { if (w->lights[1]) original::turn_effect(w->lights[1], on); }
void light_weapons(AIEntity* entity, uint32_t on, uint32_t place) {
    Slots{entity}.each([&](WeaponSlot* w) { if (w->is(place)) entity->call<void>(70, on, w); });
}
void light_weapons_named(AIEntity* entity, uint32_t on, uint32_t name) {
    Slots{entity}.each([&](WeaponSlot* w) { if (!name || w->name == name) entity->call<void>(70, on, w); });
}
void remove_weapon(AIEntity* entity, int32_t index) {
    WeaponSlot* const w = entity->weapons.get()[index].get();
    for (const addr light : w->lights) if (light) original::end_effect(light);
    const auto forget = [&](addr component) { entity->components->remove(guest::ptr<Component>(component)); };
    if (w->figure) {
        call<void>(w->figure, 1);
        forget(w->figure);
        if (w->figure) call<void>(w->figure, 10, 1);
    }
    if (w->effect && !(entity->flags_508 & AIEntity::Unknown508_4)) original::delete_effect(w->effect);
    if (w->kind == kRanged || w->kind == kMelee || w->kind == kPhantomMelee || w->kind == kRaycastMelee) {
        call<void>(w->component, 1);
        forget(w->component);
        if (!w->component) {}
        else if (w->kind == kRanged) call<void>(w->component, 11, 1);
        else if (w->kind == kRaycastMelee) call<void>(w->component, 10, 1);
        else call<void>(w->component + 0x1c, 2, 1);
    }
    entity->weapons.get()[index] = entity->weapons.get()[--entity->weapon_count];
    for (int i = 3; i >= 0; --i) original::drop_effect(&w->lights[i]);
    zge::operator_delete(w);
}
} // namespace xmn::world
