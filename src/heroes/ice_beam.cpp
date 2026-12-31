#include "heroes/ice_beam.h"
#include "heroes/effects.h"
#include "heroes/hero_parts.h"
#include "heroes/iceman.h"
#include "heroes/iceman_commands.h"
#include "heroes/original.h"
#include "heroes/wall_pictures.h"
#include "heroes/original_scenes.h"
#include "heroes/scenes.h"
#include "port/frame.h"
#include "zge/runtime_types.h"

namespace xmn::heroes {
using namespace original;
namespace {
using port::addr;
const float kNothing = 9.99999975e-06f;
struct BeamTuning {
    static constexpr Tuning<float> range{0x8cfca8}, radius_near{0x8cfcc0}, radius_far{0x8cfcd8}, damage{0x8cfcf0};
    static constexpr Tuning<float> ice_every{0x8cfe10}, ice_distance{0x8cfe28}, ice_seconds{0x8cfd50}, ice_size{0x8cfd38}, ice_fades_in{0x8cfd68}, ice_fades_out{0x8cfd80}, ice_fuzzy{0x8cfdf8};
    static constexpr Tuning<float> ice_color[4] = {{0x8cfd98}, {0x8cfdb0}, {0x8cfdc8}, {0x8cfde0}};
};
constexpr uint32_t kBeamLayer = 0xe;
template <class T = uint32_t> T& at(const void* object, uint32_t offset) { return guest::ref<T>(guest::to_guest(object) + offset); }
void put(Vector* to, const Vector& v) {
    to->x = v.x;
    to->y = v.y;
    to->z = v.z;
}
float widest() { return float(BeamTuning::radius_near) > float(BeamTuning::radius_far) ? BeamTuning::radius_near : BeamTuning::radius_far; }
Ptr<uint8_t> make_beam_picture(const char* name) {
    const StackObject<PictureRequest> r;
    with_text(name, [&](const char* text) { request_free_picture(r.get(), guest::to_guest(text), 0); });
    uint8_t* const p = make_picture(r.get());
    r->table = kPictureRequestTable;
    if (uint32_t* const more = r->holder.get()) port::virtual_call<void>(more, 0, 1u);
    return keep(p);
}
struct Search {                                    // for what lies on a line
    Ray ray_;
    RayHits hits;                                  // from 30
    uint32_t cast(const Vector& from, const Vector& to, const port::Frame& frame) {
        Ray* const ray = &ray_;
        put(&ray->from, from);
        put(&ray->to, to);
        ray->filter = kBeamLayer;
        frame.next_call(0);
        make_ray_hits(&hits);
        frame.next_call(2);
        Physics* const world = physics();
        frame.next_call(2);
        cast_ray(world, ray, &hits);
        frame.next_call(0);
        sort_ray_hits(&hits);
        return uint32_t(hits.found.count);
    }
};
// The bodies that the beam has already looked at in this step.
struct Seen {
    const port::Temporary<PhysicsArray<uint32_t>> list;
    const port::Frame& frame;
    explicit Seen(const port::Frame& f) : frame(f) { list->room = PhysicsArray<uint32_t>::kBorrowed; }
    ~Seen() { free_array(*list); }
    void add(const Entity* e) {
        if (uint32_t(list->count) == list->most()) {
            frame.next_call(2);
            grow_array(&*list, 4);
        }
        list->data.get()[list->count++] = guest::to_guest(e);
    }
    bool has(const Entity* e) const {
        for (int32_t i = 0; i < list->count; ++i)
            if (list->data.get()[i] == guest::to_guest(e)) return true;
        return false;
    }
};
}

// ---- physics -------------------------------------------------------------------------------------------------------------------------
void meet_beam(PhysicsObject* phantom, Collidable* c) {
    void* const e = guest::ptr<void>(entity_of(c));
    if (e && zge::dynamic_cast_to(e, kEntityType, kDamageableType)) meet_in_shape_phantom(phantom, c);
}
PhysicsObject* destroy_beam_phantom(PhysicsObject* p, uint32_t frees) {
    constexpr uint32_t kOfPhantoms = 0x2e;
    destroy_shape_phantom(p);
    if (frees & 1) free_physics(guest::to_guest(p), p->size, kOfPhantoms);
    return p;
}
void add_beam_contact(Contacts* to, const BeamContact* c) {
    const auto whole = [](Collidable* part) {
        while (part->parent) part = part->parent.get();
        return part;
    };
    const Collidable *const one = whole(c->one.get()), *const other = whole(c->other.get());
    for (int32_t i = 0; i < to->found.count; ++i) {
        ContactPoint& p = to->found.data.get()[i];
        if (at(&p, 0x20) != guest::to_guest(one) || p.other.get() != other) continue;
        if (!(p.normal.w > c->normal.w)) return;
        p.place = c->place;
        p.normal = c->normal;
        at(&p, 0x24) = at(c->one.get(), 4);
        p.part = at(c->other.get(), 4);
        return;
    }
    add_contact(to, c);
}

// ---- life ------------------------------------------------------------------------------------------------------------------------------
IceBeam* IceBeam::construct_for(Iceman* i) {
    hero = keep(i);
    table = kIceBeamTable;
    picture = target_picture = {};
    range = 0;
    sphere = phantom = {};
    since_ice = 0;
    last_ice.x = last_ice.y = last_ice.z = 0;              // "no ice yet"; the original never sets it
    victims = 0;
    keep_picture(&picture, make_beam_picture("IceAttackBeam").get());
    keep_picture(&target_picture, make_beam_picture("IceAttackTarget").get());
    if (picture) join_pictures(picture.get(), target_picture.get());
    show(0);

    constexpr uint32_t kSphereSize = 0x10, kOfShapes = 0x24, kPhantomSize = 0x130, kOfPhantoms = 0x2e;
    const StackMatrix axes;
    *axes.get() = {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 0}}};
    auto* const s = static_cast<PhysicsObject*>(allocate_physics(kSphereSize, kOfShapes));
    s->size = kSphereSize;
    sphere = keep(make_sphere(s, widest()));
    auto* const p = static_cast<PhysicsObject*>(allocate_physics(kPhantomSize, kOfPhantoms));
    p->size = kPhantomSize;
    make_shape_phantom(p, sphere.get(), axes.get(), kBeamLayer);
    p->table = kIceBeamPhantomTable;
    phantom = keep(p);
    add_phantom(physics(), reinterpret_cast<uint8_t*>(p));

    const void* const definition = find_director("IceBeamHit_Create"_id);
    for (uint32_t k = 0; k < kHits; ++k) {
        hit_shown[k] = 0;
        SceneInstance* const made = static_cast<SceneInstance*>(take_from_scene_pool(kFreeScenePool))->construct_free(definition, 1);
        hits[k] = keep(made);
        at(made, 0x3c) = 1;
        port::virtual_call<void>(made, 3, 0u);
    }
    return this;
}
void IceBeam::destroy() {
    table = kIceBeamTable;
    hero->position();
    for (const uint32_t flag : {0x10e4u, 0x1118u}) at<uint8_t>(hero.get(), flag) &= ~1;
    for (auto& h : hits) {
        if (h) end_director(reinterpret_cast<Director*>(h.get()));
        h = {};
    }
    if (phantom) {
        if (is_in_world(phantom.get())) remove_phantom(physics(), reinterpret_cast<uint8_t*>(phantom.get()));
        phantom->release();
        phantom = {};
    }
    if (sphere) {
        sphere->release();
        sphere = {};
    }
    for (Ptr<uint8_t>* const p : {&picture, &target_picture}) {
        if (!*p) continue;
        --at(p->get(), 0x10c);
        forget_picture(p);
    }
    forget_picture(&target_picture);
    forget_picture(&picture);
}
uint32_t IceBeam::is_on() { return picture && target_picture ? is_picture_shown(picture.get()) : 0; }
void IceBeam::show(uint32_t on) {
    if (!picture || !target_picture) return;
    show_picture(picture.get(), on);
    show_picture(target_picture.get(), on);
    if (!on) range = 0;
}

