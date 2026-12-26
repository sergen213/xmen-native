#include "heroes/lightning.h"
#include "heroes/original.h"
#include "heroes/original_scenes.h"
#include "port/frame.h"
#include <cstdio>

namespace xmn::heroes {
using namespace original;
namespace {
using port::addr;
const float kHalf = 0.5f;
enum Mode : uint32_t { Prepares = 2, Strikes = 3, Ends = 4 }; // of the darkness around it
struct StormTuning {
    static constexpr Tuning<uint32_t> bolts_9{0x8d0e60}, bolts{0x8d0e48};
    static constexpr Tuning<float> charge{0x8d0de8}, cost{0x8d0e00}, charge_9{0x8d0e18}, cost_9{0x8d0e30}, single{0x8d0e78}, many{0x8d0e90}, single_9{0x8d0ea8}, many_9{0x8d0ec0}, delay{0x8d0f08};
};
void put(Vector* to, const Vector& v) {
    to->x = v.x;
    to->y = v.y;
    to->z = v.z;
}
void set_mode(uint32_t mode) {
    *storm_mode = mode;
    if (mode != Ends) *storm_mode_time = *storm_mode_part = 0;
}
bool is_busy() { return *storm_mode == Prepares || *storm_mode == Strikes; }
void start_at_locator(uint32_t name) {
    const void* const definition = find_director(name);
    Entity* const locator = storm_locator->get();
    if (!definition || !locator) return;
    Director* const made = new_free_director(definition);
    made->unknown_3c = 0;
    made->model = locator->model();
    made->start();
}
constexpr uint16_t kPlaced = 0x200;
template <class T> T& at(void* object, uint32_t offset) { return guest::ref<T>(guest::to_guest(object) + offset); }
void place_picture(void* picture_or_request, const Vector& v) {
    put(&at<Vector>(picture_or_request, 0x70), v);
    at<uint16_t>(picture_or_request, 0x90) |= kPlaced;
}
uint8_t* new_picture(const char* name, const Vector* place) {
    const StackObject<PictureRequest> r;
    with_text(name, [&](const char* text) { request_free_picture(r.get(), guest::to_guest(text), 0); });
    if (place) place_picture(r.get(), *place);
    uint8_t* const p = make_picture(r.get());
    r->table = kPictureRequestTable;
    if (uint32_t* const more = r->unknown_88.get()) port::virtual_call<void>(more, 0, 1u);
    return p;
}
void drop_picture(Ptr<uint8_t>* p) {               // it lasts as long as somebody counts it
    if (!*p) return;
    --at<uint32_t>(p->get(), 0x10c);
    forget_picture(p);
}
float length_between(const Vector& from, const Vector& to) {
    const x87 x = x87(to.x) - from.x, y = x87(to.y) - from.y, z = x87(to.z) - from.z;
    return float(zge::square_root(z * z + y * y + x * x));
}
}

// ---- Storm's lightning ----------------------------------------------------------------------------------------------------------------
StormLightning* StormLightning::create() {
    constexpr uint32_t kMission9 = 9;
    table = kStormLightningTable;
    sounds = bolt = 0;
    more_targets = 0;
    target = storm = {};
    has_target = is_ordered = 0;
    since_bolt = unknown_30 = charge = 0;
    for (uint32_t i = 0; i < kBolts; ++i) ends[i] = strips[i] = {};
    const bool other = *level_number == kMission9;
    bolts = other ? StormTuning::bolts_9 : StormTuning::bolts;
    damage = other ? StormTuning::single_9 : StormTuning::single;
    damage_of_many = other ? StormTuning::many_9 : StormTuning::many;
    seconds_to_charge = other ? StormTuning::charge_9 : StormTuning::charge;
    cost = other ? StormTuning::cost_9 : StormTuning::cost;
    return this;
}
void StormLightning::destroy() {
    table = kStormLightningTable;
    for (uint32_t i = 0; i < kBolts; ++i) {
        drop_picture(&ends[i]);
        drop_picture(&strips[i]);
    }
    if (target) remove_entity_listener(target.get(), guest::to_guest(this));
    for (uint32_t i = kBolts; i--;) forget_picture(&strips[i]);
    for (uint32_t i = kBolts; i--;) forget_picture(&ends[i]);
    table = kEntityListenerTable;
}
StormLightning* StormLightning::release_lightning(uint8_t frees) {
    destroy();
    if (frees & 1) zge::operator_delete(this);
    return this;
}
void make_storm_lightning() {
    auto* const made = static_cast<StormLightning*>(zge::operator_new(sizeof(StormLightning)));
    *storm_lightning = keep(made ? made->create() : nullptr);
}
void destroy_storm_lightning() {
    if (StormLightning* const l = storm_lightning->get()) port::virtual_call<void>(l, 0, 1u);
    *storm_lightning = {};
}
void StormLightning::forget_target(uint32_t) { target = {}; }
void StormLightning::choose_place(Vector* to, Entity* near) {
    static const float kRadius = 20;
    const StackObject<Vector> middle;
    if (const Vector* const v = near->position()) put(middle.get(), *v);
    random_place_around(to, middle.get(), kRadius);
    to->y = middle->y;
}
void StormLightning::strike(Entity* storm_, uint32_t, uint32_t) {
    if (is_busy() || bolt || charge < cost) return;
    set_mode(Prepares);
    is_ordered = 0;
    storm = keep(storm_);
    since_bolt = unknown_30 = unknown_34 = 0;
    bolt = 1;
    if (target) remove_entity_listener(target.get(), guest::to_guest(this));
    target = {};
    has_target = 0;
}
void StormLightning::strike_at(Entity* storm_, uint32_t, Entity* target_) {
    if (is_busy() || bolt) return;
    set_mode(Prepares);
    if (!target_) return;
    middle_of(target_, &place);
    if (find_director("Target_Lighting"_id) && *storm_locator) {
        (*storm_locator)->set_position(&place);
        start_at_locator("Target_Lighting"_id);
    }
    storm = keep(storm_);
    is_ordered = 1;
    since_bolt = unknown_30 = unknown_34 = 0;
    bolt = 1;
    if (target) remove_entity_listener(target.get(), guest::to_guest(this));
    target = keep(target_);
    add_entity_listener(target_, guest::to_guest(this));
    has_target = 1;
}
void StormLightning::hurt(const Vector* at_, Entity* attacker) {
    constexpr uint32_t kLightning = 8;
    static const double kSquare = 0.75;
    static const float kOne = 1;
    void* const victim = target ? dynamic_cast_(target.get(), 0, kEntityType, kDamageableType, 0) : nullptr;
    if (!victim) return;
    const StackObject<Damage> d;
    const StackObject<AttackInfo> attack;
    const StackObject<HitPlace> hit;
    d->amount = more_targets > 0 ? damage_of_many : damage;
    d->kind = kLightning;
    d->attacker = {guest::to_guest(attacker)};
    d->attack = {guest::to_guest(attack.get())};
    d->hit = {guest::to_guest(hit.get())};
    attack->impact_sound = {kIdleText};
    attack->unknown_40 = 1;
    attack->reaction = "HeavyFinish"_id;
    attack->unknown_4c = "LightningStrike"_id;
    put(&hit->place, *at_);
    hit->material = ~0u;
    // The original takes a direction that it has never set, and this one when that is too short. As numbers its garbage is next to nothing.
    const x87 half = kOne / zge::square_root(kSquare) * kHalf;
    const float part = float(half);
    put(&hit->unknown_30, {part, part, part, 0});
    const float push = float(x87(part) * d->amount);
    put(&hit->direction, {push, push, push, 0});
    port::virtual_call<void>(victim, 0, d.get(), 0u);
}
void StormLightning::update(float seconds) {
    static const float kPercent = 100, kFull = 1;
    constexpr uint32_t kShowsPower[] = {9, 5};
    const float power = float(x87(charge) / seconds_to_charge);
    if (*level_number == kShowsPower[0] || *level_number == kShowsPower[1]) show_storm_power(float(x87(power) * kPercent));
    if (!bolt) {
        if (!is_busy() && charge < seconds_to_charge) charge = float(x87(seconds) + charge);
        if (charge > seconds_to_charge) charge = seconds_to_charge;
        *storm_is_ready = 1;
        return;
    }
    const x87 since = x87(seconds) + since_bolt;
    since_bolt = float(since);
    const float delay = StormTuning::delay;
    if (since < delay) {
        if (!(delay - since < kHalf) || !*storm_is_ready) return;
        set_mode(Strikes);
        since_bolt = delay;
        *storm_is_ready = 0;
        unknown_34 = 0;
        if (is_ordered != 1) {
            if (power < kFull) charge = float(x87(charge) - cost);
            else {
                more_targets = int32_t(bolts);
                charge = 0;
            }
        }
    }
    // Where it strikes: at those whom Storm can reach, the last ones first.
    if (target) {
        if (const Vector* const v = target->position()) put(&place, *v);
    } else if (!has_target) {
        *chooser_of_targets() = guest::to_guest(storm.get());
        fill_target_list(chooser_of_targets());
        uint8_t* const list = reinterpret_cast<uint8_t*>(chooser_of_targets()) + 8;
        if (const int32_t count = port::virtual_call<int32_t>(list, 12)) {
            const int32_t which = more_targets >= count ? 0 : more_targets ? count - more_targets - 1 : count > 1 ? 1 : 0;
            target = keep(port::virtual_call<Entity*>(reinterpret_cast<uint8_t*>(chooser_of_targets()) + 8, 17, which));
            if (target) add_entity_listener(target.get(), guest::to_guest(this));
        }
        Entity* const hero = the_hero();
        if (target && target.get() != hero) middle_of(target.get(), &place);
        else choose_place(&place, storm.get());
        has_target = 1;
    }
    for (uint32_t i = 0; i < 3; ++i) next_random();  // for values that nobody uses any more
    static const float kAside = 1.10000002f, kAbove = 5.5999999f;
    Vector from{};
    if (!is_ordered) from = {float(x87(place.x) - kAside), float(x87(place.y) - kAbove), float(x87(place.z) - kAside), 0};
    else if (const Vector* const v = storm->position()) put(&from, *v);
    if (++bolt == 2) {
        hurt(&place, storm.get());
        start_at_locator(0x9ace33b);
    }
    if (bolt < bolts) {
        Ptr<uint8_t>&end = ends[bolt - 1], &strip = strips[bolt - 1];
        for (Ptr<uint8_t>* const p : {&end, &strip}) {
            if (!*p) continue;
            stop_effect(guest::to_guest(p->get()));
            forget_picture(p);
        }
        keep_picture(&end, new_picture("StormVFXTarget", &place));
        keep_picture(&strip, new_picture("StormVFXLightning", &from));
        if (!end || !strip) return;
        join_pictures(strip.get(), end.get());
        const StackObject<Vector> heard;
        *heard = place;
        if (sounds) play_voice(guest::ptr<Voice>(sounds + 0x14), guest::to_guest(heard.get()), 0, 0, 1);
        return;
    }
    if (more_targets) {
        --more_targets;
        unknown_30 = unknown_34 = 0;
        bolt = 1;
        if (target) remove_entity_listener(target.get(), guest::to_guest(this));
        target = {};
        has_target = 0;
        return;
    }
    unknown_34 = float(x87(seconds) + unknown_34);
    if (is_ordered == 1) set_mode(Ends);
    bolt = 0;
    more_targets = 0;
    has_target = 0;
}

// ---- electric arcs -------------------------------------------------------------------------------------------------------------------
ElectricArc* ElectricArc::create(uint32_t index_, const Vector* from_, const Vector* to_, uint8_t* sounds_) {
    for (PlayingSlot& s : slots) make_slot(guest::to_guest(&s));
    flags &= 0xfe;
    sounds = end = strip = {};
    unknown_40 = 0;
    index = index_;
    from = *from_;
    to = *to_;
    middle = {float((x87(to.x) + from.x) * kHalf), float((x87(to.y) + from.y) * kHalf), float((x87(to.z) + from.z) * kHalf), length_between(from, to)};
    sounds = keep(sounds_);
    if (sounds) update_steps(guest::to_guest(this), guest::to_guest(sounds.get()), 1, &from, 0, 1, 1, 0, 0, 0, 0, 1, 0);
    keep_picture(&end, new_picture("NuclearB_Trap_Target", nullptr));
    keep_picture(&strip, new_picture("NuclearB_Trap_Lightning", nullptr));
    if (!end || !strip) return this;
    join_pictures(strip.get(), end.get());
    place_picture(end.get(), to);
    place_picture(strip.get(), from);
    show_picture(end.get(), 0);
    show_picture(strip.get(), 0);
    return this;
}
void ElectricArc::destroy() {
    if (sounds) update_steps(guest::to_guest(this), guest::to_guest(sounds.get()), 0, &to, 0, 1, 1, 0, 0, 0, 0, 1, 0);
    drop_picture(&end);
    drop_picture(&strip);
    forget_picture(&strip);
    forget_picture(&end);
    destroy_slot(guest::to_guest(&slots[1]));
    destroy_slot(guest::to_guest(&slots[0]));
}
namespace {
constexpr float kLengths[] = {16, 17, 18, 17, 16};
Vector turned(const Matrix& m, const Vector& v) {
    const auto sum = [&](float a, float b, float c) { return float(x87(c) * v.z + x87(b) * v.y + x87(a) * v.x); };
    return {sum(m.row[0].x, m.row[1].x, m.row[2].x), sum(m.row[0].y, m.row[1].y, m.row[2].y), sum(m.row[0].z, m.row[1].z, m.row[2].z), 0};
}
const Matrix& matrix_of(const uint8_t* node) { return guest::ref<Matrix>(guest::to_guest(node) + 0x60); }
}
uint8_t ElectricArc::update(float seconds, const Vector* camera, const void* view) {
    static const float kFar = 19600;                // squared
    const x87 x = x87(camera->x) - from.x, y = x87(camera->y) - from.y, z = x87(camera->z) - from.z;
    const auto hide = [&] {
        if (end) show_picture(end.get(), 0);
        if (strip) show_picture(strip.get(), 0);
    };
    if (z * z + y * y + x * x > kFar) {
        hide();
        unknown_1c = 0;
        unknown_40 = 0;
        return 0;
    }
    if (sounds) update_pair(guest::to_guest(this), guest::to_guest(sounds.get()), seconds, &from, 0);
    if (is_out_of_view(view, &middle) == 1) {
        hide();
        return 1;
    }
    if (node) {
        const Matrix& m = matrix_of(node.get());
        from = m.row[3];
        const Vector way = turned(m, {kLengths[index % std::size(kLengths)], 0, 0, 0});
        put(&to, {float(x87(way.x) + from.x), float(x87(way.y) + from.y), float(x87(way.z) + from.z), 0});
        middle = {float((x87(to.x) + from.x) * kHalf), float((x87(from.y) + to.y) * kHalf), float((x87(from.z) + to.z) * kHalf), length_between(from, to)};
    }
    if (end && strip) {
        if (!is_picture_shown(end.get())) show_picture(end.get(), 1);
        if (!is_picture_shown(strip.get())) show_picture(strip.get(), 1);
        place_picture(end.get(), from);
        place_picture(strip.get(), to);
    }
    const StackObject<Vector> heard;
    *heard = from;
    if (sounds) play_voice(reinterpret_cast<Voice*>(sounds.get() + 0x14), guest::to_guest(heard.get()), 0, 0, 1);
    return 1;
}
void destroy_electric_arcs() {
    constexpr uint32_t kReactor = 23;
    if (*level_number != kReactor) return;
    for (uint32_t i = 0; i < *electric_arc_count; ++i) {
        ElectricArc* const a = (*electric_arcs)[i].get();
        if (!a) continue;
        a->destroy();
        zge::operator_delete(a);
    }
    *electric_arc_count = 0;
}
void make_electric_arcs() {
    constexpr uint32_t kReactor = 23, kElectricNodes = 195, kRockNodes = 65, kMovingNodes = 110, kColumns = 5, kDefaultSounds = 0x41ce765;
    static const float kReach = 30;
    const auto sounds_named = [](uint32_t name) { return static_cast<uint8_t*>(dynamic_cast_(guest::ptr<void>(find_sounds(kSoundLibrary, name)), 0, kSoundsType, kArcSoundsType, 0)); };
    *arc_sounds = keep(sounds_named(kDefaultSounds));
    if (*level_number != kReactor) return;
    *electric_arc_count = 0;
    const auto add = [&](const Vector* from, const Vector* to, uint32_t name, uint8_t* node) {
        uint8_t* s = sounds_named(name);
        if (!s) s = arc_sounds->get();
        auto* a = static_cast<ElectricArc*>(zge::operator_new(sizeof(ElectricArc)));
        if (a) a->create(*electric_arc_count, from, to, s);
        (*electric_arcs)[*electric_arc_count] = keep(a);
        a->node = keep(node);
        ++*electric_arc_count;
    };
    const auto name_of = [](const char* kind, uint32_t i) {
        char text[64];
        std::snprintf(text, sizeof text, "%s%c%02u", kind, int('A' + i % kColumns), i / kColumns + 1);
        return zge::name_hash(0, text);
    };
    for (uint32_t i = 0; i < kElectricNodes; ++i) { // from a node to the nearest wall in front of it
        const uint32_t name = name_of("Prop_ElecNode", i);
        uint8_t* const node = guest::ptr<uint8_t>(find_node(name));
        if (!node) continue;
        const Matrix& m = matrix_of(node);
        const StackObject<Vector> from, to;
        *from = m.row[3];
        const Vector way = turned(m, {0, 0, kReach, 0});
        const Vector end{float(x87(from->x) + way.x), float(x87(from->y) + way.y), float(x87(from->z) + way.z), 0};
        const StackObject<Ray> ray;
        const StackObject<RayHits> hits;
        make_ray_hits(hits.get());
        put(&ray->from, *from);
        put(&ray->to, end);
        cast_ray(physics(), ray.get(), hits.get());
        // The original copies what it has found before it looks at it. Havok's memory remembers that.
        PhysicsArray<RayHits::Hit> copy{{}, hits->found.count, PhysicsArray<RayHits::Hit>::kBorrowed};
        if (copy.count > 0) {
            copy.room = uint32_t(copy.count);
            copy.data = {guest::to_guest(allocate_physics(copy.room * sizeof(RayHits::Hit), kOfArrays))};
        }
        for (int32_t k = 0; k < copy.count; ++k) {
            const RayHits::Hit& h = hits->found.data.get()[k];
            copy.data.get()[k].hit = h.hit;
            copy.data.get()[k].what = h.what;
        }
        float nearest = 3.40282347e+38f;
        for (int32_t k = 0; k < copy.count; ++k) {
            const RayHits::Hit& h = copy.data.get()[k];
            const addr body = body_of(h.what.get());
            void* const owner = body ? owner_of_body(body) : nullptr;
            const uint32_t group = owner ? port::virtual_call<uint32_t>(owner, 1) : 0;
            if (!group || entity_of_group(group)) continue;
            const float part = h.hit.distance;
            const float x = float((x87(end.x) - from->x) * part), y = float((x87(end.y) - from->y) * part), z = float((x87(end.z) - from->z) * part);
            const x87 distance = zge::square_root(x87(x) * x + x87(z) * z + x87(y) * y);
            if (!(distance < nearest)) continue;
            put(to.get(), {float(x87(x) + from->x), float(x87(y) + from->y), float(x87(z) + from->z), 0});
            nearest = float(distance);
        }
        add(from.get(), to.get(), name, nullptr);
        free_array(copy);
        hits->end();
    }
    for (uint32_t i = 0; i < kMovingNodes; ++i) {
        const uint32_t name = i < kRockNodes ? name_of("Prop_RockNode", i) : name_of("Prop_RotNode", i - kRockNodes);
        uint8_t* const node = guest::ptr<uint8_t>(find_node(name));
        if (!node) continue;
        const Matrix& m = matrix_of(node);
        const StackObject<Vector> from, to;
        *from = m.row[3];
        const Vector way = turned(m, {kLengths[i % kColumns], 0, 0, 0});
        put(to.get(), {float(x87(from->x) + way.x), float(x87(from->y) + way.y), float(x87(from->z) + way.z), 0});
        add(from.get(), to.get(), name, node);
    }
}
} // namespace xmn::heroes
