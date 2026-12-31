#include "heroes/teleport_smoke.h"
#include "zge/material.h"
#include "heroes/hero_parts.h"
#include "heroes/original.h"
#include "heroes/original_scenes.h"

namespace xmn::heroes {
using namespace original;
namespace {
using port::addr;
using Smoke = TeleportSmoke;
constexpr uint32_t kSmokes = 2, kMaterials = 4;
const float kOpaque = 255;
struct SmokeTuning {
    static constexpr Tuning<float> up{0x8c7c60}, ahead{0x8c7c78}, aside{0x8c7c90}, distortion_distance{0x8c7ca8}, follows{0x8c7cc0}, seconds_to_show{0x8c7cd8}, delay{0x8c7cf0};
};
constexpr const char* kParticles[] = {"ZPEDef_NightcrawlerBamf", "ZPEDef_NightcrawlerBamfB", "ZPEDef_NightcrawlerBamfC"};
constexpr const char* kBursts[] = {"ZPE_NightcrawlerBamfA01", "ZPE_NightcrawlerBamfA02", "ZPE_NightcrawlerBamfA03", "ZPE_NightcrawlerBamfA04", "ZPE_NightcrawlerBamfA05", "ZPE_NightcrawlerBamfA06"};

// Arrays have their length in front of them.
template <class T> Ptr<T> make_array_of(uint32_t count) {
    auto* const room = static_cast<uint32_t*>(zge::operator_new(4 + count * sizeof(T)));
    *room = count;
    auto* const all = reinterpret_cast<T*>(room + 1);
    for (uint32_t i = 0; i < count; ++i) all[i].create();
    return keep(all);
}
template <class T> uint32_t length_of(const T* all) { return guest::ref<uint32_t>(guest::to_guest(all) - 4); }
void put(Vector* to, const Vector& v) {
    to->x = v.x;
    to->y = v.y;
    to->z = v.z;
}
struct Direction { float x, y; x87 z; };           // the third number is not rounded in between
Direction direction_of(const Vector& v, x87 exact_z) {
    const x87 length = zge::square_root(exact_z * v.z + x87(v.y) * v.y + x87(v.x) * v.x);
    if (length == 0) {
        Vector to{};
        const Vector one{1, 1, 1, 1};
        zge::normalize(&to, &one);
        return {to.x, to.y, to.z};
    }
    static const float kOne = 1;
    const x87 part = kOne / length;
    return {float(part * v.x), float(part * v.y), part * v.z};
}
Direction direction_of(const Vector& v) { return direction_of(v, v.z); }
void add(Vector* to, const Direction& d, float distance) {
    to->x = float(x87(d.x) * distance + to->x);
    to->y = float(x87(d.y) * distance + to->y);
    to->z = float(x87(float(d.z * distance)) + to->z);
}
void set_material_opacity(uint32_t opacity) {
    for (uint32_t i = 0; i < kMaterials; ++i) zge::set_material_opacity(guest::ptr<zge::Material>((*nightcrawler_materials)[i]), 0, 1, uint32_t(int32_t(opacity)));
}
Director* start_scene_named(uint32_t name, Hero* at) {
    const void* const definition = find_director(name);
    if (!definition) return nullptr;
    Director* const made = new_free_director(definition);
    if (at) made->model = at->model();
    made->is_kept = 0;
    made->start();
    return made;
}
void play_smoke_event(Hero* h, uint32_t name, uint32_t picture) { effects_of(h)->play_event(name, h->model(), guest::ptr<Ptr<uint8_t>>(picture), 0); }
}

Ptr<ParticleEffect> make_teleport_bursts() {
    const Ptr<ParticleEffect> bursts = make_array_of<ParticleEffect>(std::size(kBursts));
    for (uint32_t i = 0; i < std::size(kBursts); ++i) {
        ParticleEffect& b = bursts.get()[i];
        b.load(zge::name_hash(0, kBursts[i]), nullptr);
        b.show(1);
        b.set_count(0);
    }
    return bursts;
}
void delete_particles(const Ptr<ParticleEffect>& all) {
    if (!all) return;
    if (length_of(all.get())) port::virtual_call<void>(all.get(), 0, 3u);
    else zge::operator_delete(guest::ptr<void>(guest::to_guest(all.get()) - 4));
}
TeleportSmoke* TeleportSmoke::create() {
    flags = 0;
    time = 0;
    particles = bursts = {};
    distortion = material = 0;
    set_only_14 = 1;
    hero = {};
    particles = make_array_of<ParticleEffect>(std::size(kParticles));
    for (uint32_t i = 0; i < std::size(kParticles); ++i) particles.get()[i].load_definition(zge::name_hash(0, kParticles[i]), nullptr, 1);
    bursts = make_teleport_bursts();
    if (const uint32_t mesh = find_mesh("PropDef_BamfDistort"_id)) {
        distortion = make_mesh_node(mesh, 5);
        if (distortion) {
            show_node(distortion, 0, 1);
            enable_node(distortion, 0, 1);
        }
        material = colour_of_material(materials(parts_of_mesh(first_part(mesh_data(mesh, 0), 0)), 0), 0x8aef5d4);
    }
    return this;
}
void TeleportSmoke::destroy() {
    delete_particles(particles);
    delete_particles(bursts);
    if (distortion) destroy_node(distortion, 1);
}
void* TeleportSmoke::release_smoke(uint8_t how) {
    if (!(how & 2)) {
        destroy();
        if (how & 1) zge::operator_delete(this);
        return this;
    }
    void* const room = guest::ptr<void>(guest::to_guest(this) - 4);
    for (uint32_t i = length_of(this); i--;) this[i].destroy();
    if (how & 1) zge::operator_delete(room);
    return room;
}
// The older way: the particles start at `m`, which becomes the place of the hero, a little ahead of him, aside and up.
void TeleportSmoke::stand_at(Hero* h, Matrix& m) {
    flags |= Follows;
    hero = {guest::to_guest(static_cast<Entity*>(h))};
    time = 0;
    set_only_14 = 1;
    h->read_orientation(&m);
    Vector& place = m.row[3];
    if (const Vector* const at = h->position()) put(&place, *at);
    add(&place, direction_of(m.row[2]), SmokeTuning::ahead);
    add(&place, direction_of(m.row[0]), SmokeTuning::aside);
    const Direction up = direction_of(m.row[1]);
    const float height = SmokeTuning::up;
    put(&place, {float(x87(float(x87(up.x) * height)) + place.x), float(x87(float(x87(up.y) * height)) + place.y), float(x87(float(up.z * height)) + place.z), 0});
}
// Where he comes back: the three particles once more, and six bursts.
void TeleportSmoke::end_particles(Hero* h) {
    const StackMatrix axes;
    stand_at(h, *axes.get());
    for (uint32_t i = 0; i < std::size(kParticles); ++i) particles.get()[i].start_at(axes.get(), 1);
    for (uint32_t i = 0; i < std::size(kBursts); ++i) bursts.get()[i].start_again(1);
}
// The particles of the older way: where he stands, and the distorting picture between him and the camera.
void TeleportSmoke::start_particles(Hero* h) {
    const StackMatrix axes;
    Matrix& m = *axes.get();
    stand_at(h, m);
    Vector& place = m.row[3];
    if (!distortion) return;
    show_node(distortion, 1, 1);
    Vector eye{};
    if (const Vector* const at = reinterpret_cast<Entity*>(the_camera())->position()) put(&eye, *at);
    const x87 far = x87(eye.z) - place.z;
    const Direction d = direction_of({float(x87(eye.x) - place.x), float(x87(eye.y) - place.y), float(far), 0}, far);
    const StackObject<Vector> towards;
    put(towards.get(), {d.x, d.y, float(d.z), 0});
    Vector there = place;
    matrix_along(&m, towards.get());
    add(&there, {towards->x, towards->y, towards->z}, SmokeTuning::distortion_distance);
    put(&place, there);
    set_node_matrix(distortion, &m);
    restart_changes_of(distortion);
}
void TeleportSmoke::update(float seconds) {
    if (!(flags & Follows)) return;
    const StackMatrix axes;
    Matrix& m = *axes.get();
    hero->read_orientation(&m);
    Vector& place = m.row[3];
    if (const Vector* const at = hero->position()) put(&place, *at);
    add(&place, direction_of(m.row[2]), SmokeTuning::ahead);
    add(&place, direction_of(m.row[0]), SmokeTuning::aside);
    const Direction up = direction_of(m.row[1]);
    const float height = SmokeTuning::up;
    put(&place, {float(x87(float(x87(up.x) * height)) + place.x), float(x87(float(x87(up.y) * height)) + place.y), float(x87(float(up.z * height)) + place.z), 0});
    for (uint32_t i = 0; i < std::size(kParticles); ++i) particles.get()[i].move(&m);
    if (kind == Combat && !(flags & HasParticles)) show_node(distortion, 0, 1);
    else if (distortion) {                         // between him and the camera
        show_node(distortion, 1, 1);
        Vector eye{};
        if (const Vector* const at = reinterpret_cast<Entity*>(the_camera())->position()) put(&eye, *at);
        const x87 far = x87(eye.z) - place.z;
        const Direction d = direction_of({float(x87(eye.x) - place.x), float(x87(eye.y) - place.y), float(far), 0}, far);
        const StackObject<Vector> towards;
        put(towards.get(), {d.x, d.y, float(d.z), 0});
        Vector there = place;
        matrix_along(&m, towards.get());           // makes it a unit vector once more
        add(&there, {towards->x, towards->y, towards->z}, SmokeTuning::distortion_distance);
        put(&place, there);
        set_node_matrix(distortion, &m);
    }
    time = float(x87(seconds) + time);
    if (!(time < SmokeTuning::follows)) flags &= ~uint32_t(Follows);
}

void make_teleport_smoke() {
    *current_smoke_index = 0;
    *teleport_smokes = make_array_of<Smoke>(kSmokes);
    *smoke_uses_voice = 0;
    constexpr uint32_t kNames[kMaterials] = {0x50a74, 0x50a772, 0x50a773, 0x50a774};
    for (uint32_t i = 0; i < kMaterials; ++i) (*nightcrawler_materials)[i] = find_material(kNames[i], 0);
}
void destroy_teleport_smoke() {
    if (Smoke* const all = teleport_smokes->get()) all->release_smoke(3);
    *teleport_smokes = {};
}
void update_teleport_smoke(float seconds) {
    Smoke* const all = teleport_smokes->get();
    if (!all) return;
    for (uint32_t i = 0; i < kSmokes; ++i) all[i].update(seconds);
    // He becomes visible again.
    const x87 now = x87(*time_since_appearing) + seconds;
    *time_since_appearing = float(now);
    const float delay = SmokeTuning::delay;
    if (now < delay) return;
    *time_since_appearing = delay;
    for (uint32_t i = 0; i < kMaterials; ++i) if (!(*nightcrawler_materials)[i]) return;
    float& opacity = *nightcrawler_opacity;
    if (opacity == kOpaque) return;
    const x87 more = x87(seconds) / float(SmokeTuning::seconds_to_show) * kOpaque + opacity;
    opacity = float(more);
    if (!(more < kOpaque)) opacity = kOpaque;
    set_material_opacity(uint32_t(int32_t(opacity)));
}
void vanish(Hero* h, uint32_t particles, uint32_t screen, uint32_t kind) {
    if (!*smoke_uses_voice && effects_of(h) && effects_of(h)->find_event("TeleBamfEnter"_id)) *smoke_uses_voice = 1;
    if (kind == Smoke::Third) {
        *current_smoke = {};
        if (!*smoke_uses_voice) start_scene_named(0x3e70924, h);
        return;
    }
    if (kind > Smoke::Third) return;
    *nightcrawler_opacity = 0;
    if ((*nightcrawler_materials)[0] && (*nightcrawler_materials)[1]) set_material_opacity(0);
    uint32_t& index = *current_smoke_index;
    Smoke& smoke = teleport_smokes->get()[index];
    if (++index >= kSmokes) index = 0;
    if (*smoke_uses_voice) {
        smoke.picture = {};
        play_smoke_event(h, kind == Smoke::Teleport ? "TeleBamfEnter"_id : "CombatBamfEnter"_id, guest::to_guest(&smoke.picture));
        smoke.kind = kind;
        smoke.flags = (smoke.flags & Smoke::Follows) | Smoke::HasParticles | Smoke::FillsScreen;
    } else {
        if (particles) {
            smoke.start_particles(h);
            smoke.flags |= Smoke::HasParticles;
        }
        if (screen) {
            start_scene_named("Bamf_FullScreenExecute"_id, nullptr);
            smoke.flags = (smoke.flags & (Smoke::Follows | Smoke::HasParticles)) | Smoke::FillsScreen;
        }
        smoke.kind = kind;
    }
    *current_smoke = keep(&smoke);
}
void appear(Hero* h) {
    if (*smoke_uses_voice) {
        Smoke& smoke = **current_smoke;
        if (smoke.picture) {
            stop_effect(guest::to_guest(smoke.picture.get()));
            smoke.picture = {};
        }
        if (smoke.kind <= Smoke::Combat) play_smoke_event(h, smoke.kind == Smoke::Teleport ? "TeleBamfExit"_id : "CombatBamfExit"_id, 0);
        (*current_smoke)->flags &= Smoke::Follows;
        return;
    }
    Smoke* const smoke = current_smoke->get();
    if (!smoke || smoke->kind > Smoke::Combat) return;
    *time_since_appearing = 0;
    smoke->end_particles(h);
    if (smoke->flags & ~uint32_t(Smoke::Follows | Smoke::HasParticles)) start_scene_named("Bamf_FullScreenStop"_id, nullptr);
    smoke->flags &= Smoke::Follows;
}
} // namespace xmn::heroes