// ---- what it does ------------------------------------------------------------------------------------------------------------------------
void switch_beam_sound(uint8_t* state, SoundGroup* sounds, uint32_t on, const Vector* place, const Vector* velocity, const Vector* end) {
    if (uint8_t(on)) play_voice(&at<Voice>(sounds, 0x14), guest::to_guest(place), guest::to_guest(velocity), 0, 1);
    if (end) put(&at<Vector>(state, 0x1d0), *end);
    for (const uint32_t flag : {0x64u, 0x98u}) {
        uint8_t& f = at<uint8_t>(state, flag);
        f = uint8_t((f & ~1) | (on & 1));
    }
}
void IceBeam::show_hit(uint32_t which, const Vector* place) {
    const port::Frame frame = port::Frame::plain(0x10); // a scene that starts makes models with padding from the stack
    if (which >= kHits) return;
    if (hit_shown[which] != (place != nullptr)) {
        hit_shown[which] = place != nullptr;
        const void* const definition = find_director(place ? 0xcb80b1eu : "IceBeamHit_Off"_id);
        Director* const d = new_director(definition);
        frame.next_call(1);
        d->attach(guest::to_guest(hits[which].get()));
        d->model = hero->model();
        frame.next_call(1);
        d->start();
    }
    if (place) frame.inside(2, [&] { place_free_scene(hits[which].get(), reinterpret_cast<const Matrix*>(place)); });
}
void IceBeam::leave_ice(const Vector* place, const Vector*, const Vector* direction) {
    static const float kPerRandom = 4.65661287e-10f, kKinds = 3, kTwo = 2;
    const port::Frame frame = port::Frame::aligned(0x60); // the picture keeps padding from the stack
    const StackObject<WallPicture> w;
    w->turned = 1;
    const x87 random = x87(int32_t(next_random() & 0x7fffffff)) * kPerRandom * kKinds;
    w->material = find_material(guest::ref<uint32_t>(kIceMaterials + (random < 1 ? 0 : random < kTwo ? 4 : 8)), 0);
    w->seconds = BeamTuning::ice_seconds;
    w->fades_in = BeamTuning::ice_fades_in;
    w->fades_out = BeamTuning::ice_fades_out;
    w->size = BeamTuning::ice_size;
    put(&w->place, *place);
    put(&w->direction, *direction);
    for (uint32_t i = 0; i < 4; ++i) w->color[i] = uint8_t(int32_t(float(BeamTuning::ice_color[i])));
    w->scatter = BeamTuning::ice_fuzzy;
    frame.next_call(3);
    add_wall_picture(w.get());
}
uint32_t IceBeam::is_way_free(const Vector* from, const Vector* to, Entity* target) {
    // What it has found stays on the stack, and gets from there into the pictures of wounds: all of it lies where the original has it.
    const port::Frame frame = port::Frame::aligned(0x1f0);
    Search* const search = frame.local<Search>(0x20);
    search->ray_ = {};
    RayHits* const found = &search->hits;
    const uint32_t count = search->cast(*from, *to, frame);
    uint32_t free = 1;
    for (uint32_t i = 0; i < count && free; ++i) {
        frame.next_call(1);
        void* const e = guest::ptr<void>(entity_of(found->found.data.get()[i].what.get()));
        if (e == hero.get()) continue;
        if (e) frame.next_call(5);
        if (!e || (!zge::dynamic_cast_to(e, kEntityType, type_of(Kind::Trigger)) && e != target)) free = 0;
    }
    if (!(found->found.room & PhysicsArray<RayHits::Hit>::kBorrowed)) frame.next_call(3);
    found->end();
    return free;
}
void IceBeam::update(float seconds) {
    const port::Frame frame = port::Frame::aligned(0x3e0, 32); // for show_hit(), leave_ice() and the wounds
    const auto show = [&](uint32_t which, const Vector* place) { frame.inside(2, [&] { show_hit(which, place); }); };
    constexpr uint32_t kPlays = 1, kEndPlace = 0x165b2f1, kNeverIcy = 5, kIceDamage = 5;
    static const float kGrows = 5, kLeastRadius = 0.0500000007f, kTolerance = 0x1p-23f;
    if (**guest::ptr<Ptr<uint32_t>>(guest::to_guest(the_level()) + 8) != kPlays || zge::absolute(seconds) < kNothing || seconds <= 0) return;
    victims = 0;
    since_ice = float(x87(seconds) + since_ice);
    switch_beam_sound(&at<uint8_t>(hero.get(), 0x1080), hero ? &at<SoundGroup>(hero.get(), 0xda4) : nullptr, is_on() != 0, hero->position(), nullptr, nullptr);
    if (!is_on()) {
        for (uint32_t i = 0; i < kHits; ++i) show(i, nullptr);
        return;
    }
    const x87 grown = (x87(float(BeamTuning::range)) - range) * seconds * kGrows + range;
    range = float(grown);
    float length = float(grown);
    Seen seen(frame);
    seen.add(hero.get());
    struct Line { Vector from, to, normal; };
    const StackObject<Line> line;
    Vector *const from = &line->from, *const to = &line->to, *const normal = &line->normal;
    port::virtual_call<void>(hero.get(), 29, from);
    const StackMatrix aim;
    static_cast<IcemanCommands*>(hero->own_commands.get())->aim_in_world(aim.get());
    const Vector& ahead = aim.get()->row[2];
    put(to, {float(from->x + x87(ahead.x) * length), float(from->y + x87(ahead.y) * length), float(x87(from->z) + float(x87(ahead.z) * length)), 0});

    // The first thing on its way ends it, and gets ice from time to time.
    {
        const StackObject<Search> search;
        RayHits* const found = &search->hits;
        const uint32_t count = search->cast(*from, *to, frame);
        const RayHits::Hit* hit = nullptr;
        for (uint32_t i = 0; i < count && !hit; ++i)
            if (found->found.data.get()[i].what->kind != Collidable::Phantom) hit = &found->found.data.get()[i];
        if (hit) {
            const x87 part = hit->hit.distance;
            put(to, {float((x87(to->x) - from->x) * part + from->x), float((x87(to->y) - from->y) * part + from->y), float((x87(to->z) - from->z) * part + from->z), 0});
            length = float(x87(length) * hit->hit.distance);
            put(normal, hit->hit.normal);
            const auto is_far = [&] {
                const x87 x = x87(last_ice.x) - to->x, y = x87(last_ice.y) - to->y, z = x87(last_ice.z) - to->z;
                return zge::square_root(zge::absolute(float(z * z + y * y + x * x))) > float(BeamTuning::ice_distance);
            };
            if (since_ice > float(BeamTuning::ice_every) || is_far()) {
                since_ice = 0;
                put(&last_ice, *to);
                const auto is_icy = [&] {
                    frame.next_call(1);
                    const uint32_t group = object_behind(hit->what.get());
                    if (!group) return true;
                    frame.next_call(1);
                    const uint32_t properties = properties_of_group(group);
                    if (!properties) return true;
                    frame.next_call(3);
                    return !zge::has_property(properties, 1, kNeverIcy);
                };
                if (is_icy()) frame.inside(3, [&] { leave_ice(to, normal, &ahead); });
            }
        }
        found->end();
    }
    const auto place_picture = [](uint8_t* p, const Vector& place) {
        constexpr uint16_t kMoved = 0x200;
        put(&at<Vector>(p, 0x70), place);
        at<uint16_t>(p, 0x90) |= kMoved;
    };
    place_picture(picture.get(), *from);
    place_picture(target_picture.get(), *to);
    set_picture_direction(target_picture.get(), kEndPlace, normal);
    show(0, to);
    put(&at<Vector>(hero.get(), 0x1250), *to);

    // A sphere goes along it and gets wider. Its steps get longer, too: each one begins at the end of the last one, and has the whole way
    // from the start added.
    uint32_t shown = 1;
    if (length > 0) {
        struct Locals {                            // together, so that all of it fits into the frame
            Contacts contacts;
            Way way;
            Vector start, start_of_ray, place;
            HitPlace hit;
            AttackInfo attack;
            Damage damage;
        };
        const StackObject<Locals> locals;
        Contacts* const contacts = &locals->contacts;
        contacts->begin();
        contacts->table = kBeamContactsTable;
        Way* const way = &locals->way;
        way->most_overlap = way->start_distance = kTolerance;
        Vector *const start = &locals->start, *const start_of_ray = &locals->start_of_ray, *const place = &locals->place;
        put(start, *from);
        float done = 0;
        do {
            const x87 next = x87(done) + *beam_step;
            const x87 end = next < length ? next : x87(length);
            const float whole = float(end);
            way->to = {ahead.x * whole + start->x, ahead.y * whole + start->y, ahead.z * whole + start->z, 0 * whole + start->w};
            const float near = BeamTuning::radius_near;
            const x87 slope = (x87(float(BeamTuning::radius_far)) - near) / float(BeamTuning::range);
            const float radius_before = float(slope * done + near);
            const x87 radius_now = end * slope + near, radius = radius_before > radius_now ? x87(radius_before) : radius_now;
            at<float>(sphere.get(), 0xc) = radius > kLeastRadius ? float(radius) : kLeastRadius;
            frame.next_call(4);
            port::virtual_call<void>(phantom.get(), 12, start, way, contacts, 0u);
            if (contacts->found.count > 0) {
                frame.next_call(0);
                sort_contacts(contacts);
            }
            const uint32_t count = contacts->found.count > 0 ? uint32_t(contacts->found.count) : 0;
            for (uint32_t i = 0; i < count; ++i) {
                const ContactPoint& p = contacts->found.data.get()[i];
                put(place, p.place);
                frame.next_call(1);
                Entity* const e = guest::ptr<Entity>(entity_of(p.other.get()));
                if (!e || seen.has(e)) continue;
                frame.next_call(5);
                auto* const health = static_cast<Health*>(zge::dynamic_cast_to(e, kEntityType, kDamageableType));
                if (health) frame.next_call(0);
                if (!health || health->dead()) {
                    seen.add(e);
                    continue;
                }
                const x87 back = widest();
                const x87 x = place->x - x87(ahead.x) * back, y = x87(place->y) - float(x87(ahead.y) * back);
                const float z = float(x87(place->z) - float(x87(ahead.z) * back));
                put(start_of_ray, {float(x - ahead.x), float(y - ahead.y), float(x87(z) - ahead.z), 0});
                uint32_t free = 0;
                frame.inside(3, [&] { free = is_way_free(start_of_ray, place, e); });
                if (!free) continue;
                seen.add(e);
                {
                    HitPlace* const hit = &locals->hit;
                    *hit = {};
                    put(&hit->place, *place);
                    at(hit, 0x20) = guest::to_guest(p.other.get());
                    put(&hit->normal, p.normal);
                    hit->material = ~0u;
                    Damage* const damage = &locals->damage;
                    const float strength = float(hero->beam_factor() * float(BeamTuning::damage) * seconds);
                    frame.next_call(3);
                    make_damage(damage, strength, kIceDamage, guest::to_guest(hero.get()));
                    damage->hit = {guest::to_guest(hit)};
                    AttackInfo* const attack = &locals->attack;
                    frame.next_call(0);
                    make_attack_info(attack);
                    attack->attack_name = "iceman.icebeam"_id;
                    put(&attack->place, *place);
                    put(&attack->normal, p.normal);
                    damage->attack = {guest::to_guest(attack)};
                    attack->reaction = 0;
                    // The picture of a wound (0x5241e4) keeps two words from the stack that nobody has set: the memory of the list above, and
                    // the register ebx, which is the victim here, as make_damage() has saved it.
                    constexpr uint32_t kSavedVictim = -0x28u;
                    *frame.local<uint32_t>(kSavedVictim) = guest::to_guest(e);
                    frame.next_call(2);
                    port::virtual_call<void>(health, 0, damage, 0u);
                    frame.inside(3, [&] { hero->award(e, damage->amount, 0); });
                }
                show(shown, place);
                ++shown;
                ++victims;
            }
            *start = way->to;
            contacts->found.count = 0;
            contacts->nearest = 3.40282347e+38f;
            const x87 now = x87(done) + *beam_step;
            done = float(now);
            if (!(now < length)) break;
        } while (true);
        contacts->end();
    }
    for (; shown < kHits; ++shown) show(shown, nullptr);
}
} // namespace xmn::heroes
