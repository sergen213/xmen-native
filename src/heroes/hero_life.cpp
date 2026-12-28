// How the heroes are made and how they end.
#include "zge/animation_player.h"
#include "heroes/hero_parts.h"
#include "heroes/original.h"
#include "heroes/targets.h"
#include "zge/cloth.h"
#include "zge/entity.h"
#include "zge/scene.h"
#include "zge/memory.h"
#include <algorithm>

namespace xmn::heroes {
namespace {
using port::addr;
using namespace original;
constexpr uint32_t kOwnsNothing = 0x80000000;      // room of an empty array of the physics
constexpr Matrix kStraight{{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};
template <class T = uint32_t> T& at(const void* object, uint32_t offset) { return guest::ref<T>(guest::to_guest(object) + offset); }
void clear(const void* object, std::initializer_list<uint32_t> offsets) {
    for (const uint32_t o : offsets) at(object, o) = 0;
}
// Every part of a hero that has virtual functions has a table of its own.
constexpr uint32_t kParts[] = {0, 0x28, 0x2c, 0x30, 0x40, 0x44, 0x48, 0x4c, 0x78, 0xda0, 0xda4};
template <size_t N> void become(Hero* h, const addr (&tables)[N]) {
    static_assert(N <= std::size(kParts));
    for (size_t i = 0; i < N; ++i) at(h, kParts[i]) = tables[i];
}
void free_array(const void* object, uint32_t offset, uint32_t bytes) { original::free_array(at<PhysicsArray<uint8_t>>(object, offset), bytes); }
PhysicsObject* physics_object(uint32_t bytes, uint32_t kind) {
    auto* const o = static_cast<PhysicsObject*>(allocate_physics(bytes, kind));
    o->size = uint16_t(bytes);
    return o;
}
PhysicsObject* sphere(float radius) { return make_sphere(physics_object(0x10, 0x24), radius); }
PhysicsObject* shape_phantom(PhysicsObject* shape, const Matrix* frame, uint32_t filter) { return make_shape_phantom(physics_object(0x130, 0x2e), shape, frame, filter); }
uint32_t own_filter(Hero* h) { return at(h, 0xd60) << 16 | 4; }
void enter_world(PhysicsObject* phantom) { add_phantom(physics(), guest::ptr<uint8_t>(guest::to_guest(phantom))); }
void leave_world(addr phantom) { remove_phantom(physics(), guest::ptr<uint8_t>(phantom)); }
void release_at(const void* object, uint32_t offset) {
    guest::ptr<PhysicsObject>(at(object, offset))->release();
    at(object, offset) = 0;
}
// Destroys what stands there and forgets it.
void end_part(const void* object, uint32_t offset, uint32_t slot) {
    if (const addr part = at(object, offset)) port::virtual_call<void>(guest::ptr<void>(part), slot, 1u);
    at(object, offset) = 0;
}
// The frame of a hero for the physics, without padding.
void read_frame(Hero* h, Matrix* to) {
    const Vector* const place = h->position();
    *to = kStraight;
    h->read_orientation(to);
    if (place) to->row[3] = *place;
    for (Vector& row : to->row) row.w = 0;
}

struct WoundNames { uint32_t cut, uncut; };
constexpr WoundNames kWoundNames[Wolverine::kWounds] = {
    {"chestcut1"_id, "chestuncut1"_id}, {"chestcut2"_id, "chestuncut2"_id}, {"chestcut3"_id, "chestuncut3"_id}, {"rlegcut"_id, "rleguncut"_id},
    {"llegcut"_id, "lleguncut"_id},     {"rarmcut1"_id, "rarmuncut1"_id},   {"larmcut1"_id, "larmuncut1"_id},   {"larmcut2"_id, "larmuncut2"_id},
    {"backcut1"_id, "backuncut1"_id},   {"backcut2"_id, "backuncut2"_id},   {"backcut3"_id, "backuncut3"_id}};
}

// ---- all heroes ------------------------------------------------------------------------------------------------------------------
uint32_t index_of_hero(Hero* h) { return index_of(h->who); }
Hero* construct(Hero* h, Who who, Player* player, uint32_t name) {
    construct_entity(h);
    clear(h, {0x34, 0x38});
    at(h, 0x3c) = kOwnsNothing;
    join_targets(&at<Targetable>(h, 0x44));
    make_sound_set(&at<SoundSet>(h, 0x48), name, kObjText);
    const addr steps = guest::to_guest(h) + 0x80;
    for (const uint32_t i : {0u, 8u, 0x14u, 0x1cu, 0x24u}) {
        make_slot(steps + i);
        if (i == 8) guest::ref<uint8_t>(steps + 0x10) &= ~1;
    }
    at<uint8_t>(h, 0x7c) = 1;
    const port::Temporary<addr> listener;
    *listener = guest::to_guest(h) + 0x78;
    add_listener(listeners(), &*listener);
    become(h, kHeroTables);
    clear(h, {0xac, 0xb0});
    at(h, 0xb4) = kOwnsNothing;
    at(h, 0xbc) = find_statistic(kTotalPoints);
    h->who = who;
    h->player = keep(player);
    h->mover = {};
    h->commands = {};
    h->health_now = 0;
    make_damage_filter(guest::to_guest(h) + 0xdc, &h->health);
    h->blow_state = {};
    h->blow_damage = 0;
    h->blow_is_heavy = 0;
    clear(h, {0x4fc, 0x508, 0x514, 0x51c, 0x520, 0x524, 0x528, 0x52c, 0x530});
    h->reach = 99999.8984f;                        // everywhere
    clear(h, {0xcd4, 0xcf0, 0xcf4, 0xcf8, 0xcfc, 0xd00, 0xd04, 0xd68, 0xd6c, 0xd70, 0xd74});
    at(h, 0xd08) = kOwnsNothing;
    make_slot(guest::to_guest(h) + 0xd78);
    h->used = 0;
    h->passes_phantoms = 0;
    h->start_place = "PlayerOne"_id;
    h->allowed = ~0u;
    return h;
}
void destroy(Hero* h) {
    become(h, kHeroTables);
    end_cloth(h);
    HeroFiles& files = (*all_hero_files)[uint32_t(h->who)];
    if (files.used-- <= 1) {
        unload_file(files.loaded);
        files.loaded = 0;
    }
    if (Commands* const c = h->commands.get()) port::virtual_call<void>(c, 41, 1u);
    h->commands = {};
    if (Mover* const m = h->mover.get()) {
        destroy_mover(m);
        zge::operator_delete(m);
    }
    h->mover = {};
    zge::operator_delete(guest::ptr<void>(h->root_motion));
    remove_from_scene(scene_objects(), h);
    if (uint32_t* const strike = h->blow_state.get()) port::virtual_call<void>(strike, 0, 1u);
    free_block(h->bone_pairs);
    if (uint8_t* const t = h->transitions.get()) port::virtual_call<void>(t, 0, 1u);
    uint32_t* const shadow = make_shadow(0);
    shadow[1] = shadow[2] = 0;
    if (h->cloth) destroy_array(guest::to_guest(h->cloth.get()));
    destroy_slot(guest::to_guest(h) + 0xd78);
    free_array(h, 0xd00, 4);
    destroy_damage_filter(guest::to_guest(h) + 0xdc);
    free_array(h, 0xac, 4);
    at(h, 0x78) = kListenerTable;
    const port::Temporary<addr> listener;
    *listener = guest::to_guest(h) + 0x78;
    remove_listener(listeners(), &*listener);
    const addr steps = guest::to_guest(h) + 0x80;
    for (const uint32_t i : {0x14u, 0x1cu, 0x24u}) stop_sound(steps + i);
    for (const uint32_t i : {0x24u, 0x1cu, 0x14u, 8u, 0u}) destroy_slot(steps + i);
    at(h, 0x4c) = kSoundGroupTable;
    for (const uint32_t i : {0x24u, 0x1cu, 0x14u, 0xcu, 4u}) forget_voice(&at<Voice>(h, 0x4c + i));
    at(h, 0x48) = kSoundReaderTable;
    at(h, 0x44) = kTargetableTable;
    leave_targets(&at<Targetable>(h, 0x44));
    at(h, 0x40) = kContactListenerTable;
    at(h, 0x30) = kLimbListTable;
    free_array(h, 0x34, 4);
    at(h, 0x2c) = kOverlapListenerTable;
    h->table = kEntityTable;
    destroy_entity(h);
}
// The capsule in which a hero moves; `offset` is that of its middle, and always 0.
static void make_capsule_of(Hero* h, float from, float to, float radius, addr listener, addr* phantom, addr* shape, Vector* offset, float* made_radius) {
    *phantom = 0;
    const StackObject<Vector> top, bottom;
    top->y = from;
    bottom->y = to;
    PhysicsObject* const capsule = make_capsule_shape(physics_object(0x30, 0x24), top.get(), bottom.get(), radius);
    *shape = guest::to_guest(capsule);
    const StackMatrix frame;
    *frame.get() = kStraight;
    frame.get()->row[3].w = 0;
    auto* const room = physics_object(0x140, 0x2e);
    PhysicsObject* const made = make_hero_phantom(room, h, capsule, frame.get(), own_filter(h));
    if (listener) listen_to_overlaps(guest::ptr<uint8_t>(guest::to_guest(made)), listener);
    *phantom = guest::to_guest(made);
    *offset = {};
    *made_radius = radius;
}
void make_shape(Hero* h, addr* phantom, addr* shape, Vector* offset, float* radius) { make_capsule_of(h, -0.6f, -1.2f, 0.5f, 0, phantom, shape, offset, radius); }
void make_shape_of_nightcrawler(Hero* h, addr* phantom, addr* shape, Vector* offset, float* radius) {
    make_capsule_of(h, -0.4f, -1, 0.35f, kLedgeListener, phantom, shape, offset, radius);
}

// ---- Wolverine -----------------------------------------------------------------------------------------------------------------------
// The original only ever sets and clears single bits of a hero's flags_504 and never the whole word; they start at 0 here.
static void clear_flags_504(void* hero) { guest::ref<uint32_t>(guest::to_guest(hero) + 0x504) = 0; }
Wolverine* construct_wolverine(Wolverine* w, Player* player) {
    clear_flags_504(w);
    construct(w, Who::Wolverine, player, kWolverineText);
    make_wolverine_sounds(guest::to_guest(w) + 0xda4, kWolverineText, kDestructibleText);
    make_wolverine_playing(guest::to_guest(w) + 0xe78);
    become(w, kWolverineTables);
    return w;
}
void destroy_wolverine(Wolverine* w) {
    become(w, kWolverineTables);
    w->release_hit_spheres();
    if (const addr times = at(w, 0x1088)) port::virtual_call<void>(guest::ptr<void>(times), 0, 1u);
    for (const auto& wound : w->wounds) zge::operator_delete(wound.get());
    destroy_wolverine_playing(guest::to_guest(w) + 0xe78);
    destroy_wolverine_sounds(guest::to_guest(w) + 0xda4);
    at(w, 0xda0) = kSoundReaderTable;
    destroy(w);
}
void make_wounds(Wolverine* w) {
    for (uint32_t i = 0; i < Wolverine::kWounds; ++i) {
        const uint32_t material = find_material(kWoundNames[i].cut, 0);
        auto* const wound = static_cast<Wound*>(zge::operator_new(0x1c));
        if (wound) *wound = {keep(w), kWoundNames[i].cut, kWoundNames[i].uncut, material, 0, 0};
        w->wounds[i] = keep(wound);
    }
    for (const auto& wound : w->wounds) {
        wound->level = 0;
        wound->open = 0;
        set_opacity(wound->owner->model(), 0, wound->material);
    }
}
void make_hit_spheres(Wolverine* w) {
    for (uint32_t i = 0; i < 4; ++i) {
        const float radius = tuning_array<float>(kHitSphereRadii, i);
        w->sphere_radii[i] = radius;
        PhysicsObject* const shape = sphere(radius);
        const StackMatrix frame;
        read_frame(w, frame.get());
        at(w, 0xf70 + i * 4) = guest::to_guest(shape_phantom(shape, frame.get(), own_filter(w)));
        shape->release();
    }
}
void reset_wolverine(Wolverine* w) {
    WolverineCommands* const c = w->controls();
    at(w, 0xf40) = 0;
    w->healable = float(w->health.maximum());
    w->set_health(float(w->health.maximum()));
    show_health(0, 100, 100, 1, 0);
    port::virtual_call<void>(w, 87);
    show_health(1, 0, 0, 1, 0);
    w->next_front_wound = w->next_back_wound = 0;
    w->fury = 0;
    at(w, 0xf3c) = 0;
    w->in_fury = 0;
    show_fury(0);
    w->has_met &= ~1;
    w->bleeding = Wolverine::Healed;
    w->in_combat = 0;
    w->next_look = w->healing_rate = 0;
    w->swing_hits = 0;
    w->since_hit = 0;
    w->light_hits = 0;
    clear(w, {0xf64});
    w->strikes_now = 0;
    w->allow(Power::HealCooldown, false);
    w->blocked_hits = 0;
    w->hits_on_same = w->last_victim = 0;
    w->since_damage = 0;
    w->mood = Wolverine::Calm;
    w->update_mood(1);
    w->may_recoil = 1;
    at<uint8_t>(w, 0xea8) &= ~1;
    c->reset_listener();
}
void end_wolverine_camera(addr behaviour) {
    auto* const phantom = &guest::ref<Ptr<PhysicsObject>>(behaviour + 0x1c);
    guest::ref<uint32_t>(behaviour) = kWolverineCameraTable;
    if (is_in_world(phantom->get())) leave_world(guest::to_guest(phantom->get()));
    (*phantom)->release();
    *phantom = {};
    guest::ref<uint32_t>(behaviour) = kCameraBehaviourTable;
    destroy_camera_behaviour(behaviour);
}

// ---- Nightcrawler ---------------------------------------------------------------------------------------------------------------------
Nightcrawler* construct_nightcrawler(Nightcrawler* n, Player* player) {
    clear_flags_504(n);
    construct(n, Who::Nightcrawler, player, kNightcrawlerText);
    make_nightcrawler_sounds(guest::to_guest(n) + 0xda4, kNightcrawlerText, kNightcrawlerText);
    make_nightcrawler_playing(guest::to_guest(n) + 0xe98);
    clear(n, {0xf68, 0xf74, 0xf78, 0xf7c, 0xf80, 0xf84});
    become(n, kNightcrawlerTables);
    clear(n, {0xf88, 0xf8c});
    n->shadows = n->healing_shadows = 0;
    n->until_healing = 0;
    n->mood = -1;
    return n;
}
void destroy_nightcrawler(Nightcrawler* n) {
    become(n, kNightcrawlerTables);
    end_part(n, 0xf68, 0);
    leave_world(at(n, 0xd70));
    release_at(n, 0xd70);
    n->end_teleport_picture();
    release_at(n, 0xf6c);
    release_at(n, 0xf70);
    end_edges();
    for (const uint32_t list : {0xf74u, 0xf78u, 0xf80u, 0xf7cu}) end_part(n, list, 11);
    end_part(n, 0xf84, 0);
    destroy_camera_caster(guest::ptr<Caster>(at(n, 0xf8c)));
    free_block(at(n, 0xf8c));
    at(n, 0xf8c) = 0;
    for (const uint32_t cloth : {0xf94u, 0xf98u, 0xf9cu, 0xfa0u, 0xfa4u, 0xfa8u}) {
        if (at(n, cloth)) zge::destroy_cloth(guest::ptr<zge::Cloth>(at(n, cloth)));
        at(n, cloth) = 0;
    }
    forget_picture(&n->teleport_picture);
    destroy_nightcrawler_playing(guest::to_guest(n) + 0xe98);
    destroy_nightcrawler_sounds(guest::to_guest(n) + 0xda4);
    at(n, 0xda0) = kSoundReaderTable;
    destroy(n);
}
addr make_caster(addr caster, const Vector* low, const Vector* high, uint32_t value_1d0, uint32_t filter) {
    make_ray_hits(guest::ptr<void>(caster));
    const StackObject<zge::Box> box;
    *box = {*low, *high};
    PhysicsObject* const phantom = make_box_phantom(physics_object(0xa0, 0x2e), box.get(), filter);
    guest::ref<uint32_t>(caster + 0x1a0) = guest::to_guest(phantom);
    enter_world(phantom);
    guest::ref<uint32_t>(caster + 0x1d0) = value_1d0;
    guest::ref<uint8_t>(caster + 0x1d4) = 1;
    guest::ref<uint32_t>(caster + 0x1a4) = 0;
    return caster;
}

namespace {
zge::Cloth* make_figure_of(Nightcrawler* n, const char* name, uint32_t* state, Ptr<zge::Cloth>* to) {
    const uint32_t mesh = guest::ref<uint32_t>(model_of(n) + 0xc);
    uint32_t kind = 0;
    with_text(name, [&](const char* text) { kind = type_of_text(0, text); });
    const uint32_t bones = guest::ref<uint32_t>(mesh + 0x54);
    zge::Cloth* const c = zge::make_cloth(guest::ptr<zge::SceneObject>(n->model()), bones, kind);
    *to = keep(c);
    if (c) {
        *state = zge::Cloth::Starts;
        zge::prepare_cloth(c);
    }
    return c;
}
// The points that are behind a side of a hull from the start are not pushed out through it.
void exempt_points(zge::Cloth* c, zge::ClothPoint* first, float stretch) {
    for (zge::ClothPoint* point = first; point; point = point->next.get()) {
        if (point->fixed == 1) continue;
        if (stretch != 0) point->force.y = float(x87(point->mass) * stretch); // its weight
        for (zge::ClothHull* h = c->hulls.get(); h; h = h->next.get())
            for (zge::ClothPlane* plane = h->planes.get(); plane; plane = plane->next.get()) {
                zge::place_cloth_plane(c, plane);
                const x87 above = x87(plane->normal.z) * point->place.z + x87(plane->normal.y) * point->place.y + x87(point->place.x) * plane->normal.x - plane->distance;
                if (above < 0) plane->exempt[plane->exempt_count++] = keep(point);
            }
    }
}
// Trousers and coat; `stretch`: 0: as it is
void make_clothes(Nightcrawler* n, const char* name, uint32_t* state, Ptr<zge::Cloth>* to, float stretch) {
    zge::Cloth* const c = make_figure_of(n, name, state, to);
    if (!c) return;
    zge::ClothPoint* const first = c->points.get();
    zge::settle_cloth(c);
    exempt_points(c, first, stretch);
    zge::settle_cloth(c);
    zge::set_cloth_iterations(c, 2);
}
void make_sleeve(Nightcrawler* n, const char* name, const char* hand, uint32_t* state, Ptr<zge::Cloth>* to) {
    zge::Cloth* const c = make_figure_of(n, name, state, to);
    if (!c) return;
    zge::ClothPoint* const first = c->points.get();
    zge::settle_cloth(c);
    exempt_points(c, first, 0);
    const StackObject<Vector> offset;
    for (const float x : {0.0f, 0.03f, -0.03f}) {  // around the wrist
        offset->x = x;
        uint32_t bone = 0;
        with_text(hand, [&](const char* text) { bone = type_of_text(0, text); });
        const zge::ModelInstance* const instance = static_cast<const zge::ModelInstance*>(c->object->target.get());
        zge::add_ball(c, zge::find_part(instance, bone), offset.get(), 0.06f);
    }
    zge::settle_cloth(c);
    zge::set_cloth_iterations(c, 0.25f);
}
}
void create_dressed(Nightcrawler* n) {
    static const float kAround = 0.1f;
    n->shadow_flags = 0;
    clear(n, {0xf94, 0xf98, 0xf9c, 0xfa0, 0xfa4});
    create(n);
    Mover* const mover = n->mover.get();
    void* const combo = zge::operator_new(0x40);
    n->combo = keep(combo ? static_cast<MeleeCombo*>(combo)->construct(n) : nullptr);
    {
        PhysicsObject* const shape = sphere(0.3f);
        at(n, 0xf70) = guest::to_guest(shape);
        const StackMatrix frame;
        read_frame(n, frame.get());
        at(n, 0xf6c) = guest::to_guest(shape_phantom(shape, frame.get(), own_filter(n)));
    }
    const float radius = float(x87(float(grind_radius)) + kAround);
    const StackObject<Vector> low, high;
    *low = {mover->place.x - radius, mover->place.y - radius, mover->place.z - radius, 0};
    *high = {mover->place.x + radius, mover->place.y + radius, mover->place.z + radius, 0};
    const addr caster = allocate_named(0x1e0, 0x101, kCasterText);
    at(n, 0xf8c) = caster;
    at(n, 0xf8c) = caster ? make_caster(caster, low.get(), high.get(), 0, 0xf) : 0;
    port::virtual_call<void>(n, 87);

    const StackMatrix straight;
    *straight.get() = kStraight;
    straight.get()->row[3].w = 0;
    {                                              // the edges on which he can slide and hang
        PhysicsObject* const shape = sphere(grind_radius);
        at(n, 0xd70) = guest::to_guest(shape_phantom(shape, straight.get(), 0x10));
        n->move_phantom();
        enter_world(guest::ptr<PhysicsObject>(at(n, 0xd70)));
        shape->release();
    }
    {
        PhysicsObject* const shape = sphere(1);
        PhysicsObject* const phantom = shape_phantom(shape, straight.get(), 0x10);
        const Vector& now = n->mover->place;
        at(n, 0xf90) = guest::to_guest(phantom);
        const StackObject<Vector> place;
        *place = {now.x, now.y, now.z, 0};
        set_phantom_place(guest::ptr<uint8_t>(guest::to_guest(phantom)), place.get(), 0);
        enter_world(guest::ptr<PhysicsObject>(at(n, 0xf90)));
        shape->release();
    }

    // His clothes are fitted while he stands straight.
    const StackObject<Quaternion> no_turn, turn;
    identity(no_turn.get());
    *turn = *turn_of(n->model());
    const uint32_t model = n->model();
    refresh_bones(model, guest::ref<uint32_t>(model + 0x48));
    set_model_turn(n->model(), no_turn.get());
    update_places(n->model());
    if (zge::Cloth* const tail = make_figure_of(n, "PMFigure_Tail", &n->tail_state, &n->tail)) {
        zge::settle_cloth(tail);
        zge::set_cloth_iterations(tail, 2);
    }
    make_sleeve(n, "PMFigure_RightSleeve", "RightHand", &n->clothes_state[1], &n->clothes[0]);
    make_sleeve(n, "PMFigure_LeftSleeve", "LeftHand", &n->clothes_state[0], &n->clothes[1]);
    make_clothes(n, "PMFigure_LeftPant", &n->left_leg_state, &n->trouser_legs[1], 0);
    make_clothes(n, "PMFigure_RightPant", &n->right_leg_state, &n->trouser_legs[0], 0);
    make_clothes(n, "PMFigure_Coat", &n->coat_state, &n->coat, 10);
    set_model_turn(n->model(), turn.get());
    n->tail_freedom = 0.65f;
}

void request_teleport_picture(Nightcrawler* n) {
    void* const room = zge::operator_new(0xc);
    n->picture_request = keep(static_cast<uint8_t*>(room));  // its constructor has nothing to do
    make_teleport_smoke();
    const StackObject<PictureRequest> r;
    request_picture(r.get(), "NightcrawlerTeleportIndicator"_id, n->model());
    uint32_t name = 0;
    with_text("NightcrawlerTeleportIndicatorInstance", [&](const char* text) { name = type_of_text(0, text); });
    at<uint8_t>(r.get(), 0x90) &= ~3;
    at(r.get(), 0x28) = name;
    keep_picture(&n->teleport_picture, make_picture(r.get()));
    r->table = kPictureRequestTable;
    if (uint32_t* const more = r->holder.get()) port::virtual_call<void>(more, 0, 1u);
}

// ---- Iceman ------------------------------------------------------------------------------------------------------------------------------
Iceman* construct_iceman(Iceman* i, Player* player) {
    clear_flags_504(i);
    construct(i, Who::Iceman, player, kIcemanText);
    make_iceman_sounds(guest::to_guest(i) + 0xda4, kIcemanText, kIcemanText);
    make_iceman_playing(guest::to_guest(i) + 0x1080);
    become(i, kIcemanTables);
    clear(i, {0x1280, 0x1284, 0x1288, 0x128c, 0x1290, 0x1294, 0x12a8, 0x12bc, 0x12c0, 0x1320, 0x1324, 0x1328, 0x132c});
    clear(i, {0x13ac, 0x13b0, 0x13b4, 0x13b8, 0x13e4, 0x13e8, 0x13f0, 0x13f4, 0x13fc, 0x1400, 0x1408, 0x140c});
    for (const uint32_t room : {0x1330u, 0x13ecu, 0x13f8u, 0x1404u, 0x1410u}) at(i, room) = kOwnsNothing;
    clear(i, {0x1414, 0x1418, 0x1430, 0x1500, 0x1508, 0x1510, 0x1540, 0x1544, 0x1548, 0x15a0, 0x15a4, 0x15a8, 0x15c0, 0x15c4, 0x15c8});
    at<float>(i, 0x1504) = usual_flight_speed;
    std::memset(static_cast<void*>(i->weight_places), 0, sizeof i->weight_places);
    std::memset(i->weights, 0, sizeof i->weights);
    i->wall = i->velocity_at_wall = i->last_velocity = {};
    at<Matrix>(i, 0x1560) = kStraight;
    std::memset(static_cast<void*>(i->aims), 0, sizeof i->aims);
    return i;
}
void destroy_iceman(Iceman* i) {
    become(i, kIcemanTables);
    i->own_commands = {};
    free_array(i, 0x1408, 8);
    free_array(i, 0x13fc, 8);
    free_array(i, 0x13f0, 20);
    free_array(i, 0x13e4, 16);
    free_array(i, 0x1328, 4);
    forget_picture(&i->waves[1].picture);
    forget_picture(&i->waves[0].picture);
    forget_picture(&i->frost[1]);
    forget_picture(&i->frost[0]);
    destroy_iceman_playing(guest::to_guest(i) + 0x1080);
    destroy_iceman_sounds(guest::to_guest(i) + 0xda4);
    at(i, 0xda0) = kSoundReaderTable;
    destroy(i);
}
void end_iceman(Iceman* i) {
    leave_world(guest::to_guest(i->phantom_1430.get()));
    i->phantom_1430 = {};
    forget_pose(i);
    leave_mover_state(i);
    port::virtual_call<void>(i, 89);
    i->Hero::cancel_commands();
    at(i, 0x1280) = 0;
}
void forget_pose(Iceman* i) {
    i->frozen = {};
    constexpr struct { uint32_t offset, bytes; } kArrays[] = {{0x13e4, 16}, {0x13f0, 20}, {0x13fc, 8}, {0x1408, 8}};
    for (const auto& a : kArrays) {
        free_array(i, a.offset, a.bytes);
        auto& array = at<PhysicsArray<uint8_t>>(i, a.offset);
        array = {{}, 0, (array.room & 0xc0000000) | kOwnsNothing};
    }
}
void make_ray_phantom(Iceman* i) {
    std::memset(static_cast<void*>(i->aims), 0, sizeof i->aims);
    const StackObject<zge::Box> box;
    PhysicsObject* const phantom = make_box_phantom(physics_object(0xa0, 0x2e), box.get(), 4);
    phantom->table = kIcemanPhantomTable;
    at(i, 0x1430) = guest::to_guest(phantom);
    enter_world(phantom);
}
void switch_trail(Iceman* i, uint32_t on) {
    if (on == i->trail_on) return;
    i->trail_on = on;
    if (!on) {
        at<uint8_t>(i, 0x1180) &= ~1;
        at<uint8_t>(i, 0x11b4) &= ~1;
    }
    auto& sound = at<uint8_t>(i, 0x10b0);
    sound = uint8_t((sound & ~1) | (on != 0));
    if (i->trail_on) i->trail->begin(i);
    else i->trail->pause();
}

// Six animations are mixed: straight ahead, left, right, and the other three for flying upside down (?). `frozen` is one more, that keeps
// the pose of the moment: for every bone a turn and a place with two points in time.
namespace {
struct PoseTrack { uint32_t kind, bone; addr turns, next; };
struct PlaceTrack { uint32_t set_only_00, kind, bone; addr places, next; };
template <class T> T* resize(Iceman* i, uint32_t offset, int32_t count) {
    auto& a = at<PhysicsArray<T>>(i, offset);
    const int32_t room = int32_t(a.room & 0x3fffffff);
    if (room < count) reserve_array(&a, std::max(room * 2, count), sizeof(T));
    a.count = count;
    return a.data.get();
}
struct Key { uint32_t unknown_00, unknown_04; };
}
void make_layers(Iceman* i) {
    constexpr uint32_t kStraightLayer = 0xcc2d324;  // its text is unknown
    constexpr const char* kLayers[] = {nullptr, "IcemanAnimLayerLeft", "IcemanAnimLayerRight", "IcemanAnimLayerAltLeft", "IcemanAnimLayerAltMiddle", "IcemanAnimLayerAltRight"};
    std::memset(static_cast<void*>(i->weight_places), 0, sizeof i->weight_places);
    for (uint32_t k = 0; k < 6; ++k) {
        Iceman::WeightPlace& w = i->weight_places[k];
        if (kLayers[k]) with_text(kLayers[k], [&](const char* text) { w.layer = type_of_text(0, text); });
        else w.layer = kStraightLayer;
        w.order = 0;
        w.speed = 5;
    }
    for (auto& w : i->weight_places) {
        w.weight = keep(add_weighted_layer(i->model(), w.layer));
        set_layer_order(i->model(), w.layer, w.order);
    }
    for (uint32_t k = 0; k < 6; ++k) i->weights[k] = i->weight_places[k].weight->value = 0;
    i->weights[0] = i->weight_places[0].weight->value = 1;

    const int32_t bones = count_bones(i->model());
    resize<PoseTrack>(i, 0x13e4, bones);
    resize<PlaceTrack>(i, 0x13f0, bones);
    // Rotation keys of the frozen pose. Only the second key of each pair gets one number below; the original mostly finds 0 there.
    std::memset(resize<Key>(i, 0x13fc, bones * 2), 0, bones * 2 * sizeof(Key));
    resize<Key>(i, 0x1408, bones * 2);
    std::memset(i->frozen_pose, 0, sizeof i->frozen_pose);
    at(i, 0x13b8) = guest::to_guest(i->frozen_pose);
    at<float>(i, 0x13c0) = 1;                       // its length
    at(i, 0x13c8) = at(i, 0x13e4);
    at(i, 0x13cc) = at(i, 0x13f0);
    for (int32_t k = 0; k < bones; ++k) {
        const bool last = k == bones - 1;
        PoseTrack& t = guest::ptr<PoseTrack>(at(i, 0x13e4))[k];
        const uint32_t bone = name_of_bone(i->model(), k);
        t.bone = bone;
        t.kind = 8;
        t.turns = at(i, 0x13fc) + k * 2 * sizeof(Key);
        guest::ref<uint16_t>(t.turns + 8) = 0x400;
        PlaceTrack& p = guest::ptr<PlaceTrack>(at(i, 0x13f0))[k];
        p.bone = name_of_bone(i->model(), k);
        p.kind = 2;
        p.set_only_00 = 1;
        p.places = at(i, 0x1408) + k * 2 * sizeof(Key);
        guest::ref<uint16_t>(p.places + 8) = 0x400;
        if (last) continue;
        t.next = guest::to_guest(&t + 1);
        p.next = guest::to_guest(&p + 1);
    }
    const uint32_t flying = find_animation_by_hash("fly.normal.slow.straight"_id);
    for (const uint32_t k : {1u, 0u, 2u, 3u, 4u, 5u}) port::virtual_call<void>(i, 27, flying, 0u, 0u, 0u, 0u, i->weight_places[k].layer, 0u);
    xmn::zge::update_animations(guest::ptr<zge::SceneObject>(i->model()), 2);
    refresh_layers(i->model());
    mark_changed(i->model());
    refresh_pose(i->model());
}
} // namespace xmn::heroes
