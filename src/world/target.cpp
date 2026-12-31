#include "world/target.h"
#include "world/entity_life.h"
#include "zge/text.h"
#include "zge/model.h"

namespace xmn::world {
using zge::name_hash;
namespace {
namespace old = original;
void set_tables(Target* t) {
    t->table = old::kTargetTable;
    t->damage_interface = old::kTargetDamageTable;
    t->inner_table = old::kTargetInnerTable;
    t->watcher = old::kTargetWatcherTable;
}
}
Target* Target::create(const char* name, const void* source) {
    constexpr uint32_t kRoom = 0x4b0;                      // 8 bytes more than the class needs
    auto* const t = static_cast<Target*>(zge::operator_new(kRoom));
    return t ? construct(t, name, source) : nullptr;
}
Target* Target::construct(Target* t, const char* name, const void* source) {
    construct_anim_object(t, name, source);
    t->watcher = old::kNoTargetWatcherTable;
    old::join_targets(&t->watcher);
    set_tables(t);
    t->is_enabled = 1;
    HealthPools::construct(&t->pools, guest::to_guest(&t->damage_interface));
    t->middle_bone = 0;
    const addr from = guest::to_guest(t->entity()->unknown_11());
    t->is_enabled = from ? zge::has_property(from, 1, 0xa) : 1;
    t->call<const Vec*>(Place);
    find_middle_bone(t);
    middle_place(reinterpret_cast<AIEntity*>(t), &t->last_middle);
    t->velocity = {};
    register_pools(guest::to_guest(t->entity()->get_scene_object()), &t->pools);
    return t;
}
void Target::destruct(Target* t) {
    set_tables(t);
    HealthPools::destruct(&t->pools);
    t->watcher = old::kNoTargetWatcherTable;
    old::leave_targets(&t->watcher);
    destruct_anim_object(t);
}
Target* Target::destroy(Target* t, uint32_t with_memory) {
    destruct(t);
    if (with_memory & 1) zge::operator_delete(t);
    return t;
}
addr* destroy_targetable(addr* watcher, uint32_t with_memory) {
    *watcher = old::kNoTargetWatcherTable;
    old::leave_targets(watcher);
    if (with_memory & 1) zge::operator_delete(watcher);
    return watcher;
}
int Target::is_visible(Target* t) {
    const zge::GraphicObject* const object = t->entity()->object();
    if (port::virtual_call<int>(&t->damage_interface, 5)) return 0;
    return !object || old::is_shown(object);
}
void Target::aim_point(Target* t, Vec* to) {
    const addr from = t->call<addr>(Properties);
    const uint32_t bone = from ? zge::whole_property(from, 4, 8) : name_hash(0, text::kDefaultBone);
    if (bone) {
        const addr skeleton = old::skeleton_of(t->model());
        const zge::ModelInstance* const model = guest::ptr<zge::ModelInstance>(skeleton);
        const zge::ModelPart* const part = zge::find_part(model, bone);
        if (skeleton && part) {
            zge::point_of_bone(model, part, reinterpret_cast<const zge::Vector*>(&old::zero_place()), reinterpret_cast<zge::Vector*>(to), 0);
            return;
        }
    }
    if (const Vec* const at = t->call<const Vec*>(Place)) to->x = at->x, to->y = at->y, to->z = at->z;
    const Vec& above = old::middle_offset();
    to->x = above.x + to->x;
    to->y = above.y + to->y;
    to->z = above.z + to->z;
}
void Target::find_middle_bone(Target* t) {
    const addr from = t->call<addr>(Properties);
    const uint32_t name = from ? zge::whole_property(from, 4, 4) : name_hash(0, "torso");
    const addr skeleton = old::skeleton_of(t->model());
    if (name && skeleton) t->middle_bone = old::find_bone(skeleton, name);
}
int Target::message(Target* t, uint32_t name, void* data) {
    constexpr uint32_t kUpdate = 0, kUnknown1 = 1, kMiddle = 0x17b87cc, kWhatIsIt = 0x17b87cd, kDisable = 0xaf31f94, kIgnored = 0xbd25295, kEnable = 0xea31b54;
    const auto sound = [&](int on) {
        if (const Vec* const where = voice_place(t, t->voice_bone); t->sound.sound) old::start_sound(&t->sound, t->sound.sound, on, where, 0, 0, 1, 0, 0, 0, 0, 1, 0);
        return 1;
    };
    switch (name) {
    case kUpdate: port::call_at_depth(12); t->call<void>(Update, *static_cast<const float*>(data)); return 1;
    case kUnknown1:
    case kIgnored: return 1;
    case kMiddle: t->call<void>(MiddleOf, data); return 1;
    case kWhatIsIt: *static_cast<uint32_t*>(data) = 2; return 1;
    case name_hash(0, "Enable"): t->is_enabled = 1; return 1;
    case name_hash(0, "Disable"): t->is_enabled = 0; return 1;
    case kEnable: return t->call<int>(8, name_hash(0, "Enable"), data);
    case kDisable: return t->call<int>(8, name_hash(0, "Disable"), data);
    case name_hash(0, "ActivateSound"): return sound(1);
    case name_hash(0, "DeactivateSound"): return sound(0);
    default: return object_message(t, name, data);
    }
}
void Target::update(Target* t, float dt) {
    if (t->is_enabled && dt > 0) {
        Local<Vec> now;
        t->call<void>(MiddleOf, &*now);
        Vec &v = t->velocity, &last = t->last_middle;
        v.x = now->x - x87(last.x), v.y = now->y - x87(last.y), v.z = now->z - x87(last.z);
        const x87 per_second = 1 / x87(dt);
        v.x = per_second * v.x, v.y = per_second * v.y, v.z = per_second * v.z;
        last.x = now->x, last.y = now->y, last.z = now->z;
        port::virtual_call<void>(&t->pools, 10, dt);
    }
    update_own_sound(t, dt);
}
void Target::beaten(Target* t) {
    t->flags &= ~Animated;
    t->is_enabled = 0;
}
int Target::hurt(addr inner, const Damage* damage, HealthPools::Result* to) {
    Target* const t = guest::ptr<Target>(inner - offsetof(Target, damage_interface));
    port::call_at_depth(20);                               // both lead to effects that keep what is on the stack
    const int result = port::virtual_call<int>(&t->pools, 12, damage, to);
    if (result && port::virtual_call<int>(&t->damage_interface, 5)) {
        port::call_at_depth(12);
        t->call<void>(Beaten);
    }
    return result;
}

// ---- the radar
namespace { uint32_t index_of(const old::Radar* r, addr mark) { uint32_t i = 0; while (i < r->count && r->marks[i].value != mark) ++i; return i; } }
bool add_radar_mark(old::Radar* r, const addr* mark) {
    if (index_of(r, *mark) < r->count) return true;
    if (r->count >= std::size(r->marks)) return false;
    r->marks[r->count] = {*mark};
    ++r->count;
    r->is_sorted = 0;
    return true;
}
bool remove_radar_mark(old::Radar* r, const addr* mark) {
    const uint32_t at = index_of(r, *mark);
    if (at >= r->count) return false;
    r->marks[at] = r->marks[r->count - 1];
    --r->count;
    return true;
}
} // namespace xmn::world
