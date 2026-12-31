#include "heroes/projectiles.h"
#include "heroes/hero_parts.h"
#include "heroes/original.h"
#include "heroes/original_scenes.h"
#include "port/frame.h"
#include "zge/containers.h"
#include "zge/runtime_types.h"
#include <algorithm>

namespace xmn::heroes {
using namespace original;
namespace {
using port::addr;
using Scenes = ProjectileScenes;
const float kNothing = 9.99999975e-06f;
constexpr uint32_t kDefinitions = 15;
ProjectileDefinition* definitions() { return guest::ptr<ProjectileDefinition>(kProjectileDefinitions); }
bool is_nothing(float v) { return zge::absolute(v) < kNothing; }
template <class T> Ptr<T> object_with(addr table) {
    auto* const made = static_cast<uint32_t*>(zge::operator_new(4));
    if (made) *made = table;
    return {guest::to_guest(made)};
}
// What the tracks of a scene move: pictures hide in their own way.
void show_objects(SceneInstance* scene, uint32_t shown) {
    constexpr uint32_t kPicture = 8;
    for (uint32_t i = 0; i < scene->object_count; ++i) {
        const SceneTrack* const track = scene->tracks.get()[i].get();
        if (!track) continue;
        const uint32_t object = scene->objects.get()[track->object];
        if (!object) continue;
        if ((guest::ref<uint32_t>(object) & 0x1f) != kPicture) hide_model(object, shown);
        else if (uint8_t* const picture = guest::ref<Ptr<uint8_t>>(object + 0x70).get()) show_picture(picture, 0);
    }
}
}

// ---- definitions ---------------------------------------------------------------------------------------------------------------------
ProjectileDefinition* find_projectile(uint32_t number) {
    ProjectileDefinition* const all = definitions();
    const auto found = std::find_if(all, all + kDefinitions, [&](const ProjectileDefinition& d) { return d.number == number; });
    if (found == all + kDefinitions) return nullptr;
    if (!straight_flight->get()) found->flags |= ProjectileDefinition::kWanted;
    return found;
}
ProjectileKind* projectile_kind(uint32_t number) { return find_projectile(number)->kind.get(); }
void prepare_projectile_of(const uint8_t* weapon) {
    if (guest::ref<uint32_t>(guest::to_guest(weapon) + 0x2c) == "Ranged"_id) find_projectile(guest::ref<uint32_t>(guest::ref<addr>(guest::to_guest(weapon) + 0x3c) + 0x50));
}
uint32_t load_projectiles() {
    constexpr bool kGuided[] = {false, false, false, false, false, true, true, true, true, true, false, true, false, false};
    *straight_flight = object_with<ProjectileFlight>(kStraightFlightTable);
    *guided_flight = object_with<ProjectileFlight>(kGuidedFlightTable);
    uint32_t most = 0;
    for (uint32_t i = 0; i < kDefinitions; ++i) {
        ProjectileDefinition& d = definitions()[i];
        if (!(d.flags & ProjectileDefinition::kWanted)) continue;
        if (d.number < std::size(kGuided)) {
            d.kind = object_with<ProjectileKind>(kProjectileKindTables + d.number * kProjectileKindTableSize);
            d.flight = kGuided[d.number] ? *guided_flight : *straight_flight;
        }
        d.effect = guest::ref<Ptr<ProjectileEffect>>(weapon_definition(weapon_definitions(), d.name) + 0x3c);
        most = std::max(most, d.effect->most);
    }
    return most;
}
void unload_projectiles() {
    for (uint32_t i = 0; i < kDefinitions; ++i) {
        ProjectileDefinition& d = definitions()[i];
        if (d.kind) zge::operator_delete(d.kind.get());
        d.effect = {};
        d.flight = {};
        d.kind = {};
        d.flags &= ~ProjectileDefinition::kWanted;
    }
    zge::operator_delete(straight_flight->get());
    *straight_flight = {};
    zge::operator_delete(guided_flight->get());
    *guided_flight = {};
}

// ---- scenes --------------------------------------------------------------------------------------------------------------------------
void make_projectile_pools() {
    if (projectile_pools->get()) return;
    constexpr uint32_t kBytes = ProjectilePool::kCount * sizeof(ProjectilePool);
    void* const made = zge::operator_new(kBytes);
    *projectile_pools = {guest::to_guest(made)};
    std::memset(made, 0, kBytes);
}
void destroy_projectile_pools() {
    ProjectilePool* const pools = projectile_pools->get();
    if (!pools) return;
    for (uint32_t i = 0; i < ProjectilePool::kCount; ++i) {
        ProjectilePool& pool = pools[i];
        if (!pool.all) continue;
        for (uint32_t k = 0; k < pool.count; ++k) {
            Scenes& s = pool.all.get()[k];
            for (uint32_t which = 0; which < Scenes::kCount; ++which) {
                SceneInstance* const scene = s.scenes[which].get();
                if (!scene) continue;
                auto* const director = reinterpret_cast<Director*>(scene);
                s.state >> which & 1 ? director->restart() : director->start(); // ending needs one that has begun
                end_director(director);
                s.scenes[which] = {};
            }
        }
        zge::operator_delete(pool.all.get());
        pool.all = {};
    }
    zge::operator_delete(pools);
    *projectile_pools = {};
}
void make_projectile_scenes(ProjectilePool* pool, uint32_t which, uint32_t name) {
    const void* const definition = name ? find_director(name) : nullptr;
    pool->definitions[which] = guest::to_guest(definition);
    for (uint32_t i = 0; i < pool->count; ++i) {
        Scenes& s = pool->all.get()[i];
        s.state = 0;
        Director* const scene = name ? new_free_director(definition) : nullptr;
        s.scenes[which] = {guest::to_guest(scene)};
        if (scene) scene->is_kept = 1;
    }
}
void fill_projectile_pool(Projectile* p) {
    const ProjectileEffect& effect = *p->effect;
    ProjectilePool& pool = projectile_pools->get()[effect.index];
    pool.ready = 1;
    pool.count = effect.most;
    pool.next = 0;
    pool.all = {guest::to_guest(zge::operator_new(pool.count * sizeof(Scenes)))};
    for (uint32_t i = 0; i < pool.count; ++i) pool.all.get()[i].state = pool.all.get()[i].figure = 0;
    make_projectile_scenes(&pool, Scenes::Muzzle, effect.muzzle);
    make_projectile_scenes(&pool, Scenes::Flight, effect.flight);
    make_projectile_scenes(&pool, Scenes::Impact, effect.impact);
}
void Projectile::take_scenes() {
    ProjectilePool& pool = projectile_pools->get()[effect->index];
    if (!pool.ready) fill_projectile_pool(this);
    uint32_t next = pool.next;
    Scenes* free = nullptr;
    for (uint32_t i = 0; i < pool.count && !free; ++i) {
        Scenes& s = pool.all.get()[next];
        if (++next >= pool.count) next = 0;
        if (!(s.state & Scenes::kUsed)) free = &s;
    }
    // There are as many as projectiles. With more of an effect alive than its limit the original writes through address 0.
    // NOLINTNEXTLINE(clang-analyzer-core.NullDereference): the limit of the effect bounds the projectiles
    free->state |= Scenes::kUsed;
    free->figure = 0;
    pool.next = next;
    scenes = keep(free);
}
SceneInstance* Projectile::start_scene(uint32_t which) {
    constexpr uint32_t kOwner = 0x58ce3;
    const port::Frame frame = port::Frame::plain(0x10); // the first start makes its models and pictures, with padding from the stack
    Scenes& s = *scenes;
    SceneInstance* const scene = s.scenes[which].get();
    if (!scene) return nullptr;
    auto* const director = reinterpret_cast<Director*>(scene);
    if (s.figure) scene->place = s.figure;
    const uint32_t bit = 1u << which;
    if (!(s.state & bit)) {
        frame.next_call(1);
        director->start();
        s.state |= bit;
    } else if (which == Scenes::Muzzle) show_objects(scene, 1);
    else {
        frame.next_call(2);
        replace_object(scene, kOwner, s.figure);
        frame.next_call(0);
        director->restart();
    }
    if (which == Scenes::Muzzle) figure = s.figure = first_moved_object(scene, 0);
    return scene;
}
void hide_projectile_scene(SceneInstance* scene) { if (projectile_pools->get()) show_objects(scene, 0); }
void Projectile::hide_scene(uint32_t which) { if (SceneInstance* const scene = scenes->scenes[which].get()) hide_projectile_scene(scene); }
void Projectile::give_back_scenes() {
    Scenes* const s = scenes.get();
    if (!s) return;
    for (const Ptr<SceneInstance>& scene : s->scenes) if (scene) hide_projectile_scene(scene.get());
    s->state &= ~Scenes::kUsed;
    s->figure = 0;
    scenes = {};
}

// ---- those that fly ---------------------------------------------------------------------------------------------------------------------
void create_projectiles() {
    constexpr uint32_t kLeast = 16, kHead = 0x10;  // in front of an array stands how long it is
    zge::clear(&*flying_projectiles);
    zge::clear(&*free_projectiles);
    *projectile_updates = 0;
    const uint32_t count = std::max(load_projectiles(), kLeast), bytes = count * sizeof(FlyingProjectile);
    auto* const room = static_cast<uint8_t*>(zge::operator_new(bytes + kHead));
    guest::ref<uint32_t>(guest::to_guest(room)) = count;
    auto* const all = reinterpret_cast<FlyingProjectile*>(room + kHead);
    *all_projectiles = keep(all);
    std::memset(static_cast<void*>(all), 0, bytes);
    for (uint32_t i = 0; i < count; ++i) zge::push_back(&*free_projectiles, &all[i]);
}
void destroy_projectiles() {
    end_all_projectiles();
    if (FlyingProjectile* const all = all_projectiles->get()) {
        uint8_t* const room = reinterpret_cast<uint8_t*>(all) - 0x10;
        for (uint32_t i = guest::ref<uint32_t>(guest::to_guest(room)); i--;) {
            forget_picture(&all[i].projectile.trail);
            destroy_flying_sounds(all[i].projectile.playing);
        }
        zge::operator_delete(room);
    }
    *all_projectiles = {};
    unload_projectiles();
}
void end_projectile(FlyingProjectile* f) {
    Projectile& p = f->projectile;
    destroy_flying_sounds(p.playing);
    if (PhysicsObject* const phantom = p.phantom.get()) {
        if (is_in_world(phantom)) remove_phantom(physics(), reinterpret_cast<uint8_t*>(phantom));
        p.phantom->release();
        p.phantom = {};
    }
    p.give_back_scenes();
    if (p.trail) {
        stop_effect(guest::to_guest(p.trail.get()));
        keep_picture(&p.trail, nullptr);
    }
    zge::remove(&*flying_projectiles, f);
    zge::push_back(&*free_projectiles, f);
}
void end_all_projectiles() {
    if (*projectile_updates) {
        *projectiles_end = 1;
        return;
    }
    while (zge::Link* const first = flying_projectiles->first.get()) end_projectile(static_cast<FlyingProjectile*>(first));
    *projectiles_end = 0;
}
void move_projectiles(float seconds) {
    ++*projectile_updates;
    for (auto* f = static_cast<FlyingProjectile*>(flying_projectiles->first.get()); f;) {
        const bool flies = port::virtual_call<uint32_t>(f->projectile.flight.get(), 1, &f->projectile, seconds) != 0;
        auto* const next = static_cast<FlyingProjectile*>(f->next.get());
        if (!flies) end_projectile(f);
        if (*projectiles_end) break;
        f = next;
    }
    --*projectile_updates;
    if (*projectiles_end) end_all_projectiles();
}
void forget_owner_of_projectiles(Entity* owner) {
    for (auto* f = static_cast<FlyingProjectile*>(flying_projectiles->first.get()); f; f = static_cast<FlyingProjectile*>(f->next.get()))
        if (Projectile& p = f->projectile; p.owner.get() == owner && !(p.flags & Projectile::Done)) p.flags |= Projectile::Orphan;
}
FlyingProjectile* new_projectile(uint32_t number, addr sounds) {
    if (!free_projectiles->first) end_projectile(static_cast<FlyingProjectile*>(flying_projectiles->first.get()));
    auto* const f = static_cast<FlyingProjectile*>(free_projectiles->first.get());
    zge::remove(&*free_projectiles, f);
    std::memset(static_cast<void*>(f), 0, sizeof *f);
    zge::push_back(&*flying_projectiles, f);
    const ProjectileDefinition& d = *find_projectile(number);
    Projectile& p = f->projectile;
    p.number = number;
    p.effect = d.effect;
    p.flight = d.flight;
    p.kind = d.kind;
    p.flags = d.flags & ~ProjectileDefinition::kWanted;
    p.damage_kind = d.damage_kind;
    p.spin = d.spin;
    static const float kSteps = 182.044449f, kRadians = 9.58738019e-05f; // of an angle with 16 bits
    p.least_cosine = float(zge::cosine(float(x87(int16_t(int32_t(float(p.kind->sight() * kSteps)))) * kRadians)));
    if (!sounds && d.effect && d.effect->sounds) sounds = guest::to_guest(d.effect->sounds.get()) + 4;
    p.sounds = {sounds};
    make_flying_sounds(p.playing);
    const auto mark = [&](uint32_t flag, x87 value) { p.flags = is_nothing(float(value)) ? p.flags & ~flag : p.flags | flag; };
    mark(Projectile::Falls, p.kind->gravity());
    if (!is_nothing(float(p.kind->turn_rate()))) p.flags |= Projectile::Turns; // for some it stands in the definition
    mark(Projectile::IsWide, p.kind->proximity());
    mark(Projectile::Explodes, p.kind->blast_radius());
    return f;
}
void throw_projectile(uint32_t number, const Vector* from, const Quaternion* turn, const Vector* velocity, Entity* owner, Entity* target, float factor, addr sounds) {
    FlyingProjectile* const f = new_projectile(number, sounds);
    Projectile& p = f->projectile;
    p.owner = keep(owner);
    p.target = keep(target);
    p.factor = factor;
    auto* const fighter = static_cast<Fighter*>(zge::dynamic_cast_to(owner, kEntityType, type_of(Kind::Fighter)));
    p.reaction = fighter ? guest::ref<uint32_t>(port::virtual_call<addr>(fighter, 59, number) + 0xc) : 0;
    if (!port::virtual_call<uint32_t>(p.flight.get(), 0, &p, from, turn, velocity)) end_projectile(f);
}
void Projectile::make_phantom() {
    constexpr uint32_t kSphere = 0x24, kPhantom = 0x2e, kUsualLayer = 0x14, kOtherLayer = 0xe;
    if (!(flags & IsWide)) return;
    const float radius = float(kind->proximity());
    auto* const sphere = static_cast<PhysicsObject*>(allocate_physics(0x10, kSphere));
    sphere->size = 0x10;
    make_sphere(sphere, radius);
    auto* const made = static_cast<PhysicsObject*>(allocate_physics(0x130, kPhantom));
    made->size = 0x130;
    const StackMatrix axes;
    *axes.get() = {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 0}}};
    phantom = keep(make_shape_phantom(made, sphere, axes.get(), flags & OtherLayer ? kOtherLayer : kUsualLayer));
    sphere->release();
    add_phantom(physics(), reinterpret_cast<uint8_t*>(phantom.get()));
}
} // namespace xmn::heroes
