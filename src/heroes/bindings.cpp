#include "heroes/bindings.h"
#include "heroes/critical_strikes.h"
#include "heroes/effects.h"
#include "heroes/hero_body.h"
#include "heroes/projectiles.h"
#include "heroes/teleport_smoke.h"
#include "heroes/iceman.h"
#include "heroes/iceman_commands.h"
#include "heroes/lightning.h"
#include "heroes/levels.h"
#include "heroes/nightcrawler.h"
#include "heroes/hero_parts.h"
#include "heroes/original.h"
#include "heroes/original_scenes.h"
#include "heroes/scene_files.h"
#include "heroes/targets.h"
#include "zge/memory.h"
#include "zge/bind.h"

namespace xmn::heroes {
namespace {
using port::At;
using port::addr;
using port::function;
using port::method;

// What every level has once: a mission object, the functions that the table of levels calls at its start and end, and three functions
// that the scripts of the level call.
template <addr Object> Mission* level() { return guest::ref<Ptr<Mission>>(Object).get(); }
// Everything that a level does happens inside these calls, so the stack is as deep there as in the original.
template <addr Object> void begin() { port::call_at_depth(0); port::virtual_call<void>(level<Object>(), 1); }
template <addr Object> void end() { port::call_at_depth(0); port::virtual_call<void>(level<Object>(), 2); }
template <addr Object> uint32_t update(uint32_t, addr seconds) { port::call_at_depth(8); original::update_mission(level<Object>(), seconds); return 1; }
template <addr Object> uint32_t reset(uint32_t, uint32_t) { port::call_at_depth(4); original::reset_mission(level<Object>()); return 1; }
template <addr Object> uint32_t call_by_name(const uint32_t* function, addr data) {
    port::call_at_depth(16);
    original::send_event(level<Object>(), uint32_t(Event::Call), *function, data);
    return 1;
}
template <addr Update, addr Reset> void start(Mission* m) {
    original::start_mission(m);
    original::provide_update(m, Update);
    original::provide_reset(m, Reset);
}
template <addr CallByName> void provide(Mission*, void* function) { original::set_code(function, CallByName); }
template <class Level> uint32_t event(Level* m, int32_t state, uint32_t event, uint32_t name, addr data) { return m->on(state, {Event(event), name, data}); }

// Small functions of the virtual tables of the heroes, and of their part that takes damage.
template <uint32_t Bone> void bone_place_of(Entity* e, Vector* to) { read_bone_place(e, Bone, to); }
template <uint32_t Bone> void bone_matrix_of(Entity* e, Matrix* to) { read_bone_matrix(e, Bone, to); }
uint32_t flag_1(Hero* h, uint32_t, uint32_t) { return h->flags & Hero::Unknown1; }
void set_flag_1(Hero* h, uint32_t on) { h->flags ^= (h->flags ^ on) & Hero::Unknown1; }
uint8_t* body_of(Hero* h) { return h->body.get(); }
x87 maximum_health(Health* h, uint32_t) { // of Wolverine
    auto* const w = guest::ptr<Wolverine>(guest::to_guest(h) - offsetof(Hero, health));
    const float whole = float(w->value_of_upgrade(0));
    return w->difficulty_factor(original::options()->difficulty) * whole;
}
x87 healable_of(Wolverine* w, uint32_t) { return w->healable; }
void set_healable_of(Wolverine* w, float value) { w->healable = value; }
uint32_t is_stance_1(Wolverine* w) { return w->stance() == 1; }
uint32_t full_fury_of(Wolverine* w) { return w->has_full_fury(); }
void play_scene_of(Nightcrawler* n, uint32_t name, uint32_t) { n->play_scene(name); }
uint32_t take_damage_of(Health* h, const Damage* damage, uint32_t) { return guest::ptr<Nightcrawler>(guest::to_guest(h) - offsetof(Hero, health))->take_damage(damage); }
port::addr choose_vault_target(Nightcrawler* n) { return port::virtual_call<port::addr>(n->vault_targets.get(), 13, 0u); }
port::addr vault_target(Nightcrawler* n) { return port::virtual_call<port::addr>(n->vault_targets.get(), 19); }
port::addr unknown_51(Nightcrawler* n) { // what he would vault over
    const port::addr entry = port::virtual_call<port::addr>(n, 49);
    return entry ? port::virtual_call<port::addr>(guest::ptr<uint8_t>(entry), 1) : 0;
}
uint32_t unknown_75_of(Nightcrawler* n) { return port::virtual_call<uint32_t>(n->target_pictures.get(), 3); }
uint32_t unknown_64_of(Nightcrawler* n) { return n->controls()->unknown_64(); }
uint32_t recoils_of(Nightcrawler* n, uint32_t a, uint32_t b) { return n->controls()->recoils(a, b); }
x87 maximum_health_of_nightcrawler(Health* h, uint32_t) {
    auto* const n = guest::ptr<Nightcrawler>(guest::to_guest(h) - offsetof(Hero, health));
    const float whole = float(n->value_of_upgrade(0));
    return n->difficulty_factor(original::options()->difficulty) * whole;
}
void add_unknown_fc6(Nightcrawler* n) { ++n->unknown_fc6; }
void remove_unknown_fc6(Nightcrawler* n) { --n->unknown_fc6; }
uint32_t play_of_kind(Hero* h, uint32_t kind, float blend, uint32_t mode, uint32_t a, uint32_t b, uint32_t layer, uint32_t) { return original::play_animation_of_kind(h, kind, blend, mode, a, b, layer); }
x87 quick_teleport_speed() { return original::Tuning<float>{0x8c8e08}; }
// The physics calls these with a part of the hero.
constexpr uint32_t kCapsulePart = 0x40;
Hero* whole(void* part, uint32_t offset) { return guest::ptr<Hero>(guest::to_guest(part) - offset); }
void overlap_of(void*, Overlap* o) { meet(o); }
template <void (*F)(Hero*, const PhysicsArray<ContactPoint>*, ConstraintInput*)> void constraints_of(void* part, const PhysicsArray<ContactPoint>* contacts, ConstraintInput* input) { F(whole(part, kCapsulePart), contacts, input); }
void contact_of(void* part, const ContactPoint* c) { touch(whole(part, kCapsulePart), c); }
void contact_of_nightcrawler(void* part, const ContactPoint* c) {
    constexpr uint32_t kUnknownState = 0x17;
    const Mover& m = *whole(part, kCapsulePart)->mover;
    if (m.state != kUnknownState && !(m.unknown_000[0x124] & 1)) contact_of(part, c);
}
void push_of(void* part, void*, const PushInput* input, PushOutput* output) { push(whole(part, kCapsulePart), input, output); }
void feel_walls_of(Iceman* i, uint32_t) { i->feel_walls(); }
uint32_t take_damage_of_iceman(Health* h, Damage* damage, float* taken) { return guest::ptr<Iceman>(guest::to_guest(h) - offsetof(Hero, health))->take_damage(damage, taken); }
uint32_t take_damage_of_wolverine(Health* h, Damage* damage, float* taken) { return guest::ptr<Wolverine>(guest::to_guest(h) - offsetof(Hero, health))->take_damage(damage, taken); }

// Life and sounds
template <class T, void (*Destroy)(T*)> T* delete_hero(T* h, uint32_t release) {
    Destroy(h);
    if (release & 1) zge::operator_delete(h);
    return h;
}
addr delete_camera(addr behaviour, uint32_t release) {
    end_wolverine_camera(behaviour);
    if (release & 1) zge::operator_delete(guest::ptr<void>(behaviour));
    return behaviour;
}
template <uint32_t Table> TargetList* delete_list(TargetList* list, uint32_t release) {
    list->table = Table;
    list->destroy();
    if (release & 1) zge::operator_delete(list);
    return list;
}
template <uint32_t Table> void end_list(TargetList* list) {
    list->table = Table;
    list->destroy();
}
template <uint32_t Table> LockingList* make_locking_list(LockingList* list) { return list->construct_locking(Table); }
template <uint32_t Slot> void same_as_slot(void* object) { port::virtual_call<void>(object, Slot); }
TargetEntry* new_entry(void*, Targetable* t) {
    auto* const e = static_cast<TargetEntry*>(zge::operator_new(sizeof(TargetEntry)));
    if (e) *e = {keep(t), -1};
    return e;
}
uint8_t* delete_target_camera(uint8_t* camera, uint32_t release) {
    guest::ref<uint32_t>(guest::to_guest(camera)) = original::kTargetCameraTable;
    original::destroy_target_camera(camera);
    if (release & 1) zge::operator_delete(camera);
    return camera;
}
void delete_entry(void*, TargetEntry* e) { zge::operator_delete(e); }
MeleeCombo* delete_combo(MeleeCombo* c, uint32_t release) {
    c->table = original::kComboTable;
    if (release & 1) zge::operator_delete(c);
    return c;
}
uint32_t* delete_attack_state(uint32_t* s, uint32_t release) {
    *s = original::kAttackStateTable;
    if (release & 1) zge::operator_delete(s);
    return s;
}
uint32_t is_bit_set(const uint32_t* bits, uint32_t i) { return *bits >> (i & 31) & 1; }
uint32_t clear_bit(uint32_t* bits, uint32_t i) { return *bits &= ~(1u << (i & 31)); }
uint32_t clear_bits(uint32_t* bits) { return *bits = 0; }
uint32_t forget_level(void* object) {
    if (const addr part = guest::ref<uint32_t>(guest::to_guest(object) + 0x20)) port::virtual_call<void>(guest::ptr<void>(part), 4);
    return 1;
}
uint32_t is_grab_active(GrabTarget* g) { return port::virtual_call<uint32_t>(&g->owner->attackable, 2); }
uint32_t word_at_c(void* object) { return guest::ref<uint32_t>(guest::to_guest(object) + 0xc); }
uint32_t delete_grab(addr listener, uint32_t) { return listener == 4 ? 0 : port::virtual_call<uint32_t>(guest::ptr<void>(listener - 4), 0, 1u); }
void add_grabs_of_new(void*, Fighter* f, uint32_t) { add_grab_places(f); }
template <addr Load> uint32_t load_set(addr set, uint32_t node, uint32_t reader) { return port::Original<bool(addr, uint32_t, uint32_t)>{"xmen", Load, port::Convention::Thiscall}(set + 4, node, reader); }
uint32_t load_set_of_wolverine(addr set, uint32_t node, uint32_t reader) { return load_wolverine_sounds(set + 4, node, reader); }
template <addr Value> uint32_t value(void*) { return guest::ref<uint32_t>(Value); }
// Rules of damage of a hero, through the part of him that takes damage.
template <uint32_t Slot> uint32_t filter_of(Health* h, uint32_t a) { return port::virtual_call<uint32_t>(guest::ptr<void>(guest::to_guest(h) + 0xb4), Slot, a); }
void set_unknown_d88(Hero* h, uint32_t v) { h->unknown_d88 = v; }
uint32_t unknown_part_44(void* part, uint32_t a) { return port::virtual_call<uint32_t>(whole(part, 0x44), 32, a); }
int32_t heading_of(void* part) { // a full turn is 65536
    static const float kPerRadian = 10430.3779f;
    const StackMatrix axes;
    whole(part, 0x78)->read_orientation(axes.get());
    return int32_t(float(zge::arc_tangent(axes.get()->row[2].x, axes.get()->row[2].z) * kPerRadian));
}
uint32_t same_as_slot_10(void* h) { return port::virtual_call<uint32_t>(h, 10); }
uint32_t same_as_slot_50(void* h) { return port::virtual_call<uint32_t>(h, 50); }
uint32_t unknown_66_of(Wolverine* w) { return w->unknown_f68; }
void forget_choice(uint8_t* list) { guest::ref<uint32_t>(guest::to_guest(list) + 0x1c) = 0; }
void choose_again(void* list) {
    port::virtual_call<void>(list, 2);
    port::virtual_call<void>(list, 20);
}
uint32_t new_target_entry(void*, uint32_t a) {
    void* const room = zge::operator_new(0xc);
    return room ? guest::to_guest(static_cast<EntityEntry*>(room)->construct(guest::ptr<Targetable>(a))) : 0;
}
void hide_pictures(TargetPictures* p) { port::virtual_call<void>(p, 2, 0u); }
uint32_t is_explosion(void*, const Damage* d) { return int32_t(d->kind) >= 5 && int32_t(d->kind) <= 13; }
// Iceman's commands
IcemanCommands* commands_of(Iceman* i) { return static_cast<IcemanCommands*>(i->own_commands.get()); }
void forget_aims(Iceman* i) { commands_of(i)->forget_cameras(); }
void read_aim_axes_of(Iceman* i, Matrix* to) { commands_of(i)->aim_in_world(to); }
void glide_to(Iceman* i, const Matrix* to) { commands_of(i)->glide_to(to); }
uint32_t aimed_target(Iceman* i) { return port::virtual_call<uint32_t>(guest::ptr<void>(guest::to_guest(i->own_commands.get()) + 0x980), 21); }
void read_aim_frame(Commands* c, Matrix* to) { *to = guest::ref<Matrix>(guest::to_guest(c) + 0x8e0); }
x87 maximum_health_of_iceman(Health* h, uint32_t) {
    static const float kPercent = 100;
    Hero* const i = whole(h, offsetof(Hero, health));
    const float whole_ = original::tuning_array<float>(original::kIcemanHealth, upgrade_of(i->who, 0));
    return i->difficulty_factor(original::options()->difficulty) * whole_ * kPercent;
}

// Scenes
template <addr Pool> SceneEvent* release_event(SceneEvent* e, uint32_t release) {
    e->table = original::kSceneEventTable;
    if (release & 1) original::return_to_scene_pool(Pool, e);
    return e;
}
template <addr Pool> void* new_scene(uint32_t) { return original::take_from_scene_pool(Pool); }
uint32_t find_object_of(SceneInstance* s, uint32_t name, uint32_t a, const uint8_t* flags, uint32_t only_existing) { return s->find_object(name, a, flags, only_existing); }
void set_reference(SceneInstance* s, addr reference) { s->extra = reference; }
uint32_t start_scene(SceneInstance* s, uint32_t a) { port::call_at_depth(0); return port::Original<uint32_t(SceneInstance*, uint32_t)>{"xmen", 0x43dac0, port::Convention::Thiscall}(s, a); }

constexpr port::Binding kLevels[] = {
    method<&event<AlkNCA>>(0x568070, "heroes::AlkNCA::event"),
    method<&start<0x568ae0, 0x568b00>>(0x568ab0, "heroes::AlkNCA::start"),
    method<&provide<0x568b40>>(0x568b20, "heroes::AlkNCA::provide"),
    function<&begin<0x8ced74>>(0x568020, "heroes::AlkNCA::begin"),
    function<&end<0x8ced74>>(0x568030, "heroes::AlkNCA::end"),
    function<&update<0x8ced74>>(0x568ae0, "heroes::AlkNCA::update"),
    function<&reset<0x8ced74>>(0x568b00, "heroes::AlkNCA::reset"),
    function<&call_by_name<0x8ced74>>(0x568b40, "heroes::AlkNCA::call_by_name"),
    method<&event<AlkNCC>>(0x568d80, "heroes::AlkNCC::event"),
    method<&start<0x568cc0, 0x568ce0>>(0x568c90, "heroes::AlkNCC::start"),
    method<&provide<0x568d20>>(0x568d00, "heroes::AlkNCC::provide"),
    function<&begin<0x8cedc4>>(0x568c30, "heroes::AlkNCC::begin"),
    function<&end<0x8cedc4>>(0x568c40, "heroes::AlkNCC::end"),
    function<&update<0x8cedc4>>(0x568cc0, "heroes::AlkNCC::update"),
    function<&reset<0x8cedc4>>(0x568ce0, "heroes::AlkNCC::reset"),
    function<&call_by_name<0x8cedc4>>(0x568d20, "heroes::AlkNCC::call_by_name"),
    method<&event<AlkNCD>>(0x56a3d0, "heroes::AlkNCD::event"),
    method<&start<0x56a290, 0x56a2b0>>(0x56a260, "heroes::AlkNCD::start"),
    method<&provide<0x56a2f0>>(0x56a2d0, "heroes::AlkNCD::provide"),
    function<&begin<0x8cee4c>>(0x56a210, "heroes::AlkNCD::begin"),
    function<&end<0x8cee4c>>(0x56a220, "heroes::AlkNCD::end"),
    function<&update<0x8cee4c>>(0x56a290, "heroes::AlkNCD::update"),
    function<&reset<0x8cee4c>>(0x56a2b0, "heroes::AlkNCD::reset"),
    function<&call_by_name<0x8cee4c>>(0x56a2f0, "heroes::AlkNCD::call_by_name"),
    method<&event<AlkNCE>>(0x56ac50, "heroes::AlkNCE::event"),
    method<&start<0x56abd0, 0x56abf0>>(0x56aba0, "heroes::AlkNCE::start"),
    method<&provide<0x56ac30>>(0x56ac10, "heroes::AlkNCE::provide"),
    function<&begin<0x8ceee4>>(0x56aae0, "heroes::AlkNCE::begin"),
    function<&end<0x8ceee4>>(0x56aaf0, "heroes::AlkNCE::end"),
    function<&update<0x8ceee4>>(0x56abd0, "heroes::AlkNCE::update"),
    function<&reset<0x8ceee4>>(0x56abf0, "heroes::AlkNCE::reset"),
    function<&call_by_name<0x8ceee4>>(0x56ac30, "heroes::AlkNCE::call_by_name"),
    method<&event<AlkWOB>>(0x56b9a0, "heroes::AlkWOB::event"),
    method<&start<0x56b8c0, 0x56b8e0>>(0x56b890, "heroes::AlkWOB::start"),
    method<&provide<0x56b920>>(0x56b900, "heroes::AlkWOB::provide"),
    function<&begin<0x8cef54>>(0x56b680, "heroes::AlkWOB::begin"),
    function<&end<0x8cef54>>(0x56b690, "heroes::AlkWOB::end"),
    function<&update<0x8cef54>>(0x56b8c0, "heroes::AlkWOB::update"),
    function<&reset<0x8cef54>>(0x56b8e0, "heroes::AlkWOB::reset"),
    function<&call_by_name<0x8cef54>>(0x56b920, "heroes::AlkWOB::call_by_name"),
    method<&event<AlkWOC>>(0x56c730, "heroes::AlkWOC::event"),
    method<&start<0x56c6b0, 0x56c6d0>>(0x56c680, "heroes::AlkWOC::start"),
    method<&provide<0x56c710>>(0x56c6f0, "heroes::AlkWOC::provide"),
    function<&begin<0x8cefd0>>(0x56c660, "heroes::AlkWOC::begin"),
    function<&end<0x8cefd0>>(0x56c670, "heroes::AlkWOC::end"),
    function<&update<0x8cefd0>>(0x56c6b0, "heroes::AlkWOC::update"),
    function<&reset<0x8cefd0>>(0x56c6d0, "heroes::AlkWOC::reset"),
    function<&call_by_name<0x8cefd0>>(0x56c710, "heroes::AlkWOC::call_by_name"),
    method<&event<AlkWOD>>(0x56d450, "heroes::AlkWOD::event"),
    method<&start<0x56d3d0, 0x56d3f0>>(0x56d3a0, "heroes::AlkWOD::start"),
    method<&provide<0x56d430>>(0x56d410, "heroes::AlkWOD::provide"),
    function<&begin<0x8cf050>>(0x56d350, "heroes::AlkWOD::begin"),
    function<&end<0x8cf050>>(0x56d360, "heroes::AlkWOD::end"),
    function<&update<0x8cf050>>(0x56d3d0, "heroes::AlkWOD::update"),
    function<&reset<0x8cf050>>(0x56d3f0, "heroes::AlkWOD::reset"),
    function<&call_by_name<0x8cf050>>(0x56d430, "heroes::AlkWOD::call_by_name"),
    method<&event<AlkWOF>>(0x56efe0, "heroes::AlkWOF::event"),
    method<&start<0x56ef60, 0x56ef80>>(0x56ef30, "heroes::AlkWOF::start"),
    method<&provide<0x56efc0>>(0x56efa0, "heroes::AlkWOF::provide"),
    function<&begin<0x8cf09c>>(0x56ef10, "heroes::AlkWOF::begin"),
    function<&end<0x8cf09c>>(0x56ef20, "heroes::AlkWOF::end"),
    function<&update<0x8cf09c>>(0x56ef60, "heroes::AlkWOF::update"),
    function<&reset<0x8cf09c>>(0x56ef80, "heroes::AlkWOF::reset"),
    function<&call_by_name<0x8cf09c>>(0x56efc0, "heroes::AlkWOF::call_by_name"),
    method<&event<StatueA>>(0x580e20, "heroes::StatueA::event"),
    method<&start<0x5815b0, 0x5815d0>>(0x581580, "heroes::StatueA::start"),
    method<&provide<0x581610>>(0x5815f0, "heroes::StatueA::provide"),
    function<&begin<0x8cfb14>>(0x580e00, "heroes::StatueA::begin"),
    function<&end<0x8cfb14>>(0x580e10, "heroes::StatueA::end"),
    function<&update<0x8cfb14>>(0x5815b0, "heroes::StatueA::update"),
    function<&reset<0x8cfb14>>(0x5815d0, "heroes::StatueA::reset"),
    function<&call_by_name<0x8cfb14>>(0x581610, "heroes::StatueA::call_by_name"),
    method<&event<StatueB>>(0x581890, "heroes::StatueB::event"),
    method<&start<0x581810, 0x581830>>(0x5817e0, "heroes::StatueB::start"),
    method<&provide<0x581870>>(0x581850, "heroes::StatueB::provide"),
    function<&begin<0x8cfb70>>(0x581630, "heroes::StatueB::begin"),
    function<&end<0x8cfb70>>(0x581640, "heroes::StatueB::end"),
    function<&update<0x8cfb70>>(0x581810, "heroes::StatueB::update"),
    function<&reset<0x8cfb70>>(0x581830, "heroes::StatueB::reset"),
    function<&call_by_name<0x8cfb70>>(0x581870, "heroes::StatueB::call_by_name"),
    method<&event<SamuraiA>>(0x57e6a0, "heroes::SamuraiA::event"),
    method<&start<0x57e620, 0x57e640>>(0x57e5f0, "heroes::SamuraiA::start"),
    method<&provide<0x57e680>>(0x57e660, "heroes::SamuraiA::provide"),
    function<&begin<0x8cf9f4>>(0x57e5a0, "heroes::SamuraiA::begin"),
    function<&end<0x8cf9f4>>(0x57e5b0, "heroes::SamuraiA::end"),
    function<&update<0x8cf9f4>>(0x57e620, "heroes::SamuraiA::update"),
    function<&reset<0x8cf9f4>>(0x57e640, "heroes::SamuraiA::reset"),
    function<&call_by_name<0x8cf9f4>>(0x57e680, "heroes::SamuraiA::call_by_name"),
    method<&event<SamuraiB>>(0x57eca0, "heroes::SamuraiB::event"),
    method<&start<0x57ec20, 0x57ec40>>(0x57ebf0, "heroes::SamuraiB::start"),
    method<&provide<0x57ec80>>(0x57ec60, "heroes::SamuraiB::provide"),
    function<&begin<0x8cfa24>>(0x57eba0, "heroes::SamuraiB::begin"),
    function<&end<0x8cfa24>>(0x57ebb0, "heroes::SamuraiB::end"),
    function<&update<0x8cfa24>>(0x57ec20, "heroes::SamuraiB::update"),
    function<&reset<0x8cfa24>>(0x57ec40, "heroes::SamuraiB::reset"),
    function<&call_by_name<0x8cfa24>>(0x57ec80, "heroes::SamuraiB::call_by_name"),
    method<&event<SamuraiC>>(0x57f2f0, "heroes::SamuraiC::event"),
    method<&start<0x57fac0, 0x57fae0>>(0x57fa90, "heroes::SamuraiC::start"),
    method<&provide<0x57fb20>>(0x57fb00, "heroes::SamuraiC::provide"),
    function<&begin<0x8cfa5c>>(0x57f2a0, "heroes::SamuraiC::begin"),
    function<&end<0x8cfa5c>>(0x57f2b0, "heroes::SamuraiC::end"),
    function<&update<0x8cfa5c>>(0x57fac0, "heroes::SamuraiC::update"),
    function<&reset<0x8cfa5c>>(0x57fae0, "heroes::SamuraiC::reset"),
    function<&call_by_name<0x8cfa5c>>(0x57fb20, "heroes::SamuraiC::call_by_name"),
    method<&event<SamuraiE>>(0x57fb90, "heroes::SamuraiE::event"),
    method<&start<0x5803d0, 0x5803f0>>(0x5803a0, "heroes::SamuraiE::start"),
    method<&provide<0x580430>>(0x580410, "heroes::SamuraiE::provide"),
    function<&begin<0x8cfaa8>>(0x57fb40, "heroes::SamuraiE::begin"),
    function<&end<0x8cfaa8>>(0x57fb50, "heroes::SamuraiE::end"),
    function<&update<0x8cfaa8>>(0x5803d0, "heroes::SamuraiE::update"),
    function<&reset<0x8cfaa8>>(0x5803f0, "heroes::SamuraiE::reset"),
    function<&call_by_name<0x8cfaa8>>(0x580430, "heroes::SamuraiE::call_by_name"),
    method<&event<SamuraiF>>(0x5805e0, "heroes::SamuraiF::event"),
    method<&start<0x5804d0, 0x5804f0>>(0x5804a0, "heroes::SamuraiF::start"),
    method<&provide<0x580530>>(0x580510, "heroes::SamuraiF::provide"),
    function<&begin<0x8cfae4>>(0x580450, "heroes::SamuraiF::begin"),
    function<&end<0x8cfae4>>(0x580460, "heroes::SamuraiF::end"),
    function<&update<0x8cfae4>>(0x5804d0, "heroes::SamuraiF::update"),
    function<&reset<0x8cfae4>>(0x5804f0, "heroes::SamuraiF::reset"),
    function<&call_by_name<0x8cfae4>>(0x580530, "heroes::SamuraiF::call_by_name"),
    method<&event<ChaseBB>>(0x574120, "heroes::ChaseBB::event"),
    method<&start<0x574420, 0x574440>>(0x5743f0, "heroes::ChaseBB::start"),
    method<&provide<0x574480>>(0x574460, "heroes::ChaseBB::provide"),
    function<&begin<0x8cf36c>>(0x574100, "heroes::ChaseBB::begin"),
    function<&end<0x8cf36c>>(0x574110, "heroes::ChaseBB::end"),
    function<&update<0x8cf36c>>(0x574420, "heroes::ChaseBB::update"),
    function<&reset<0x8cf36c>>(0x574440, "heroes::ChaseBB::reset"),
    function<&call_by_name<0x8cf36c>>(0x574480, "heroes::ChaseBB::call_by_name"),
    method<&event<MMoldWOA>>(0x579da0, "heroes::MMoldWOA::event"),
    method<&start<0x57a0f0, 0x57a110>>(0x57a0c0, "heroes::MMoldWOA::start"),
    method<&provide<0x57a150>>(0x57a130, "heroes::MMoldWOA::provide"),
    function<&end<0x8cf630>>(0x579d60, "heroes::MMoldWOA::end"),
    function<&update<0x8cf630>>(0x57a0f0, "heroes::MMoldWOA::update"),
    function<&reset<0x8cf630>>(0x57a110, "heroes::MMoldWOA::reset"),
    function<&call_by_name<0x8cf630>>(0x57a150, "heroes::MMoldWOA::call_by_name"),
    method<&event<NuclearA>>(0x57b8b0, "heroes::NuclearA::event"),
    method<&start<0x57b510, 0x57b530>>(0x57b4e0, "heroes::NuclearA::start"),
    method<&provide<0x57b570>>(0x57b550, "heroes::NuclearA::provide"),
    function<&begin<0x8cf6cc>>(0x57ae20, "heroes::NuclearA::begin"),
    function<&end<0x8cf6cc>>(0x57ae30, "heroes::NuclearA::end"),
    function<&update<0x8cf6cc>>(0x57b510, "heroes::NuclearA::update"),
    function<&reset<0x8cf6cc>>(0x57b530, "heroes::NuclearA::reset"),
    function<&call_by_name<0x8cf6cc>>(0x57b570, "heroes::NuclearA::call_by_name"),
    method<&event<NuclearB>>(0x57c3e0, "heroes::NuclearB::event"),
    method<&start<0x57d540, 0x57d560>>(0x57d510, "heroes::NuclearB::start"),
    method<&provide<0x57d5a0>>(0x57d580, "heroes::NuclearB::provide"),
    function<&begin<0x8cf7f4>>(0x57c390, "heroes::NuclearB::begin"),
    function<&end<0x8cf7f4>>(0x57c3a0, "heroes::NuclearB::end"),
    function<&update<0x8cf7f4>>(0x57d540, "heroes::NuclearB::update"),
    function<&reset<0x8cf7f4>>(0x57d560, "heroes::NuclearB::reset"),
    function<&call_by_name<0x8cf7f4>>(0x57d5a0, "heroes::NuclearB::call_by_name"),
    method<&event<NuclearD>>(0x57db20, "heroes::NuclearD::event"),
    method<&start<0x57d920, 0x57d940>>(0x57d8f0, "heroes::NuclearD::start"),
    method<&provide<0x57d980>>(0x57d960, "heroes::NuclearD::provide"),
    function<&begin<0x8cf8f8>>(0x57d600, "heroes::NuclearD::begin"),
    function<&end<0x8cf8f8>>(0x57d610, "heroes::NuclearD::end"),
    function<&update<0x8cf8f8>>(0x57d920, "heroes::NuclearD::update"),
    function<&reset<0x8cf8f8>>(0x57d940, "heroes::NuclearD::reset"),
    function<&call_by_name<0x8cf8f8>>(0x57d980, "heroes::NuclearD::call_by_name"),
    method<&event<ChaseA>>(0x5734e0, "heroes::ChaseA::event"),
    method<&start<0x573970, 0x573990>>(0x573940, "heroes::ChaseA::start"),
    method<&provide<0x5739d0>>(0x5739b0, "heroes::ChaseA::provide"),
    function<&begin<0x8cf2e4>>(0x573490, "heroes::ChaseA::begin"),
    function<&end<0x8cf2e4>>(0x5734a0, "heroes::ChaseA::end"),
    function<&update<0x8cf2e4>>(0x573970, "heroes::ChaseA::update"),
    function<&reset<0x8cf2e4>>(0x573990, "heroes::ChaseA::reset"),
    function<&call_by_name<0x8cf2e4>>(0x5739d0, "heroes::ChaseA::call_by_name"),
    method<&event<ChaseAB>>(0x573a40, "heroes::ChaseAB::event"),
    method<&start<0x574050, 0x574070>>(0x574020, "heroes::ChaseAB::start"),
    method<&provide<0x5740b0>>(0x574090, "heroes::ChaseAB::provide"),
    function<&begin<0x8cf318>>(0x573a20, "heroes::ChaseAB::begin"),
    function<&end<0x8cf318>>(0x573a30, "heroes::ChaseAB::end"),
    function<&update<0x8cf318>>(0x574050, "heroes::ChaseAB::update"),
    function<&reset<0x8cf318>>(0x574070, "heroes::ChaseAB::reset"),
    function<&call_by_name<0x8cf318>>(0x5740b0, "heroes::ChaseAB::call_by_name"),
    method<&event<BridgeA>>(0x571140, "heroes::BridgeA::event"),
    method<&start<0x570220, 0x570240>>(0x5701f0, "heroes::BridgeA::start"),
    method<&provide<0x570280>>(0x570260, "heroes::BridgeA::provide"),
    function<&begin<0x8cf1ec>>(0x56ff00, "heroes::BridgeA::begin"),
    function<&end<0x8cf1ec>>(0x56ff10, "heroes::BridgeA::end"),
    function<&update<0x8cf1ec>>(0x570220, "heroes::BridgeA::update"),
    function<&reset<0x8cf1ec>>(0x570240, "heroes::BridgeA::reset"),
    function<&call_by_name<0x8cf1ec>>(0x570280, "heroes::BridgeA::call_by_name"),
    method<&event<BridgeB>>(0x572870, "heroes::BridgeB::event"),
    method<&start<0x5727f0, 0x572810>>(0x5727c0, "heroes::BridgeB::start"),
    method<&provide<0x572850>>(0x572830, "heroes::BridgeB::provide"),
    function<&begin<0x8cf2e0>>(0x572190, "heroes::BridgeB::begin"),
    function<&end<0x8cf2e0>>(0x5721a0, "heroes::BridgeB::end"),
    function<&update<0x8cf2e0>>(0x5727f0, "heroes::BridgeB::update"),
    function<&reset<0x8cf2e0>>(0x572810, "heroes::BridgeB::reset"),
    function<&call_by_name<0x8cf2e0>>(0x572850, "heroes::BridgeB::call_by_name"),
};

constexpr port::Binding kOther[] = {
    method<&sabretooth_spawned>(0x581680, "heroes::sabretooth_spawned"),
    method<zge::plain<&NuclearA::free_nests>>(0x57add0, "heroes::NuclearA::free_nests"),
    method<zge::plain<&NuclearA::choose_nest>>(0x57ae70, "heroes::NuclearA::choose_nest"),
    method<zge::plain<&NuclearA::want_raptor>>(0x57ad70, "heroes::NuclearA::want_raptor"),
    method<zge::plain<&NuclearA::start_raptor_timer>>(0x57b430, "heroes::NuclearA::start_raptor_timer"),
    method<zge::plain<&NuclearA::prepare_raptors>>(0x57b590, "heroes::NuclearA::prepare_raptors"),
    method<zge::plain<&NuclearA::forget_raptors>>(0x57b490, "heroes::NuclearA::forget_raptors"),
    method<zge::plain<&NuclearA::summon_raptor>>(0x57b800, "heroes::NuclearA::summon_raptor"),
    method<zge::plain<&NuclearA::release_raptor>>(0x57b2e0, "heroes::NuclearA::release_raptor"),
    method<zge::plain<&NuclearD::prepare_flocks>>(0x57d9a0, "heroes::NuclearD::prepare_flocks"),
    method<zge::plain<&NuclearD::choose_flock>>(0x57d650, "heroes::NuclearD::choose_flock"),
    method<zge::plain<&NuclearD::send_flock>>(0x57d720, "heroes::NuclearD::send_flock"),
    method<zge::plain<&NuclearD::flock_dead>>(0x57d830, "heroes::NuclearD::flock_dead"),
    method<zge::plain<&NuclearD::update_dive>>(0x57da40, "heroes::NuclearD::update_dive"),
    function<&NuclearD::free_flocks>(0x57d5c0, "heroes::NuclearD::free_flocks"),
    method<zge::plain<&Bomb::construct>>(0x570e80, "heroes::Bomb::construct"),
    method<zge::plain<&Bomb::destroy>>(0x56fdf0, "heroes::Bomb::destroy"),
    method<zge::plain<&Bomb::destructor>>(0x56fee0, "heroes::Bomb::destructor"),
    method<zge::plain<&Bomb::explode>>(0x570160, "heroes::Bomb::explode"),
    method<zge::plain<&Bomb::become>>(0x5702a0, "heroes::Bomb::become"),
    method<zge::plain<&BridgeA::start_wave>>(0x56ff50, "heroes::BridgeA::start_wave"),
    method<zge::plain<&BridgeA::time_up>>(0x570440, "heroes::BridgeA::time_up"),
    method<zge::plain<&BridgeA::begin_disarming>>(0x5700a0, "heroes::BridgeA::begin_disarming"),
    method<zge::plain<&BridgeA::cancel_disarming>>(0x570100, "heroes::BridgeA::cancel_disarming"),
    method<zge::plain<&BridgeA::disarm>>(0x570a80, "heroes::BridgeA::disarm"),
    method<zge::plain<&BridgeA::reset_level>>(0x570cb0, "heroes::BridgeA::reset_level"),
    function<&require<Kind::Spawn>>(0x568b90, "heroes::require<Spawn>"),
    function<&require<Kind::Target>>(0x568be0, "heroes::require<Target>"),
    function<&require<Kind::Destructible>>(0x578590, "heroes::require<Destructible>"),
    function<&require<Kind::SpawnManager>>(0x56fe90, "heroes::require<SpawnManager>"),
    function<zge::plain<&PlacedBomb::show_state>>(0x572470, "heroes::PlacedBomb::show_state"),
    method<zge::plain<&PlacedBomb::explode>>(0x572730, "heroes::PlacedBomb::explode"),
    function<&prepare_bombs>(0x572520, "heroes::prepare_bombs"),
    function<&look_for_multiple_man>(0x572150, "heroes::look_for_multiple_man"),
    function<&add_drone>(0x56a0b0, "heroes::add_drone"),
    function<&listen_to_mob_spawn>(0x56a070, "heroes::listen_to_mob_spawn"),
    function<&ignore_mob_spawn>(0x56a090, "heroes::ignore_mob_spawn"),
    method<zge::plain<&DroneTracker::spawned>>(0x56a100, "heroes::DroneTracker::spawned"),
    method<&DroneTracker::gone>(0x56a120, "heroes::DroneTracker::gone"),
    method<zge::plain<&DroneTracker::destructor>>(0x56a3a0, "heroes::DroneTracker::destructor"),
    method<&DroneTracker::destructor_by_listener>(0x56a180, "heroes::DroneTracker::destructor_by_listener"),
    function<&track_drones>(0x56a310, "heroes::track_drones"),
    function<&forget_drones>(0x56a190, "heroes::forget_drones"),
    function<&tell_drones>(0x56a150, "heroes::tell_drones"),
    port::function_std<&say>(0x580550, "heroes::say"),
    port::function_std<&say_nearby>(0x56ab30, "heroes::say_nearby"),
    method<zge::plain<&Fighter::speak>>(0x568d40, "heroes::Fighter::speak"),
    method<zge::plain<&Marker::attach>>(0x56b940, "heroes::Marker::attach"),
    method<zge::plain<&StatueB::put_sabretooth>>(0x5816f0, "heroes::StatueB::put_sabretooth"),
    method<zge::plain<&StatueB::put_wolverine>>(0x581760, "heroes::StatueB::put_wolverine"),
};

constexpr port::Binding kHeroes[] = {
    method<zge::plain<&Hero::forget_hits>>(0x5cc380, "heroes::Hero::forget_hits"),
    method<zge::plain<&Hero::was_hit>>(0x5cc3a0, "heroes::Hero::was_hit"),
    method<zge::plain<&Hero::add_hit>>(0x5cc3e0, "heroes::Hero::add_hit"),
    method<&read_bone_place>(0x5cc4a0, "heroes::read_bone_place"),
    method<&read_bone_matrix>(0x5cc4e0, "heroes::read_bone_matrix"),
    method<zge::plain<&Hero::cancel_commands>>(0x5cc510, "heroes::Hero::cancel_commands"),
    method<&stop_animation>(0x5cc5c0, "heroes::stop_animation"),
    method<zge::plain<&Hero::advance_animation>>(0x5cc5d0, "heroes::Hero::advance_animation"),
    method<zge::plain<&Hero::read_front>>(0x5cc610, "heroes::Hero::read_front"),
    method<zge::plain<&Hero::forget_unknown_534>>(0x5cc640, "heroes::Hero::forget_unknown_534"),
    method<zge::plain<&Hero::remove_unknown_cd8>>(0x5cc660, "heroes::Hero::remove_unknown_cd8"),
    method<zge::plain<&Hero::set_unknown_2>>(0x5cc6b0, "heroes::Hero::set_unknown_2"),
    method<zge::plain<&Hero::read_bones>>(0x5cc6d0, "heroes::Hero::read_bones"),
    method<&is_dead>(0x5cc700, "heroes::is_dead"),
    method<&current_health>(0x5cfe00, "heroes::current_health"),
    method<zge::plain<&Hero::between_hands>>(0x5cc720, "heroes::Hero::between_hands"),
    method<zge::plain<&Hero::unknown_67>>(0x5cc880, "heroes::Hero::unknown_67"),
    function<&profile_index_of>(0x5cc8b0, "heroes::profile_index_of"),
    function<&upgrade_of>(0x5cc8d0, "heroes::upgrade_of"),
    method<zge::plain<&Hero::is_allowed>>(0x5cc910, "heroes::Hero::is_allowed"),
    method<zge::plain<&Hero::allow>>(0x5cc930, "heroes::Hero::allow"),
    method<zge::plain<&Hero::has_used>>(0x5cc970, "heroes::Hero::has_used"),
    method<zge::plain<&Hero::set_used>>(0x5cc990, "heroes::Hero::set_used"),
    method<zge::plain<&Hero::remember_axes>>(0x5ccaa0, "heroes::Hero::remember_axes"),
    method<zge::plain<&Hero::make_commands>>(0x5ccb50, "heroes::Hero::make_commands"),
    method<zge::plain<&Hero::reset_attacks>>(0x5ccbc0, "heroes::Hero::reset_attacks"),
    method<zge::plain<&Hero::costume>>(0x5ccc30, "heroes::Hero::costume"),
    method<&index_of_hero>(0x5cd010, "heroes::index_of_hero"),
    method<zge::plain<&Hero::mass>>(0x5cd060, "heroes::Hero::mass"),
    method<zge::plain<&Hero::respawn_with>>(0x5cd0c0, "heroes::Hero::respawn_with"),
    method<zge::plain<&Hero::set_mover_axes>>(0x5cd270, "heroes::Hero::set_mover_axes"),
    method<zge::plain<&Hero::set_mover_quaternion>>(0x5cd290, "heroes::Hero::set_mover_quaternion"),
    method<zge::plain<zge::pick<void(const Matrix*)>(&Hero::turn)>>(0x5cd380, "heroes::Hero::turn"),
    method<zge::plain<zge::pick<void(const Quaternion*)>(&Hero::turn)>>(0x5cd3b0, "heroes::Hero::turn_quaternion"),
    method<zge::plain<&Hero::play_animation>>(0x5cd3d0, "heroes::Hero::play_animation"),
    method<zge::plain<&Hero::show_length_of_health_bar>>(0x5cd500, "heroes::Hero::show_length_of_health_bar"),
    method<zge::plain<&Hero::change_health>>(0x5cd550, "heroes::Hero::change_health"),
    function<&the_hero>(0x5cd600, "heroes::the_hero"),
    method<zge::plain<&Hero::look_at>>(0x5cd660, "heroes::Hero::look_at"),
    method<zge::plain<&Hero::points_of_class>>(0x5cda20, "heroes::Hero::points_of_class"),
    method<zge::plain<&Hero::scoring_class_of>>(0x5cda40, "heroes::Hero::scoring_class_of"),
    method<zge::plain<&Hero::points_of>>(0x5cdcb0, "heroes::Hero::points_of"),
    method<zge::plain<&Hero::scoring_class_of_entity>>(0x5cdce0, "heroes::Hero::scoring_class_of_entity"),
    method<zge::plain<&Hero::rank_of>>(0x5cdd20, "heroes::Hero::rank_of"),
    method<zge::plain<&Hero::difficulty_factor>>(0x5cddb0, "heroes::Hero::difficulty_factor"),
    method<zge::plain<&Hero::move_phantom>>(0x5ce010, "heroes::Hero::move_phantom"),
    method<zge::plain<&Hero::set_mover_place>>(0x5ce1a0, "heroes::Hero::set_mover_place"),
    method<zge::plain<&Hero::put>>(0x5ce220, "heroes::Hero::put"),
    method<zge::plain<&Hero::rise_again>>(0x5cf2d0, "heroes::Hero::rise_again"),
    method<zge::plain<&Hero::respawn>>(0x5cf720, "heroes::Hero::respawn"),
    method<&bone_place_of<"Spine3"_id>>(0x5cfaf0, "heroes::bone_place_of<Spine3>"),
    method<&bone_place_of<"Hand_R"_id>>(0x5cfb70, "heroes::bone_place_of<Hand_R>"),
    method<&bone_place_of<"LowArm_R"_id>>(0x5cfbb0, "heroes::bone_place_of<LowArm_R>"),
    method<&bone_matrix_of<"Hand_L"_id>>(0x5cfce0, "heroes::bone_matrix_of<Hand_L>"),
    method<zge::plain<&Hero::add_health>>(0x5cfda0, "heroes::Hero::add_health"),
    method<zge::plain<&Hero::take_health>>(0x5cfdd0, "heroes::Hero::take_health"),
    method<&flag_1>(0x5cfe30, "heroes::flag_1"),
    method<&set_flag_1>(0x5cfe40, "heroes::set_flag_1"),
    method<&body_of>(0x5cfe60, "heroes::body_of"),
};

constexpr port::Binding kThree[] = {
    method<zge::plain<&Wolverine::add_fury>>(0x5da6a0, "heroes::Wolverine::add_fury"),
    method<zge::plain<&Wolverine::bleed>>(0x5da6e0, "heroes::Wolverine::bleed"),
    method<zge::plain<&Wolverine::start_bleeding>>(0x5da770, "heroes::Wolverine::start_bleeding"),
    method<zge::plain<&Wolverine::raise_healable>>(0x5da7c0, "heroes::Wolverine::raise_healable"),
    method<zge::plain<&Wolverine::show_health_bars>>(0x5da800, "heroes::Wolverine::show_health_bars"),
    method<zge::plain<&Wolverine::release_hit_spheres>>(0x5daaf0, "heroes::Wolverine::release_hit_spheres"),
    method<zge::plain<&Wolverine::has_full_fury>>(0x5dab30, "heroes::Wolverine::has_full_fury"),
    method<zge::plain<&Wolverine::look_for_enemies>>(0x5dad20, "heroes::Wolverine::look_for_enemies"),
    method<zge::plain<&Wolverine::stop_fury_picture>>(0x5dae40, "heroes::Wolverine::stop_fury_picture"),
    method<zge::plain<&Wolverine::hit>>(0x5daea0, "heroes::Wolverine::hit"),
    method<zge::plain<&Wolverine::dodges>>(0x5daf60, "heroes::Wolverine::dodges"),
    method<zge::plain<&Wolverine::is_animation_free>>(0x5db070, "heroes::Wolverine::is_animation_free"),
    method<zge::plain<&Wolverine::reset_attacks>>(0x5db1c0, "heroes::Wolverine::reset_attacks"),
    method<zge::plain<&Wolverine::stance>>(0x5db200, "heroes::Wolverine::stance"),
    method<zge::plain<&Wolverine::reaction>>(0x5db280, "heroes::Wolverine::reaction"),
    method<zge::plain<&Wolverine::reaction_to>>(0x5db300, "heroes::Wolverine::reaction_to"),
    method<zge::plain<&Wolverine::change_health>>(0x5db4a0, "heroes::Wolverine::change_health"),
    method<zge::plain<&Wolverine::set_healable>>(0x5db540, "heroes::Wolverine::set_healable"),
    method<zge::plain<&Wolverine::add_health>>(0x5db5c0, "heroes::Wolverine::add_health"),
    method<zge::plain<&Wolverine::value_of_upgrade>>(0x5db650, "heroes::Wolverine::value_of_upgrade"),
    method<zge::plain<&Wolverine::unknown_64>>(0x5db6a0, "heroes::Wolverine::unknown_64"),
    method<zge::plain<&Wolverine::can_heal>>(0x5db6d0, "heroes::Wolverine::can_heal"),
    method<zge::plain<&Wolverine::update_mood>>(0x5db740, "heroes::Wolverine::update_mood"),
    method<zge::plain<&Wolverine::set_fury>>(0x5db810, "heroes::Wolverine::set_fury"),
    method<zge::plain<&Wolverine::fortitude>>(0x5dbdd0, "heroes::Wolverine::fortitude"),
    method<zge::plain<&Wolverine::take_health>>(0x5dc9f0, "heroes::Wolverine::take_health"),
    method<zge::plain<&Wolverine::renew_hit_spheres>>(0x5dcf30, "heroes::Wolverine::renew_hit_spheres"),
    method<zge::plain<&Wolverine::close_wounds>>(0x5dd820, "heroes::Wolverine::close_wounds"),
    port::registers<&is_heavy, At::Eax, At::Eax>(0x5da650, "heroes::is_heavy"),
    method<zge::plain<&Wound::show>>(0x5db090, "heroes::Wound::show"),
    method<zge::plain<&Wound::change>>(0x5dcfb0, "heroes::Wound::change"),
    function<&set_opacity>(0x5db120, "heroes::set_opacity"),
    method<&maximum_health>(0x5dcae0, "heroes::maximum_health"),
    method<&healable_of>(0x5dc020, "heroes::healable_of"),
    method<&set_healable_of>(0x5dc010, "heroes::set_healable_of"),
    method<&is_stance_1>(0x5dc110, "heroes::is_stance_1"),
    method<&full_fury_of>(0x5dc120, "heroes::full_fury_of"),
    method<zge::plain<&Iceman::make_commands>>(0x5d0290, "heroes::Iceman::make_commands"),
    method<zge::plain<&Iceman::receive_message>>(0x5d02f0, "heroes::Iceman::receive_message"),
    method<zge::plain<&Iceman::reset_weights>>(0x5d03a0, "heroes::Iceman::reset_weights"),
    method<zge::plain<&Iceman::read_aim>>(0x5d0430, "heroes::Iceman::read_aim"),
    method<zge::plain<&Iceman::play_flight>>(0x5d04c0, "heroes::Iceman::play_flight"),
    method<zge::plain<&Iceman::unknown_75>>(0x5d05b0, "heroes::Iceman::unknown_75"),
    method<zge::plain<&Iceman::end_effects>>(0x5d0af0, "heroes::Iceman::end_effects"),
    method<zge::plain<&Iceman::show_effects>>(0x5d0ba0, "heroes::Iceman::show_effects"),
    method<zge::plain<&Iceman::update_effects>>(0x5d0c00, "heroes::Iceman::update_effects"),
    method<zge::plain<&Iceman::award>>(0x5d1ae0, "heroes::Iceman::award"),
    method<zge::plain<&Iceman::continue_trail>>(0x5d1ba0, "heroes::Iceman::continue_trail"),
    method<zge::plain<&Iceman::set_shield>>(0x5d1c80, "heroes::Iceman::set_shield"),
    method<zge::plain<&Iceman::beam_factor>>(0x5d1e40, "heroes::Iceman::beam_factor"),
    method<zge::plain<&Iceman::stability>>(0x5d1e60, "heroes::Iceman::stability"),
    method<zge::plain<&Iceman::score_speed>>(0x5d1e80, "heroes::Iceman::score_speed"),
    method<zge::plain<&Iceman::healing_rate>>(0x5d1f70, "heroes::Iceman::healing_rate"),
    method<zge::plain<&Iceman::heal>>(0x5d1fb0, "heroes::Iceman::heal"),
    function<&signed_power>(0x5d0570, "heroes::signed_power"),
};

constexpr port::Binding kNightcrawler[] = {
    method<zge::plain<&Nightcrawler::stop_tail>>(0x5d5970, "heroes::Nightcrawler::stop_tail"),
    method<zge::plain<&Nightcrawler::start_tail>>(0x5d5990, "heroes::Nightcrawler::start_tail"),
    method<zge::plain<&Nightcrawler::restart_tail>>(0x5d59c0, "heroes::Nightcrawler::restart_tail"),
    method<zge::plain<&Nightcrawler::stop_unknown_fa8>>(0x5d5b00, "heroes::Nightcrawler::stop_unknown_fa8"),
    method<zge::plain<&Nightcrawler::restart_unknown_fa8>>(0x5d5b20, "heroes::Nightcrawler::restart_unknown_fa8"),
    method<zge::plain<&Nightcrawler::reset_attacks>>(0x5d5c10, "heroes::Nightcrawler::reset_attacks"),
    method<zge::plain<&Nightcrawler::vanish>>(0x5d5c30, "heroes::Nightcrawler::vanish"),
    method<zge::plain<&Nightcrawler::appear>>(0x5d5c70, "heroes::Nightcrawler::appear"),
    method<zge::plain<&Nightcrawler::pair_bones>>(0x5d5d00, "heroes::Nightcrawler::pair_bones"),
    method<zge::plain<&Nightcrawler::make_commands>>(0x5d5d20, "heroes::Nightcrawler::make_commands"),
    method<zge::plain<&Nightcrawler::award>>(0x5d5ef0, "heroes::Nightcrawler::award"),
    method<zge::plain<&Nightcrawler::value_of_upgrade>>(0x5d5f70, "heroes::Nightcrawler::value_of_upgrade"),
    method<zge::plain<&Nightcrawler::update_tail>>(0x5d6000, "heroes::Nightcrawler::update_tail"),
    method<zge::plain<&Nightcrawler::update_clothes>>(0x5d62d0, "heroes::Nightcrawler::update_clothes"),
    method<zge::plain<&Nightcrawler::heal>>(0x5d66d0, "heroes::Nightcrawler::heal"),
    method<zge::plain<&Nightcrawler::enter_shadow>>(0x5d67d0, "heroes::Nightcrawler::enter_shadow"),
    method<zge::plain<&Nightcrawler::leave_shadow>>(0x5d67f0, "heroes::Nightcrawler::leave_shadow"),
    method<zge::plain<&Nightcrawler::delay_healing>>(0x5d6810, "heroes::Nightcrawler::delay_healing"),
    method<zge::plain<&Nightcrawler::hidden>>(0x5d6820, "heroes::Nightcrawler::hidden"),
    method<zge::plain<&Nightcrawler::unknown_66>>(0x5d6890, "heroes::Nightcrawler::unknown_66"),
    method<zge::plain<&Nightcrawler::unknown_58>>(0x5d68e0, "heroes::Nightcrawler::unknown_58"),
    method<zge::plain<&Nightcrawler::teleport_target>>(0x5d6920, "heroes::Nightcrawler::teleport_target"),
    method<zge::plain<&Nightcrawler::play_sound>>(0x5d6950, "heroes::Nightcrawler::play_sound"),
    method<zge::plain<&Nightcrawler::set_punch_radius>>(0x5d69e0, "heroes::Nightcrawler::set_punch_radius"),
    method<zge::plain<&Nightcrawler::end_teleport_picture>>(0x5d6a90, "heroes::Nightcrawler::end_teleport_picture"),
    method<zge::plain<&Nightcrawler::update>>(0x5d7370, "heroes::Nightcrawler::update"),
    method<zge::plain<&Nightcrawler::receive_message>>(0x5d7ba0, "heroes::Nightcrawler::receive_message"),
    method<zge::plain<&Nightcrawler::show_teleport_target>>(0x5d8560, "heroes::Nightcrawler::show_teleport_target"),
    method<zge::plain<&Nightcrawler::play_animation>>(0x5d8870, "heroes::Nightcrawler::play_animation"),
    method<zge::plain<&NightcrawlerCommands::hangs_hidden>>(0x589740, "heroes::NightcrawlerCommands::hangs_hidden"),
    method<zge::plain<&NightcrawlerCommands::teleports>>(0x589780, "heroes::NightcrawlerCommands::teleports"),
    method<zge::plain<&NightcrawlerCommands::unknown_64>>(0x5897a0, "heroes::NightcrawlerCommands::unknown_64"),
    method<zge::plain<&NightcrawlerCommands::recoils>>(0x58ad90, "heroes::NightcrawlerCommands::recoils"),
    method<zge::plain<&NightcrawlerCommands::begins_jump_attack>>(0x5897d0, "heroes::NightcrawlerCommands::begins_jump_attack"),
    method<zge::plain<&NightcrawlerCommands::cooldown>>(0x589690, "heroes::NightcrawlerCommands::cooldown"),
    method<zge::plain<&MeleeCombo::sounds_of>>(0x5e13b0, "heroes::MeleeCombo::sounds_of"),
    method<zge::plain<&MeleeCombo::reset>>(0x5e13e0, "heroes::MeleeCombo::reset"),
    method<zge::plain<&MeleeCombo::unknown_08_of_step>>(0x5e1400, "heroes::MeleeCombo::unknown_08_of_step"),
    method<zge::plain<&MeleeCombo::construct>>(0x5e1420, "heroes::MeleeCombo::construct"),
    method<zge::plain<&MeleeCombo::can_go_on>>(0x5e1510, "heroes::MeleeCombo::can_go_on"),
    method<zge::plain<&MeleeCombo::want>>(0x5e15d0, "heroes::MeleeCombo::want"),
    method<zge::plain<&MeleeCombo::damage>>(0x5e1600, "heroes::MeleeCombo::damage"),
    method<zge::plain<&MeleeCombo::start_step>>(0x5e1690, "heroes::MeleeCombo::start_step"),
    method<zge::plain<&MeleeCombo::hurt_thing>>(0x5e17e0, "heroes::MeleeCombo::hurt_thing"),
    method<zge::plain<&MeleeCombo::begin>>(0x5e19c0, "heroes::MeleeCombo::begin"),
    method<zge::plain<&MeleeCombo::go_on>>(0x5e19e0, "heroes::MeleeCombo::go_on"),
    method<zge::plain<&MeleeCombo::hurt_fighter>>(0x5e1ab0, "heroes::MeleeCombo::hurt_fighter"),
    function<&is_start_event>(0x5e1210, "heroes::is_start_event"),
    function<&limb_of_event>(0x5e1240, "heroes::limb_of_event"),
    function<&set_bit>(0x5e1160, "heroes::set_bit"),
    function<&take_lowest_bit>(0x5e11d0, "heroes::take_lowest_bit"),
    function<&remember_direction>(0x5e1300, "heroes::remember_direction"),
    method<&play_scene_of>(0x5d5fa0, "heroes::play_scene_of"),
    method<&take_damage_of>(0x5d6530, "heroes::take_damage_of"),
    method<&choose_vault_target>(0x5d5ca0, "heroes::choose_vault_target"),
    method<&vault_target>(0x5d5cb0, "heroes::vault_target"),
    method<&unknown_51>(0x5d5ce0, "heroes::unknown_51"),
    method<&unknown_75_of>(0x5d5d50, "heroes::unknown_75_of"),
    method<&unknown_64_of>(0x5d6850, "heroes::unknown_64_of"),
    method<&recoils_of>(0x5d68d0, "heroes::recoils_of"),
    method<&maximum_health_of_nightcrawler>(0x5d8900, "heroes::maximum_health_of_nightcrawler"),
    method<&add_unknown_fc6>(0x5d87c0, "heroes::add_unknown_fc6"),
    method<&remove_unknown_fc6>(0x5d87d0, "heroes::remove_unknown_fc6"),
    method<&play_of_kind>(0x5d88d0, "heroes::play_of_kind"),
    function<&quick_teleport_speed>(0x5d5f60, "heroes::quick_teleport_speed"),
};

constexpr port::Binding kHeroBody[] = {
    method<zge::plain<&Hero::receive_message>>(0x5ce2c0, "heroes::Hero::receive_message"),
    method<&create>(0x5cf340, "heroes::create"),
    method<&move_capsule>(0x5ced60, "heroes::move_capsule"),
    method<&make_capsule>(0x5cf080, "heroes::make_capsule"),
    method<&end_capsule>(0x5cd9a0, "heroes::end_capsule"),
    method<&make_cloth>(0x5ccca0, "heroes::make_cloth"),
    method<&respawn_at>(0x5ce0a0, "heroes::respawn_at"),
    method<&respawn_near>(0x5ce0f0, "heroes::respawn_near"),
    method<&play_scene_of_message>(0x5cd1c0, "heroes::play_scene_of_message"),
    method<&make_attack_state>(0x5e12b0, "heroes::make_attack_state"),
    function<&is_solid>(0x5cd620, "heroes::is_solid"),
    method<&overlap_of>(0x5cd920, "heroes::overlap_of"),
    method<&constraints_of<&choose_constraints>>(0x5ce940, "heroes::choose_constraints"),
    method<&constraints_of<&choose_constraints_of_nightcrawler>>(0x5d8270, "heroes::choose_constraints_of_nightcrawler"),
    method<&contact_of>(0x5cebd0, "heroes::contact_of"),
    method<&contact_of_nightcrawler>(0x5d67b0, "heroes::contact_of_nightcrawler"),
    method<&push_of>(0x5cd850, "heroes::push_of"),
};

constexpr port::Binding kIceman[] = {
    method<zge::plain<&Iceman::create_effects>>(0x5d0780, "heroes::Iceman::create_effects"),
    method<zge::plain<&Iceman::freeze_pose>>(0x5d0f40, "heroes::Iceman::freeze_pose"),
    method<zge::plain<&Iceman::blend>>(0x5d1280, "heroes::Iceman::blend"),
    method<zge::plain<&Iceman::set_direction_weights>>(0x5d1810, "heroes::Iceman::set_direction_weights"),
    method<zge::plain<&Iceman::respawn>>(0x5d2580, "heroes::Iceman::respawn"),
    method<zge::plain<&Iceman::update>>(0x5d4130, "heroes::Iceman::update"),
    method<&feel_walls_of>(0x5d0c80, "heroes::feel_walls_of"),
    method<&take_damage_of_iceman>(0x5d2770, "heroes::take_damage_of_iceman"),
    method<zge::plain<&Iceman::plough>>(0x5d5130, "heroes::Iceman::plough"),
    method<zge::plain<&Iceman::find_walls>>(0x5d2b90, "heroes::Iceman::find_walls"),
    method<zge::plain<&Iceman::throw_hail>>(0x5d37d0, "heroes::Iceman::throw_hail"),
    function<&place_of_wound>(0x5dab80, "heroes::place_of_wound"),
};

constexpr port::Binding kWolverine[] = {
    method<zge::plain<&Wolverine::receive_message>>(0x5dc2b0, "heroes::Wolverine::receive_message"),
    method<zge::plain<&Wolverine::update_fury>>(0x5dc860, "heroes::Wolverine::update_fury"),
    method<zge::plain<&Wolverine::update_healing>>(0x5df940, "heroes::Wolverine::update_healing"),
    method<zge::plain<&Wolverine::update>>(0x5dfb30, "heroes::Wolverine::update"),
    method<&take_damage_of_wolverine>(0x5dd8e0, "heroes::take_damage_of_wolverine"),
    method<zge::plain<&Wolverine::fight>>(0x5ddfb0, "heroes::Wolverine::fight"),
    method<zge::plain<&Wolverine::open_wound>>(0x5dd6a0, "heroes::Wolverine::open_wound"),
};

constexpr port::Binding kLife[] = {
    method<&construct>(0x5cf860, "heroes::construct"),
    method<&destroy>(0x5cfed0, "heroes::destroy"),
    method<&construct_wolverine>(0x5dcb20, "heroes::construct_wolverine"),
    method<&destroy_wolverine>(0x5dbee0, "heroes::destroy_wolverine"),
    method<&create_wolverine>(0x5ddeb0, "heroes::create_wolverine"),
    method<&reset_wolverine>(0x5dc170, "heroes::reset_wolverine"),
    method<&make_wounds>(0x5dd4f0, "heroes::make_wounds"),
    method<&make_hit_spheres>(0x5dcbf0, "heroes::make_hit_spheres"),
    method<&construct_nightcrawler>(0x5d8680, "heroes::construct_nightcrawler"),
    method<&destroy_nightcrawler>(0x5da3d0, "heroes::destroy_nightcrawler"),
    method<&create_nightcrawler>(0x5d8db0, "heroes::create_nightcrawler"),
    method<&request_teleport_picture>(0x5d69f0, "heroes::request_teleport_picture"),
    method<&make_caster>(0x5d8d20, "heroes::make_caster"),
    method<&construct_iceman>(0x5d48d0, "heroes::construct_iceman"),
    method<&destroy_iceman>(0x5d4cf0, "heroes::destroy_iceman"),
    method<&create_iceman>(0x5d4e80, "heroes::create_iceman"),
    method<&end_iceman>(0x5d50e0, "heroes::end_iceman"),
    method<&forget_pose>(0x5d4f80, "heroes::forget_pose"),
    method<&make_layers>(0x5d44a0, "heroes::make_layers"),
    method<&make_ray_phantom>(0x5d1d40, "heroes::make_ray_phantom"),
    method<&switch_trail>(0x5d2b10, "heroes::switch_trail"),
    method<&make_shape>(0x5dce20, "heroes::make_shape"),
    method<&make_shape_of_nightcrawler>(0x5d8940, "heroes::make_shape_of_nightcrawler"),
    method<&end_wolverine_camera>(0x5cc300, "heroes::end_wolverine_camera"),
    method<&delete_camera>(0x5cc350, "heroes::delete_camera"),
    method<&make_sound_set>(0x5cca20, "heroes::make_sound_set"),
    method<&destroy_shadow_sounds>(0x5d5d80, "heroes::destroy_shadow_sounds"),
    method<&destroy_beam_sounds>(0x5d05d0, "heroes::destroy_beam_sounds"),
    method<&make_nightcrawler_sounds>(0x5d6d40, "heroes::make_nightcrawler_sounds"),
    method<&destroy_nightcrawler_sounds>(0x5d6df0, "heroes::destroy_nightcrawler_sounds"),
    method<&make_wolverine_sounds>(0x5da870, "heroes::make_wolverine_sounds"),
    method<&destroy_wolverine_sounds>(0x5da920, "heroes::destroy_wolverine_sounds"),
    method<&destroy_iceman_sounds>(0x5d2060, "heroes::destroy_iceman_sounds"),
    method<&make_nightcrawler_playing>(0x5d7010, "heroes::make_nightcrawler_playing"),
    method<&destroy_nightcrawler_playing>(0x5d7250, "heroes::destroy_nightcrawler_playing"),
    method<&make_wolverine_playing>(0x5dbd40, "heroes::make_wolverine_playing"),
    method<&destroy_wolverine_playing>(0x5dbe30, "heroes::destroy_wolverine_playing"),
    method<&destroy_iceman_playing>(0x5d3ea0, "heroes::destroy_iceman_playing"),
    method<&update_flight_sound>(0x5d2420, "heroes::update_flight_sound"),
    method<&update_wolverine_sounds>(0x5daa50, "heroes::update_wolverine_sounds"),
    method<&load_wolverine_sounds>(0x5db870, "heroes::load_wolverine_sounds"),
    method<&read_character>(0x5cdf20, "heroes::read_character"),
    method<&load_bamf_sounds>(0x5d6bb0, "heroes::load_bamf_sounds"),
    method<&load_set_of_wolverine>(0x5db850, "heroes::load_set_of_wolverine"),
    method<&meet_ice_wall>(0x5d0700, "heroes::meet_ice_wall"),
    method<&add_ray_hit>(0x5d2490, "heroes::add_ray_hit"),
    method<&find_ledge>(0x5d7170, "heroes::find_ledge"),
    method<&is_visible>(0x5d5690, "heroes::is_visible"),
    method<&share_bodies>(0x5d0190, "heroes::share_bodies"),
    method<&add_shake>(0x5dbdf0, "heroes::add_shake"),
    method<&update_nightcrawler_look>(0x5d8a60, "heroes::update_nightcrawler_look"),
    method<&set_unknown_d88>(0x5cc8a0, "heroes::set_unknown_d88"),
    method<&unknown_part_44>(0x5cfd90, "heroes::unknown_part_44"),
    method<&heading_of>(0x5cfea0, "heroes::heading_of"),
    method<&same_as_slot_10>(0x5dc000, "heroes::same_as_slot_10"),
    method<&same_as_slot_50>(0x5d4bb0, "heroes::same_as_slot_50"),
    method<&unknown_66_of>(0x5dbff0, "heroes::unknown_66_of"),
    method<&forget_choice>(0x5d58e0, "heroes::forget_choice"),
    method<&choose_again>(0x5d5e20, "heroes::choose_again"),
    method<&new_target_entry>(0x5d5e00, "heroes::new_target_entry"),
    method<&hide_pictures>(0x5d5960, "heroes::hide_pictures"),
    method<&is_explosion>(0x5da7a0, "heroes::is_explosion"),
    method<&forget_aims>(0x5d02e0, "heroes::forget_aims"),
    method<&read_aim_axes_of>(0x5d0390, "heroes::read_aim_axes_of"),
    method<&glide_to>(0x5d0420, "heroes::glide_to"),
    method<&aimed_target>(0x5d0550, "heroes::aimed_target"),
    method<&read_aim_frame>(0x5d0660, "heroes::read_aim_frame"),
    method<&maximum_health_of_iceman>(0x5d4ca0, "heroes::maximum_health_of_iceman"),
    method<&delete_hero<Wolverine, &destroy_wolverine>>(0x5dcbd0, "heroes::delete_hero<Wolverine>"),
    method<&delete_hero<Nightcrawler, &destroy_nightcrawler>>(0x5da630, "heroes::delete_hero<Nightcrawler>"),
    method<&delete_hero<Iceman, &destroy_iceman>>(0x5d50c0, "heroes::delete_hero<Iceman>"),
    method<&load_set<0x50e9f0>>(0x5cca80, "heroes::load_set<0x50e9f0>"),
    method<&load_set<0x608cd0>>(0x5d2390, "heroes::load_set<0x608cd0>"),
    method<&load_set<0x50e970>>(0x5d5d60, "heroes::load_set<0x50e970>"),
    method<&load_set<0x6086f0>>(0x5d6f80, "heroes::load_set<0x6086f0>"),
    method<&value<0x8d7f00>>(0x5cfe80, "heroes::value<0x8d7f00>"),
    method<&value<0x8d7f08>>(0x5d4b90, "heroes::value<0x8d7f08>"),
    method<&value<0x8d7f0c>>(0x5d8790, "heroes::value<0x8d7f0c>"),
    method<&value<0x8d7f10>>(0x5dbfc0, "heroes::value<0x8d7f10>"),
    method<&bone_place_of<"IceTrail"_id>>(0x5d4bc0, "heroes::bone_place_of<IceTrail>"),
    method<&bone_matrix_of<"IceTrail"_id>>(0x5d4be0, "heroes::bone_matrix_of<IceTrail>"),
    function<&load_attack_sounds>(0x5cdf50, "heroes::load_attack_sounds"),
    function<&aim_throw>(0x5dd030, "heroes::aim_throw"),
    method<zge::plain<&Hero::refresh_animation>>(0x5cc370, "heroes::Hero::refresh_animation"),
    method<zge::plain<&Hero::supported>>(0x5cde30, "heroes::Hero::supported"),
    method<zge::plain<&Nightcrawler::fight>>(0x5d9b10, "heroes::Nightcrawler::fight"),
    method<zge::plain<&Nightcrawler::take_health>>(0x5d80e0, "heroes::Nightcrawler::take_health"),
    method<zge::plain<&TargetPictures::construct>>(0x5d5e50, "heroes::TargetPictures::construct"),
    method<zge::plain<&TargetPictures::destroy>>(0x5d71f0, "heroes::TargetPictures::destroy"),
    method<zge::plain<&TargetPictures::show>>(0x5d58f0, "heroes::TargetPictures::show"),
    method<zge::plain<&TargetChoice::construct>>(0x5d64f0, "heroes::TargetChoice::construct"),
    method<zge::plain<&TargetChoice::construct_for>>(0x5d5890, "heroes::TargetChoice::construct_for"),
    method<&filter_of<11>>(0x5cc840, "heroes::filter_of<11>"),
    method<&filter_of<13>>(0x5cc850, "heroes::filter_of<13>"),
    method<&filter_of<14>>(0x5cc860, "heroes::filter_of<14>"),
};

constexpr port::Binding kTargets[] = {
    method<&delete_list<0x7cc9c4>>(0x5d5e30, "heroes::delete_list<0x7cc9c4>"),
    method<&delete_list<0x7cc9c4>>(0x5e2c10, "heroes::delete_list<0x7cc9c4>"),
    method<&delete_list<0x7cd59c>>(0x5e35e0, "heroes::delete_list<0x7cd59c>"),
    method<&delete_list<0x7cd544>>(0x5e3cc0, "heroes::delete_list<0x7cd544>"),
    method<&end_list<0x7cc9c4>>(0x5e2720, "heroes::end_list<0x7cc9c4>"),
    method<&end_list<0x7cd414>>(0x5e2850, "heroes::end_list<0x7cd414>"),
    method<&end_list<0x7cd544>>(0x5e2c60, "heroes::end_list<0x7cd544>"),
    method<&make_locking_list<0x7cd4dc>>(0x5e2b30, "heroes::make_locking_list<0x7cd4dc>"),
    method<&make_locking_list<0x7cd544>>(0x5e2c40, "heroes::make_locking_list<0x7cd544>"),
    method<&same_as_slot<19>>(0x5e2770, "heroes::same_as_slot<19>"),
    method<&same_as_slot<17>>(0x5e2d10, "heroes::same_as_slot<17>"),
    method<&new_entry>(0x5e0bc0, "heroes::new_entry"),
    method<&delete_entry>(0x5e0bf0, "heroes::delete_entry"),
    method<&delete_combo>(0x5e14f0, "heroes::delete_combo"),
    method<&delete_attack_state>(0x5e12e0, "heroes::delete_attack_state"),
    function<&is_bit_set>(0x5e11a0, "heroes::is_bit_set"),
    function<&clear_bit>(0x5e1180, "heroes::clear_bit"),
    function<&clear_bits>(0x5e11c0, "heroes::clear_bits"),
    function<&forget_level>(0x5e0ba0, "heroes::forget_level"),
    method<&is_grab_active>(0x5e3600, "heroes::is_grab_active"),
    method<&frame_of_grab>(0x5e3610, "heroes::frame_of_grab"),
    method<&word_at_c>(0x5e3620, "heroes::word_at_c"),
    method<&delete_grab>(0x5e3630, "heroes::delete_grab"),
    method<&add_grabs_of_new>(0x5e38a0, "heroes::add_grabs_of_new"),
    function<&join_targets>(0x5e2f90, "heroes::join_targets"),
    function<&join_lists>(0x5e3020, "heroes::join_lists"),
    function<&leave_targets>(0x5e2d20, "heroes::leave_targets"),
    function<&leave_lists>(0x5e2dc0, "heroes::leave_lists"),
    function<&update_register>(0x5e2e30, "heroes::update_register"),
    function<&destroy_register>(0x5e30b0, "heroes::destroy_register"),
    function<&sort_by_score>(0x5e3200, "heroes::sort_by_score"),
    function<&sort_by>(0x5e2030, "heroes::sort_by"),
    function<&judge_edge>(0x5e0070, "heroes::judge_edge"),
    function<&choose_edges>(0x5e0a60, "heroes::choose_edges"),
    function<&collect_edges>(0x5e0770, "heroes::collect_edges"),
    function<&collect_edges_of_level>(0x5e0a00, "heroes::collect_edges_of_level"),
    function<&make_edges>(0x5e0a20, "heroes::make_edges"),
    function<&end_edges>(0x5dff70, "heroes::end_edges"),
    function<&delete_edge>(0x5dff50, "heroes::delete_edge"),
    method<&add_wall_hit>(0x5e0b00, "heroes::add_wall_hit"),
    function<&make_grab_targets>(0x5e38e0, "heroes::make_grab_targets"),
    function<&end_grab_targets>(0x5e36a0, "heroes::end_grab_targets"),
    function<&find_grab_place>(0x5e3730, "heroes::find_grab_place"),
    function<&add_grab_place>(0x5e3770, "heroes::add_grab_place"),
    function<&has_grab_place>(0x5e3820, "heroes::has_grab_place"),
    function<&add_grab_places>(0x5e3860, "heroes::add_grab_places"),
    method<zge::plain<&TargetList::construct_base>>(0x5e34c0, "heroes::TargetList::construct_base"),
    method<zge::plain<&TargetList::destroy>>(0x5e34f0, "heroes::TargetList::destroy"),
    method<zge::plain<&TargetList::add>>(0x5e33e0, "heroes::TargetList::add"),
    method<zge::plain<&TargetList::remove>>(0x5e32f0, "heroes::TargetList::remove"),
    method<zge::plain<&TargetList::score_all>>(0x5e3450, "heroes::TargetList::score_all"),
    method<zge::plain<&TargetList::clear_found>>(0x5e3380, "heroes::TargetList::clear_found"),
    method<zge::plain<&TargetList::update>>(0x5e31d0, "heroes::TargetList::update"),
    method<zge::plain<&TargetList::sort>>(0x5e3360, "heroes::TargetList::sort"),
    method<zge::plain<&TargetList::at>>(0x5e3390, "heroes::TargetList::at"),
    method<zge::plain<&TargetList::index_of>>(0x5e33b0, "heroes::TargetList::index_of"),
    method<zge::plain<&TargetList::entity_at>>(0x5e23e0, "heroes::TargetList::entity_at"),
    method<zge::plain<&TargetList::index_of_entity>>(0x5e2400, "heroes::TargetList::index_of_entity"),
    method<zge::plain<&EntityEntry::construct>>(0x5e23c0, "heroes::EntityEntry::construct"),
    method<zge::plain<&LockingList::remove_and_check>>(0x5e2af0, "heroes::LockingList::remove_and_check"),
    method<zge::plain<&LockingList::remove_and_check_17>>(0x5e2c70, "heroes::LockingList::remove_and_check_17"),
    method<zge::plain<&LockingList::check_chosen>>(0x5e2b50, "heroes::LockingList::check_chosen"),
    method<zge::plain<&LockingList::check_chosen_17>>(0x5e2cd0, "heroes::LockingList::check_chosen_17"),
    method<zge::plain<&LockingList::chosen_entity>>(0x5e2b10, "heroes::LockingList::chosen_entity"),
    method<zge::plain<&LockingList::chosen_target>>(0x5e2b20, "heroes::LockingList::chosen_target"),
    method<zge::plain<&LockingList::choose>>(0x5e2b90, "heroes::LockingList::choose"),
    method<zge::plain<&LockingList::choose_entity>>(0x5e2bd0, "heroes::LockingList::choose_entity"),
    method<zge::plain<&EnemyEntry::construct>>(0x5e1f00, "heroes::EnemyEntry::construct"),
    method<zge::plain<&EnemyList::construct_enemies>>(0x5e2100, "heroes::EnemyList::construct_enemies"),
    method<zge::plain<&EnemyList::accepts>>(0x5e1f70, "heroes::EnemyList::accepts"),
    method<zge::plain<&EnemyList::make>>(0x5e1fe0, "heroes::EnemyList::make"),
    method<zge::plain<&EnemyList::release>>(0x5e2120, "heroes::EnemyList::release"),
    method<zge::plain<&EnemyList::score>>(0x5e2140, "heroes::EnemyList::score"),
    method<zge::plain<&EnemyList::sort_enemies>>(0x5e2320, "heroes::EnemyList::sort_enemies"),
    method<zge::plain<&EnemyList::first>>(0x5e2350, "heroes::EnemyList::first"),
    method<zge::plain<&IcemanList::construct_for>>(0x5e28d0, "heroes::IcemanList::construct_for"),
    method<zge::plain<&IcemanList::accepts>>(0x5e2860, "heroes::IcemanList::accepts"),
    method<zge::plain<&IcemanList::prepare>>(0x5e2960, "heroes::IcemanList::prepare"),
    method<zge::plain<&IcemanList::score>>(0x5e2990, "heroes::IcemanList::score"),
    method<zge::plain<&Edge::construct>>(0x5dffd0, "heroes::Edge::construct"),
    method<zge::plain<&Edge::destroy>>(0x5e0740, "heroes::Edge::destroy"),
    method<zge::plain<&Edge::nearest>>(0x5e0620, "heroes::Edge::nearest"),
    method<zge::plain<&Edge::length>>(0x5e06e0, "heroes::Edge::length"),
    method<zge::plain<&TeleportList::construct_for>>(0x5e0c00, "heroes::TeleportList::construct_for"),
    method<zge::plain<&TeleportList::end>>(0x5e0d30, "heroes::TeleportList::end"),
    method<zge::plain<&TeleportList::delete_list>>(0x5e1010, "heroes::TeleportList::delete_list"),
    method<zge::plain<&TeleportList::prepare>>(0x5e0d80, "heroes::TeleportList::prepare"),
    method<zge::plain<&TeleportList::add>>(0x5e0b80, "heroes::TeleportList::add"),
    method<zge::plain<&GrabTarget::construct>>(0x5e3650, "heroes::GrabTarget::construct"),
    method<zge::plain<&GrabTarget::destroy>>(0x5e37e0, "heroes::GrabTarget::destroy"),
    method<zge::plain<&GrabTarget::read_place>>(0x5e3700, "heroes::GrabTarget::read_place"),
};

constexpr port::Binding kAttackTargets[] = {
    function<&can_be_hit>(0x5e3c60, "heroes::can_be_hit"),
    method<&make_target_camera>(0x5e3b80, "heroes::make_target_camera"),
    method<&delete_target_camera>(0x5e3bc0, "heroes::delete_target_camera"),
    method<zge::plain<&TargetList::update>>(0x5e49d0, "heroes::TargetList::update"),
    method<zge::plain<&TargetChoice::look>>(0x5e3b50, "heroes::TargetChoice::look"),
    method<zge::plain<&TargetChoice::can_hit>>(0x5e3ad0, "heroes::TargetChoice::can_hit"),
    method<zge::plain<&TargetChoice::can_vault>>(0x5e4ab0, "heroes::TargetChoice::can_vault"),
    method<zge::plain<&TargetChoice::score_to_hit>>(0x5e3960, "heroes::TargetChoice::score_to_hit"),
    method<zge::plain<&TargetChoice::score_to_vault>>(0x5e49e0, "heroes::TargetChoice::score_to_vault"),
    method<zge::plain<&AttackList::construct_for>>(0x5e3bf0, "heroes::AttackList::construct_for"),
    method<zge::plain<&AttackList::accepts>>(0x5e4510, "heroes::AttackList::accepts"),
    method<zge::plain<&AttackList::score>>(0x5e3ec0, "heroes::AttackList::score"),
    method<zge::plain<&AttackList::search>>(0x5e3ce0, "heroes::AttackList::search"),
    method<zge::plain<&AttackList::turn>>(0x5e41d0, "heroes::AttackList::turn"),
    method<zge::plain<&AttackList::choose_nearest>>(0x5e45a0, "heroes::AttackList::choose_nearest"),
};

constexpr port::Binding kScenes[] = {
    method<zge::plain<&SceneInstance::construct_base>>(0x5e5480, "heroes::SceneInstance::construct_base"),
    method<zge::plain<&SceneInstance::destroy_base>>(0x5e5510, "heroes::SceneInstance::destroy_base"),
    method<zge::plain<&SceneInstance::construct_free>>(0x5e5a00, "heroes::SceneInstance::construct_free"),
    method<zge::plain<&SceneInstance::construct_with_reference>>(0x5e5a80, "heroes::SceneInstance::construct_with_reference"),
    method<zge::plain<&SceneInstance::release_base>>(0x5e5910, "heroes::SceneInstance::release_base"),
    method<zge::plain<&SceneInstance::release_free>>(0x5e59a0, "heroes::SceneInstance::release_free"),
    method<zge::plain<&SceneInstance::release_with_reference>>(0x5e5b80, "heroes::SceneInstance::release_with_reference"),
    method<zge::plain<&SceneInstance::play_within>>(0x5e5870, "heroes::SceneInstance::play_within"),
    method<zge::plain<&SceneInstance::play_within_with_reference>>(0x5e5bc0, "heroes::SceneInstance::play_within_with_reference"),
    method<zge::plain<&SceneInstance::add_watcher>>(0x5e5350, "heroes::SceneInstance::add_watcher"),
    method<zge::plain<&SceneInstance::tell_watchers>>(0x5e4cc0, "heroes::SceneInstance::tell_watchers"),
    method<zge::plain<&SceneInstance::object_of>>(0x5e4b30, "heroes::SceneInstance::object_of"),
    method<zge::plain<&SceneInstance::start_track>>(0x5e4c70, "heroes::SceneInstance::start_track"),
    method<zge::plain<&SceneInstance::find_object>>(0x5e58f0, "heroes::SceneInstance::find_object"),
    method<zge::plain<&SceneInstance::find_object_by_reference>>(0x5e5ae0, "heroes::SceneInstance::find_object_by_reference"),
    method<zge::plain<&SceneInstance::make_object>>(0x5e4d30, "heroes::SceneInstance::make_object"),
    method<zge::plain<&SceneInstance::make_picture>>(0x5e50f0, "heroes::SceneInstance::make_picture"),
    method<zge::plain<&SceneInstance::release_object>>(0x5e5150, "heroes::SceneInstance::release_object"),
    method<zge::plain<&SceneInstance::all_children_done>>(0x5e5230, "heroes::SceneInstance::all_children_done"),
    method<zge::plain<&SceneInstance::done>>(0x5e51c0, "heroes::SceneInstance::done"),
    method<zge::plain<&SceneInstance::pause>>(0x5e5290, "heroes::SceneInstance::pause"),
    method<zge::plain<&SceneInstance::go_on>>(0x5e52f0, "heroes::SceneInstance::go_on"),
    method<zge::plain<&SceneInstance::child_count>>(0x5e53e0, "heroes::SceneInstance::child_count"),
    method<zge::plain<&SceneInstance::child_at>>(0x5e53f0, "heroes::SceneInstance::child_at"),
    method<&forget_child>(0x5e53a0, "heroes::forget_child"),
    function<&end_all_scenes>(0x5e4af0, "heroes::end_all_scenes"),
    method<&start_scene>(0x5e4cb0, "heroes::start_scene"),
    method<&set_reference>(0x5e5ac0, "heroes::set_reference"),
    function<&find_object_of>(0x5e5660, "heroes::find_object_of"),
    method<&place_free_scene>(0x5e5940, "heroes::place_free_scene"),
    function<&new_scene<0x8d7fc0>>(0x5e5440, "heroes::new_scene<0x8d7fc0>"),
    function<&new_scene<0x8d7fe4>>(0x5e5970, "heroes::new_scene<0x8d7fe4>"),
    function<&new_scene<0x8d8008>>(0x5e5b50, "heroes::new_scene<0x8d8008>"),
    method<&construct_advance_event>(0x5e5ef0, "heroes::construct_advance_event"),
    method<&construct_idle_event>(0x5e5f60, "heroes::construct_idle_event"),
    method<&construct_select_event>(0x5e6500, "heroes::construct_select_event"),
    method<&construct_blur_start>(0x5e6840, "heroes::construct_blur_start"),
    method<&construct_blur_stop>(0x5e68a0, "heroes::construct_blur_stop"),
    method<&construct_shake_event>(0x5e6a90, "heroes::construct_shake_event"),
    method<&construct_spline_event>(0x5e6b20, "heroes::construct_spline_event"),
    method<&construct_apply_damage>(0x5e7370, "heroes::construct_apply_damage"),
    method<&construct_add_rule>(0x5e73f0, "heroes::construct_add_rule"),
    method<&construct_reset_rules>(0x5e74e0, "heroes::construct_reset_rules"),
    method<&construct_add_threshold>(0x5e7540, "heroes::construct_add_threshold"),
    method<&construct_reset_thresholds>(0x5e7590, "heroes::construct_reset_thresholds"),
    method<&construct_sound_event>(0x5e7c90, "heroes::construct_sound_event"),
    function<&make_advance_event>(0x5e6060, "heroes::make_advance_event"),
    function<&make_idle_event>(0x5e61f0, "heroes::make_idle_event"),
    function<&make_disable_event>(0x5e6340, "heroes::make_disable_event"),
    function<&make_enable_event>(0x5e63e0, "heroes::make_enable_event"),
    function<&make_select_event>(0x5e66e0, "heroes::make_select_event"),
    function<&make_blur_start>(0x5e6900, "heroes::make_blur_start"),
    function<&make_blur_stop>(0x5e69b0, "heroes::make_blur_stop"),
    function<&make_shake_event>(0x5e6d20, "heroes::make_shake_event"),
    function<&make_spline_event>(0x5e6f50, "heroes::make_spline_event"),
    function<&make_apply_damage>(0x5e77d0, "heroes::make_apply_damage"),
    function<&make_add_rule>(0x5e7890, "heroes::make_add_rule"),
    function<&make_reset_rules>(0x5e7a60, "heroes::make_reset_rules"),
    function<&make_add_threshold>(0x5e7ad0, "heroes::make_add_threshold"),
    function<&make_reset_thresholds>(0x5e7b60, "heroes::make_reset_thresholds"),
    function<&make_sound_event>(0x5e7dd0, "heroes::make_sound_event"),
    method<&release_event<0x8d8098>>(0x5e6480, "heroes::release_event<0x8d8098>"),
    method<&release_event<0x8d80bc>>(0x5e64a0, "heroes::release_event<0x8d80bc>"),
    method<&release_event<0x8d80e0>>(0x5e64c0, "heroes::release_event<0x8d80e0>"),
    method<&release_event<0x8d8104>>(0x5e64e0, "heroes::release_event<0x8d8104>"),
    method<&release_event<0x8d8128>>(0x5e6800, "heroes::release_event<0x8d8128>"),
    method<&release_event<0x8d814c>>(0x5e6a50, "heroes::release_event<0x8d814c>"),
    method<&release_event<0x8d8170>>(0x5e6a70, "heroes::release_event<0x8d8170>"),
    method<&release_event<0x8d8194>>(0x5e7110, "heroes::release_event<0x8d8194>"),
    method<&release_event<0x8d81b8>>(0x5e7130, "heroes::release_event<0x8d81b8>"),
    method<&release_event<0x8d8224>>(0x5e7bd0, "heroes::release_event<0x8d8224>"),
    method<&release_event<0x8d8248>>(0x5e7bf0, "heroes::release_event<0x8d8248>"),
    method<&release_event<0x8d8290>>(0x5e7c30, "heroes::release_event<0x8d8290>"),
    method<&release_event<0x8d82b4>>(0x5e7c50, "heroes::release_event<0x8d82b4>"),
    method<&release_event<0x8d82d8>>(0x5e7c70, "heroes::release_event<0x8d82d8>"),
    method<&release_sound_event>(0x5e7f20, "heroes::release_sound_event"),
    function<&read_damage_source>(0x5e75f0, "heroes::read_damage_source"),
    function<&read_damage_kind>(0x5e76e0, "heroes::read_damage_kind"),
    method<zge::plain<&SelectEvent::fire>>(0x5e65a0, "heroes::SelectEvent::fire"),
    method<zge::plain<&BlurEvent::fire_start>>(0x5e6820, "heroes::BlurEvent::fire_start"),
    method<zge::plain<&BlurEvent::fire_stop>>(0x5e6830, "heroes::BlurEvent::fire_stop"),
    method<zge::plain<&ShakeEvent::fire>>(0x5e6eb0, "heroes::ShakeEvent::fire"),
    method<zge::plain<&SplineEvent::fire>>(0x5e6ba0, "heroes::SplineEvent::fire"),
    method<zge::plain<&ApplyDamageEvent::fire>>(0x5e7190, "heroes::ApplyDamageEvent::fire"),
    method<zge::plain<&AddRuleEvent::fire>>(0x5e7200, "heroes::AddRuleEvent::fire"),
    method<zge::plain<&RulesEvent::fire_reset>>(0x5e72d0, "heroes::RulesEvent::fire_reset"),
    method<zge::plain<&RulesEvent::fire_add_threshold>>(0x5e7300, "heroes::RulesEvent::fire_add_threshold"),
    method<zge::plain<&RulesEvent::fire_reset_thresholds>>(0x5e7340, "heroes::RulesEvent::fire_reset_thresholds"),
    method<zge::plain<&SoundEvent::fire>>(0x5e7d30, "heroes::SoundEvent::fire"),
};
constexpr port::Binding kCommands[] = {
    method<zge::plain<&Commands::construct>>(0x5830d0, "heroes::Commands::construct"),
    method<zge::plain<&Commands::destroy>>(0x583440, "heroes::Commands::destroy"),
    method<zge::plain<&Commands::update>>(0x583460, "heroes::Commands::update"),
    method<zge::plain<&Commands::change_from>>(0x583780, "heroes::Commands::change_from"),
    method<zge::plain<&Commands::set>>(0x582850, "heroes::Commands::set"),
    method<zge::plain<&Commands::advance>>(0x582390, "heroes::Commands::advance"),
    method<zge::plain<&Commands::leave>>(0x5823c0, "heroes::Commands::leave"),
    method<zge::plain<&Commands::enter>>(0x582440, "heroes::Commands::enter"),
    method<zge::plain<&Commands::is_dying>>(0x5827b0, "heroes::Commands::is_dying"),
    method<zge::plain<&Commands::mask_of>>(0x5824c0, "heroes::Commands::mask_of"),
    method<zge::plain<&Commands::seconds_as>>(0x5824d0, "heroes::Commands::seconds_as"),
    method<zge::plain<&Commands::is_held>>(0x582830, "heroes::Commands::is_held"),
    method<zge::plain<&Commands::read_sticks>>(0x582c10, "heroes::Commands::read_sticks"),
    method<zge::plain<&Commands::read_held>>(0x583070, "heroes::Commands::read_held"),
    method<zge::plain<&Commands::update_held>>(0x5825a0, "heroes::Commands::update_held"),
    method<zge::plain<&Commands::update_directions>>(0x582d90, "heroes::Commands::update_directions"),
    function<&direction_of>(0x5824f0, "heroes::direction_of"),
    function<&vector_of_direction>(0x5828f0, "heroes::vector_of_direction"),
};
constexpr port::Binding kIcemanCommands[] = {
    method<zge::plain<&IcemanCommands::construct_for>>(0x589290, "heroes::IcemanCommands::construct_for"),
    method<zge::plain<&IcemanCommands::destroy_iceman>>(0x5893b0, "heroes::IcemanCommands::destroy_iceman"),
    method<zge::plain<&IcemanCommands::delete_iceman>>(0x589580, "heroes::IcemanCommands::delete_iceman"),
    method<zge::plain<&IcemanCommands::start>>(0x5895a0, "heroes::IcemanCommands::start"),
    method<zge::plain<&IcemanCommands::stop>>(0x5894e0, "heroes::IcemanCommands::stop"),
    method<zge::plain<&IcemanCommands::update_all>>(0x587a20, "heroes::IcemanCommands::update_all"),
    method<zge::plain<&IcemanCommands::show_aim>>(0x589420, "heroes::IcemanCommands::show_aim"),
    method<zge::plain<&IcemanCommands::receive>>(0x587b70, "heroes::IcemanCommands::receive"),
    method<zge::plain<&IcemanCommands::vibrate>>(0x583af0, "heroes::IcemanCommands::vibrate"),
    method<zge::plain<&IcemanCommands::fall>>(0x583820, "heroes::IcemanCommands::fall"),
    method<zge::plain<&IcemanCommands::die>>(0x583cc0, "heroes::IcemanCommands::die"),
    method<zge::plain<&IcemanCommands::fly>>(0x587340, "heroes::IcemanCommands::fly"),
    method<zge::plain<&IcemanCommands::fly_normally>>(0x587ca0, "heroes::IcemanCommands::fly_normally"),
    method<zge::plain<&IcemanCommands::turn_around>>(0x584360, "heroes::IcemanCommands::turn_around"),
    method<zge::plain<&IcemanCommands::shoot_beam>>(0x585100, "heroes::IcemanCommands::shoot_beam"),
    method<zge::plain<&IcemanCommands::throw_hail>>(0x5868f0, "heroes::IcemanCommands::throw_hail"),
    method<zge::plain<&IcemanCommands::stumble>>(0x585bf0, "heroes::IcemanCommands::stumble"),
    method<zge::plain<&IcemanCommands::block>>(0x585e30, "heroes::IcemanCommands::block"),
    method<zge::plain<&IcemanCommands::stall>>(0x588670, "heroes::IcemanCommands::stall"),
    method<zge::plain<&IcemanCommands::crash>>(0x586d80, "heroes::IcemanCommands::crash"),
    method<zge::plain<&IcemanCommands::begin_flying>>(0x584100, "heroes::IcemanCommands::begin_flying"),
    method<zge::plain<&IcemanCommands::end_flying>>(0x584180, "heroes::IcemanCommands::end_flying"),
    method<zge::plain<&IcemanCommands::read_wants>>(0x583900, "heroes::IcemanCommands::read_wants"),
    method<zge::plain<&IcemanCommands::glide_to>>(0x583cf0, "heroes::IcemanCommands::glide_to"),
    method<zge::plain<&IcemanCommands::forget_cameras>>(0x583850, "heroes::IcemanCommands::forget_cameras"),
    method<zge::plain<&IcemanCommands::end_turn_camera>>(0x583870, "heroes::IcemanCommands::end_turn_camera"),
    method<zge::plain<&IcemanCommands::begin_hit_camera>>(0x583e80, "heroes::IcemanCommands::begin_hit_camera"),
    method<zge::plain<&IcemanCommands::end_hit_camera>>(0x583fd0, "heroes::IcemanCommands::end_hit_camera"),
    method<zge::plain<&IcemanCommands::update_hit_camera>>(0x5872e0, "heroes::IcemanCommands::update_hit_camera"),
    method<zge::plain<&IcemanCommands::quicken_recovery>>(0x583dd0, "heroes::IcemanCommands::quicken_recovery"),
    method<zge::plain<&IcemanCommands::is_near_wall>>(0x587200, "heroes::IcemanCommands::is_near_wall"),
    method<zge::plain<&IcemanCommands::update_targets>>(0x585a60, "heroes::IcemanCommands::update_targets"),
    method<zge::plain<&IcemanCommands::show_target>>(0x584050, "heroes::IcemanCommands::show_target"),
    method<zge::plain<&IcemanCommands::reset_aim>>(0x583c30, "heroes::IcemanCommands::reset_aim"),
    method<zge::plain<&IcemanCommands::aim_along>>(0x585510, "heroes::IcemanCommands::aim_along"),
    method<zge::plain<&IcemanCommands::aim_in_direction>>(0x588140, "heroes::IcemanCommands::aim_in_direction"),
    method<zge::plain<&IcemanCommands::aim_at_place>>(0x588aa0, "heroes::IcemanCommands::aim_at_place"),
    method<zge::plain<&IcemanCommands::aim_in_world>>(0x585820, "heroes::IcemanCommands::aim_in_world"),
    method<zge::plain<&IcemanCommands::read_velocity_of>>(0x585990, "heroes::IcemanCommands::read_velocity_of"),
    method<zge::plain<&IcemanCommands::update_reticle>>(0x588b50, "heroes::IcemanCommands::update_reticle"),
    function<&run_show_aim>(0x589560, "heroes::run_show_aim"),
    method<&play_one_of_two>(0x587280, "heroes::play_one_of_two"),
};
constexpr port::Binding kNightcrawlerCommands[] = {
    method<zge::plain<&NightcrawlerCommands::construct_for>>(0x5899a0, "heroes::NightcrawlerCommands::construct_for"),
    method<zge::plain<&NightcrawlerCommands::reset_times>>(0x5896d0, "heroes::NightcrawlerCommands::reset_times"),
    method<zge::plain<&NightcrawlerCommands::each_step_of>>(0x58bda0, "heroes::NightcrawlerCommands::each_step_of"),
    method<zge::plain<&NightcrawlerCommands::search_targets>>(0x58ab20, "heroes::NightcrawlerCommands::search_targets"),
    method<zge::plain<&NightcrawlerCommands::reset_view>>(0x58bf30, "heroes::NightcrawlerCommands::reset_view"),
    method<zge::plain<&NightcrawlerCommands::leave_attack>>(0x58a640, "heroes::NightcrawlerCommands::leave_attack"),
    method<zge::plain<&NightcrawlerCommands::leave_climbing>>(0x58a740, "heroes::NightcrawlerCommands::leave_climbing"),
    method<zge::plain<&NightcrawlerCommands::leave_moving>>(0x58a880, "heroes::NightcrawlerCommands::leave_moving"),
    method<zge::plain<&NightcrawlerCommands::leave_teleport>>(0x58d2e0, "heroes::NightcrawlerCommands::leave_teleport"),
    method<zge::plain<&NightcrawlerCommands::is_just_pressed>>(0x589920, "heroes::NightcrawlerCommands::is_just_pressed"),
    method<zge::plain<&NightcrawlerCommands::was_pressed>>(0x58b060, "heroes::NightcrawlerCommands::was_pressed"),
    method<zge::plain<&NightcrawlerCommands::is_direction_pressed>>(0x58c270, "heroes::NightcrawlerCommands::is_direction_pressed"),
    method<zge::plain<&NightcrawlerCommands::teleport_direction>>(0x58ae00, "heroes::NightcrawlerCommands::teleport_direction"),
    method<zge::plain<&NightcrawlerCommands::wants_punch>>(0x58d490, "heroes::NightcrawlerCommands::wants_punch"),
    method<zge::plain<&NightcrawlerCommands::wants_kick>>(0x58d580, "heroes::NightcrawlerCommands::wants_kick"),
    method<zge::plain<&NightcrawlerCommands::locks_and_punches>>(0x58d510, "heroes::NightcrawlerCommands::locks_and_punches"),
    method<zge::plain<&NightcrawlerCommands::locks_and_kicks>>(0x58d600, "heroes::NightcrawlerCommands::locks_and_kicks"),
    method<zge::plain<&NightcrawlerCommands::wants_to_hit>>(0x58d670, "heroes::NightcrawlerCommands::wants_to_hit"),
    method<zge::plain<&NightcrawlerCommands::wants_relocation>>(0x58d7b0, "heroes::NightcrawlerCommands::wants_relocation"),
    method<zge::plain<&NightcrawlerCommands::wants_teleport>>(0x58c150, "heroes::NightcrawlerCommands::wants_teleport"),
    method<zge::plain<&NightcrawlerCommands::aims_teleport>>(0x58c1a0, "heroes::NightcrawlerCommands::aims_teleport"),
    method<zge::plain<&NightcrawlerCommands::read_teleport_direction>>(0x58bd70, "heroes::NightcrawlerCommands::read_teleport_direction"),
    method<zge::plain<&NightcrawlerCommands::read_camera_direction>>(0x58ba50, "heroes::NightcrawlerCommands::read_camera_direction"),
    method<zge::plain<&NightcrawlerCommands::begins_shadow>>(0x58c1e0, "heroes::NightcrawlerCommands::begins_shadow"),
    method<zge::plain<&NightcrawlerCommands::begins_teleport>>(0x58d430, "heroes::NightcrawlerCommands::begins_teleport"),
    method<zge::plain<&NightcrawlerCommands::begins_vault>>(0x58aa70, "heroes::NightcrawlerCommands::begins_vault"),
    method<zge::plain<&NightcrawlerCommands::call_scream>>(0x58b680, "heroes::NightcrawlerCommands::call_scream"),
    method<zge::plain<&NightcrawlerCommands::keeps_usual_constraints>>(0x5895f0, "heroes::NightcrawlerCommands::keeps_usual_constraints"),
    method<zge::plain<&NightcrawlerCommands::can_look_for_targets>>(0x589620, "heroes::NightcrawlerCommands::can_look_for_targets"),
    method<zge::plain<&NightcrawlerCommands::ends_vault>>(0x589710, "heroes::NightcrawlerCommands::ends_vault"),
    method<zge::plain<&NightcrawlerCommands::falls_or_stands>>(0x589840, "heroes::NightcrawlerCommands::falls_or_stands"),
    method<zge::plain<&NightcrawlerCommands::was_hit>>(0x58ab40, "heroes::NightcrawlerCommands::was_hit"),
    method<zge::plain<&NightcrawlerCommands::reacts_to_hit>>(0x58c070, "heroes::NightcrawlerCommands::reacts_to_hit"),
    method<zge::plain<&NightcrawlerCommands::looks_away>>(0x58aba0, "heroes::NightcrawlerCommands::looks_away"),
    method<zge::plain<&NightcrawlerCommands::teleport>>(0x58c300, "heroes::NightcrawlerCommands::teleport"),
    method<zge::plain<&NightcrawlerCommands::teleport_beyond>>(0x58cd40, "heroes::NightcrawlerCommands::teleport_beyond"),
    method<zge::plain<&NightcrawlerCommands::begin_teleport>>(0x58ceb0, "heroes::NightcrawlerCommands::begin_teleport"),
    method<zge::plain<&NightcrawlerCommands::end_teleport>>(0x58d060, "heroes::NightcrawlerCommands::end_teleport"),
    method<zge::plain<&NightcrawlerCommands::climbing_animation>>(0x589cd0, "heroes::NightcrawlerCommands::climbing_animation"),
    method<zge::plain<&NightcrawlerCommands::climb>>(0x589ee0, "heroes::NightcrawlerCommands::climb"),
    method<zge::plain<&NightcrawlerCommands::finds_vault>>(0x58d8a0, "heroes::NightcrawlerCommands::finds_vault"),
    method<zge::plain<&NightcrawlerCommands::move>>(0x593100, "heroes::NightcrawlerCommands::move"),
    method<zge::plain<&NightcrawlerCommands::climb_step>>(0x590b70, "heroes::NightcrawlerCommands::climb_step"),
    method<zge::plain<&NightcrawlerCommands::attack_step>>(0x58e690, "heroes::NightcrawlerCommands::attack_step"),
    method<zge::plain<&NightcrawlerCommands::fly_to_place>>(0x58de40, "heroes::NightcrawlerCommands::fly_to_place"),
    method<zge::plain<&NightcrawlerCommands::begins_ground_blow>>(0x58e1d0, "heroes::NightcrawlerCommands::begins_ground_blow"),
    method<zge::plain<&NightcrawlerCommands::begins_air_blow>>(0x58e2c0, "heroes::NightcrawlerCommands::begins_air_blow"),
    method<zge::plain<&NightcrawlerCommands::begins_teleport_blow_on_ground>>(0x58e3b0, "heroes::NightcrawlerCommands::begins_teleport_blow_on_ground"),
    method<zge::plain<&NightcrawlerCommands::begins_teleport_blow_in_air>>(0x58e470, "heroes::NightcrawlerCommands::begins_teleport_blow_in_air"),
    method<zge::plain<&NightcrawlerCommands::begins_climbing>>(0x58e530, "heroes::NightcrawlerCommands::begins_climbing"),
    function<&lock_button_mask>(0x58adf0, "heroes::lock_button_mask"),
    function<&wanted_direction>(0x589a10, "heroes::wanted_direction"),
    function<&face_level>(0x589c90, "heroes::face_level"),
    method<&read_teleport_place>(0x589970, "heroes::read_teleport_place"),
    port::registers<&put_at_next_wall, port::At::None, port::At::Ecx, port::At::Eax>(0x58b6e0, "heroes::put_at_next_wall"),
    port::registers<&finds_next_wall_near, port::At::Eax, port::At::Eax>(0x58db70, "heroes::finds_next_wall_near"),
    port::registers<&looks_along_next_wall, port::At::Eax, port::At::Eax>(0x58b510, "heroes::looks_along_next_wall"),
    function<&face_direction>(0x589be0, "heroes::face_direction"),
    function<&tell_teleported>(0x589800, "heroes::tell_teleported"),
    method<&begin_wall_hit>(0x58b170, "heroes::begin_wall_hit"),
    method<zge::plain<&FirstContact::begin>>(0x5898f0, "heroes::FirstContact::begin"),
    method<zge::plain<&Caster::prepare>>(0x58d1f0, "heroes::Caster::prepare"),
    port::registers<&is_landing, port::At::Eax, port::At::Eax>(0x589890, "heroes::is_landing"),
    port::registers<&look_for_targets, port::At::None, port::At::Ecx, port::At::Edx>(0x58b2d0, "heroes::look_for_targets"),
    port::registers<&look_for_vault, port::At::None, port::At::Ecx, port::At::Edx>(0x58b3d0, "heroes::look_for_vault"),
    port::registers<&is_wall_smooth, port::At::Eax, port::At::Eax>(0x58b4e0, "heroes::is_wall_smooth"),
    port::registers<&put_at_wall, port::At::None, port::At::Ecx, port::At::Eax>(0x58b750, "heroes::put_at_wall"),
    port::registers<&put_along_wall, port::At::None, port::At::Edi>(0x58b780, "heroes::put_along_wall"),
    port::registers<&face_wall, port::At::None, port::At::Esi>(0x58b8e0, "heroes::face_wall"),
    port::registers<&face_along_wall, port::At::None, port::At::Esi>(0x58b920, "heroes::face_along_wall"),
    port::registers<&finds_next_wall, port::At::Eax, port::At::Eax>(0x58da30, "heroes::finds_next_wall"),
    port::registers<&finds_wall, port::At::Eax, port::At::Eax>(0x58dcc0, "heroes::finds_wall"),
};
} // namespace
constexpr port::Binding kIceBeam[] = {
    method<zge::plain<&IceBeam::construct_for>>(0x59ef30, "heroes::IceBeam::construct_for"),
    method<zge::plain<&IceBeam::destroy>>(0x59ee10, "heroes::IceBeam::destroy"),
    method<zge::plain<&IceBeam::is_on>>(0x59ef10, "heroes::IceBeam::is_on"),
    method<zge::plain<&IceBeam::show>>(0x59eaf0, "heroes::IceBeam::show"),
    method<zge::plain<&IceBeam::update>>(0x59f3a0, "heroes::IceBeam::update"),
    method<zge::plain<&IceBeam::show_hit>>(0x59ed00, "heroes::IceBeam::show_hit"),
    method<zge::plain<&IceBeam::leave_ice>>(0x59eb30, "heroes::IceBeam::leave_ice"),
    method<zge::plain<&IceBeam::is_way_free>>(0x59f220, "heroes::IceBeam::is_way_free"),
    method<&add_beam_contact>(0x59f180, "heroes::add_beam_contact"),
    method<&meet_beam>(0x59ea30, "heroes::meet_beam"),
    method<&destroy_beam_phantom>(0x59ea70, "heroes::destroy_beam_phantom"),
    method<&switch_beam_sound>(0x59eda0, "heroes::switch_beam_sound"),
};

constexpr port::Binding kWolverineCommands[] = {
    method<zge::plain<&WolverineCommands::construct_for>>(0x597e60, "heroes::WolverineCommands::construct_for"),
    method<zge::plain<&WolverineCommands::destroy_parts>>(0x597ff0, "heroes::WolverineCommands::destroy_parts"),
    method<zge::plain<&WolverineCommands::destroy_with>>(0x599430, "heroes::WolverineCommands::destroy_with"),
    method<zge::plain<&WolverineCommands::prepare>>(0x598040, "heroes::WolverineCommands::prepare"),
    method<zge::plain<&WolverineCommands::reset_listener>>(0x598110, "heroes::WolverineCommands::reset_listener"),
    method<zge::plain<&WolverineCommands::stands>>(0x594f50, "heroes::WolverineCommands::stands"),
    method<zge::plain<&WolverineCommands::has_upgrade>>(0x594f80, "heroes::WolverineCommands::has_upgrade"),
    method<zge::plain<&WolverineCommands::stands_still>>(0x595000, "heroes::WolverineCommands::stands_still"),
    method<zge::plain<&WolverineCommands::is_dodging>>(0x595020, "heroes::WolverineCommands::is_dodging"),
    method<zge::plain<&WolverineCommands::unknown_595040>>(0x595040, "heroes::WolverineCommands::unknown_595040"),
    method<zge::plain<&WolverineCommands::is_free>>(0x596190, "heroes::WolverineCommands::is_free"),
    method<zge::plain<&WolverineCommands::is_out_of_reach>>(0x5961b0, "heroes::WolverineCommands::is_out_of_reach"),
    method<zge::plain<&WolverineCommands::hits_ten_times>>(0x595720, "heroes::WolverineCommands::hits_ten_times"),
    method<zge::plain<&WolverineCommands::is_dead>>(0x595880, "heroes::WolverineCommands::is_dead"),
    method<zge::plain<&WolverineCommands::stance>>(0x595060, "heroes::WolverineCommands::stance"),
    method<zge::plain<&WolverineCommands::stance_changed>>(0x595140, "heroes::WolverineCommands::stance_changed"),
    method<zge::plain<&WolverineCommands::next_blow>>(0x595250, "heroes::WolverineCommands::next_blow"),
    method<zge::plain<&WolverineCommands::next_of_shuffled>>(0x5952c0, "heroes::WolverineCommands::next_of_shuffled"),
    method<zge::plain<&WolverineCommands::can_impale>>(0x595340, "heroes::WolverineCommands::can_impale"),
    method<zge::plain<&WolverineCommands::walking_action>>(0x5986e0, "heroes::WolverineCommands::walking_action"),
    method<zge::plain<&WolverineCommands::begins>>(0x598880, "heroes::WolverineCommands::begins"),
    method<zge::plain<&WolverineCommands::wakes>>(0x595cc0, "heroes::WolverineCommands::wakes"),
    method<zge::plain<&WolverineCommands::align>>(0x595e90, "heroes::WolverineCommands::align"),
    method<zge::plain<&WolverineCommands::find_lying>>(0x598270, "heroes::WolverineCommands::find_lying"),
    method<zge::plain<&WolverineCommands::runs_into_wall>>(0x5985f0, "heroes::WolverineCommands::runs_into_wall"),
    method<zge::plain<&WolverineCommands::button_of>>(0x5982c0, "heroes::WolverineCommands::button_of"),
    method<zge::plain<&WolverineCommands::update_buttons>>(0x598410, "heroes::WolverineCommands::update_buttons"),
    method<zge::plain<&WolverineCommands::vibrate>>(0x5958b0, "heroes::WolverineCommands::vibrate"),
    method<zge::plain<&WolverineCommands::stick_direction>>(0x598150, "heroes::WolverineCommands::stick_direction"),
    method<zge::plain<&WolverineCommands::read_stick>>(0x599370, "heroes::WolverineCommands::read_stick"),
    method<zge::plain<&WolverineCommands::read_stick_into_mover>>(0x596310, "heroes::WolverineCommands::read_stick_into_mover"),
    method<zge::plain<&WolverineCommands::take_wish>>(0x595390, "heroes::WolverineCommands::take_wish"),
    method<zge::plain<&WolverineCommands::add_wish>>(0x5993e0, "heroes::WolverineCommands::add_wish"),
    method<zge::plain<&WolverineCommands::read_wishes>>(0x599620, "heroes::WolverineCommands::read_wishes"),
    method<zge::plain<&WolverineCommands::set_claws>>(0x5961e0, "heroes::WolverineCommands::set_claws"),
    method<zge::plain<&WolverineCommands::change_claws>>(0x5963e0, "heroes::WolverineCommands::change_claws"),
    method<zge::plain<&WolverineCommands::update_arms>>(0x595760, "heroes::WolverineCommands::update_arms"),
    method<zge::plain<&WolverineCommands::update_fury>>(0x595490, "heroes::WolverineCommands::update_fury"),
    method<zge::plain<&WolverineCommands::set_time_speed>>(0x595d50, "heroes::WolverineCommands::set_time_speed"),
    method<zge::plain<&WolverineCommands::change_controls>>(0x5974c0, "heroes::WolverineCommands::change_controls"),
    method<zge::plain<&WolverineCommands::running_animation_name>>(0x595090, "heroes::WolverineCommands::running_animation_name"),
    method<zge::plain<&WolverineCommands::animation_of_action>>(0x5996a0, "heroes::WolverineCommands::animation_of_action"),
    method<zge::plain<&WolverineCommands::play_running>>(0x595f20, "heroes::WolverineCommands::play_running"),
    method<zge::plain<&WolverineCommands::clamp_direction>>(0x5976b0, "heroes::WolverineCommands::clamp_direction"),
    method<zge::plain<&WolverineCommands::dive>>(0x596500, "heroes::WolverineCommands::dive"),
    method<zge::plain<&WolverineCommands::each_step_of>>(0x599450, "heroes::WolverineCommands::each_step_of"),
    method<zge::plain<&WolverineCommands::move>>(0x59a320, "heroes::WolverineCommands::move"),
    method<zge::plain<&WolverineCommands::fly>>(0x59a500, "heroes::WolverineCommands::fly"),
    method<zge::plain<&WolverineCommands::strike>>(0x59c100, "heroes::WolverineCommands::strike"),
    method<zge::plain<&WolverineCommands::defend>>(0x59a730, "heroes::WolverineCommands::defend"),
    method<zge::plain<&WolverineCommands::leave_moving>>(0x59b630, "heroes::WolverineCommands::leave_moving"),
    method<zge::plain<&WolverineCommands::leave_attack>>(0x59ccd0, "heroes::WolverineCommands::leave_attack"),
    method<zge::plain<&WolverineCommands::leave_thrown>>(0x5973f0, "heroes::WolverineCommands::leave_thrown"),
    method<zge::plain<&WolverineCommands::leave_defence>>(0x59b5c0, "heroes::WolverineCommands::leave_defence"),
    method<zge::plain<&WolverineCommands::stand>>(0x599a10, "heroes::WolverineCommands::stand"),
    method<zge::plain<&WolverineCommands::walk>>(0x598b40, "heroes::WolverineCommands::walk"),
    method<zge::plain<&WolverineCommands::run>>(0x598d20, "heroes::WolverineCommands::run"),
    method<zge::plain<&WolverineCommands::run_from_landing>>(0x598e40, "heroes::WolverineCommands::run_from_landing"),
    method<zge::plain<&WolverineCommands::stop_running>>(0x599db0, "heroes::WolverineCommands::stop_running"),
    method<zge::plain<&WolverineCommands::be_hit>>(0x599110, "heroes::WolverineCommands::be_hit"),
    method<zge::plain<&WolverineCommands::fall_asleep>>(0x599240, "heroes::WolverineCommands::fall_asleep"),
    method<zge::plain<&WolverineCommands::land_from_blow>>(0x596ad0, "heroes::WolverineCommands::land_from_blow"),
    method<zge::plain<&WolverineCommands::become_furious>>(0x597540, "heroes::WolverineCommands::become_furious"),
    method<zge::plain<&WolverineCommands::crouch>>(0x599e90, "heroes::WolverineCommands::crouch"),
    method<zge::plain<&WolverineCommands::dive_at_enemy>>(0x5967a0, "heroes::WolverineCommands::dive_at_enemy"),
    method<zge::plain<&WolverineCommands::land_from_dive>>(0x599f40, "heroes::WolverineCommands::land_from_dive"),
    method<zge::plain<&WolverineCommands::land>>(0x59a040, "heroes::WolverineCommands::land"),
    method<zge::plain<&WolverineCommands::change_claws_now>>(0x5998e0, "heroes::WolverineCommands::change_claws_now"),
    method<zge::plain<&WolverineCommands::jump>>(0x59a170, "heroes::WolverineCommands::jump"),
    method<zge::plain<&WolverineCommands::fall_down>>(0x5970c0, "heroes::WolverineCommands::fall_down"),
    method<zge::plain<&WolverineCommands::lunge>>(0x597810, "heroes::WolverineCommands::lunge"),
    method<zge::plain<&Heartbeat::step>>(0x594e80, "heroes::Heartbeat::step"),
    function<&remember_run>(0x594f30, "heroes::remember_run"),
    function<&warn_of_attack>(0x595bb0, "heroes::warn_of_attack"),
    function<&ask_for_dive>(0x595c10, "heroes::ask_for_dive"),
    port::registers<&set_walking_speed, port::At::None, port::At::Esi, port::At::Ecx>(0x595a10, "heroes::set_walking_speed"),
};

template <addr At> x87 number_at() { return guest::ref<float>(At); }
void take_scenes_of(Projectile* p) { p->take_scenes(); }
SceneInstance* start_scene_of(Projectile* p, uint32_t which) { return p->start_scene(which); }
void hide_scene_of(Projectile* p, uint32_t which) { p->hide_scene(which); }
void give_back_scenes_of(Projectile* p) { p->give_back_scenes(); }
void make_phantom_of(Projectile* p) { p->make_phantom(); }
constexpr port::Binding kProjectiles[] = {
    function<&button_number>(0x59e350, "heroes::button_number"),
    method<zge::plain<&CriticalButtons::create>>(0x59e430, "heroes::CriticalButtons::create"),
    method<zge::plain<&CriticalSection::destroy>>(0x59e4a0, "heroes::CriticalSection::destroy"),
    method<zge::plain<&CriticalSet::destroy>>(0x59e4f0, "heroes::CriticalSet::destroy"),
    method<zge::plain<&CriticalTimes::load>>(0x59e540, "heroes::CriticalTimes::load"),
    method<zge::plain<&CriticalTimes::destroy>>(0x59e980, "heroes::CriticalTimes::destroy"),
    method<zge::plain<&CriticalSection::release>>(0x59e9d0, "heroes::CriticalSection::release"),
    method<zge::plain<&CriticalSet::release>>(0x59e9f0, "heroes::CriticalSet::release"),
    method<zge::plain<&CriticalTimes::release>>(0x59ea10, "heroes::CriticalTimes::release"),
    function<&find_projectile>(0x59fee0, "heroes::find_projectile"),
    function<&unload_projectiles>(0x59ff20, "heroes::unload_projectiles"),
    function<&load_projectiles>(0x59ff90, "heroes::load_projectiles"),
    function<&destroy_projectile_pools>(0x5a02a0, "heroes::destroy_projectile_pools"),
    function<&make_projectile_pools>(0x5a0390, "heroes::make_projectile_pools"),
    function<&make_projectile_scenes>(0x5a03c0, "heroes::make_projectile_scenes"),
    function<&fill_projectile_pool>(0x5a0470, "heroes::fill_projectile_pool"),
    function<&take_scenes_of>(0x5a0500, "heroes::Projectile::take_scenes"),
    function<&start_scene_of>(0x5a0570, "heroes::Projectile::start_scene"),
    function<&hide_projectile_scene>(0x5a0650, "heroes::hide_projectile_scene"),
    function<&hide_scene_of>(0x5a06c0, "heroes::Projectile::hide_scene"),
    function<&give_back_scenes_of>(0x5a06e0, "heroes::Projectile::give_back_scenes"),
    method<zge::plain<&ProjectileFlight::steer>>(0x5a0720, "heroes::ProjectileFlight::steer"),
    method<zge::plain<&ProjectileHit::begin>>(0x5a0750, "heroes::ProjectileHit::begin"),
    method<zge::plain<&ProjectileHit::read_ray>>(0x5a0770, "heroes::ProjectileHit::read_ray"),
    method<zge::plain<&ProjectileHit::read_contact>>(0x5a0800, "heroes::ProjectileHit::read_contact"),
    method<&read_ray_hit>(0x5a0850, "heroes::read_ray_hit"),
    method<&read_contact_hit>(0x5a08e0, "heroes::read_contact_hit"),
    method<zge::plain<&ProjectileFlight::launch>>(0x5a0930, "heroes::ProjectileFlight::launch"),
    method<zge::plain<&ProjectileFlight::hit>>(0x5a0b70, "heroes::ProjectileFlight::hit"),
    method<zge::plain<&ProjectileFlight::fall>>(0x5a0c70, "heroes::ProjectileFlight::fall"),
    method<zge::plain<&ProjectileFlight::point_ahead>>(0x5a0d70, "heroes::ProjectileFlight::point_ahead"),
    method<zge::plain<&ProjectileFlight::steer_to_target>>(0x5a0dc0, "heroes::ProjectileFlight::steer_to_target"),
    method<zge::plain<&ProjectileFlight::fly>>(0x5a1210, "heroes::ProjectileFlight::fly"),
    function<&find_projectile>(0x4da9a0, "heroes::find_projectile_2"),
    function<&prepare_projectile_of>(0x4da9b0, "heroes::prepare_projectile_of"),
    function<&projectile_kind>(0x4da9d0, "heroes::projectile_kind"),
    function<&forget_owner_of_projectiles>(0x4da9f0, "heroes::forget_owner_of_projectiles"),
    function<&make_phantom_of>(0x4dab00, "heroes::Projectile::make_phantom"),
    function<&end_projectile>(0x4dabf0, "heroes::end_projectile"),
    function<&create_projectiles>(0x4dac90, "heroes::create_projectiles"),
    function<&end_all_projectiles>(0x4dadb0, "heroes::end_all_projectiles"),
    function<&new_projectile>(0x4dadf0, "heroes::new_projectile"),
    function<&destroy_projectiles>(0x4dafb0, "heroes::destroy_projectiles"),
    function<&move_projectiles>(0x4db020, "heroes::move_projectiles"),
    function<&throw_projectile>(0x4db090, "heroes::throw_projectile"),
    function<&number_at<0x8cfe4c>>(0x5a1c40, "heroes::projectile.9mmSldGrntNC.Range"),
    function<&number_at<0x8cfe64>>(0x5a1c50, "heroes::projectile.9mmSldGrntNC.Speed"),
    function<&number_at<0x8cfe7c>>(0x5a1c60, "heroes::projectile.9mmSldGrntNC.Damage"),
    function<&number_at<0x7ae780>>(0x5a1c20, "heroes::projectile.usual_push"),
    function<&number_at<0x80099c>>(0x5a1c30, "heroes::projectile.zero"),
    function<&number_at<0x8cfe94>>(0x5a1c70, "heroes::projectile.9mmSldGrntWO.Range"),
    function<&number_at<0x8cfeac>>(0x5a1c80, "heroes::projectile.9mmSldGrntWO.Speed"),
    function<&number_at<0x8cfec4>>(0x5a1c90, "heroes::projectile.9mmSldGrntWO.Damage"),
    function<&number_at<0x8cfedc>>(0x5a1ca0, "heroes::projectile.9mmMM.Range"),
    function<&number_at<0x8cfef4>>(0x5a1cb0, "heroes::projectile.9mmMM.Speed"),
    function<&number_at<0x8cff0c>>(0x5a1cc0, "heroes::projectile.9mmMM.Damage"),
    function<&number_at<0x8cff24>>(0x5a1cd0, "heroes::projectile.9mmLT.Range"),
    function<&number_at<0x8cff3c>>(0x5a1ce0, "heroes::projectile.9mmLT.Speed"),
    function<&number_at<0x8cff54>>(0x5a1cf0, "heroes::projectile.9mmLT.Damage"),
    function<&number_at<0x8cff6c>>(0x5a1d00, "heroes::projectile.45cal.Range"),
    function<&number_at<0x8cff84>>(0x5a1d10, "heroes::projectile.45cal.Speed"),
    function<&number_at<0x8cff9c>>(0x5a1d20, "heroes::projectile.45cal.Damage"),
    function<&number_at<0x8cffb4>>(0x5a1d30, "heroes::projectile.45cal.BlastRadius"),
    function<&number_at<0x8cffcc>>(0x5a1d40, "heroes::projectile.45cal.BlastImpulse"),
    function<&number_at<0x8cffe4>>(0x5a1d50, "heroes::projectile.45cal.BlastDamage"),
    function<&number_at<0x8cfffc>>(0x5a1d60, "heroes::projectile.DefSentinelMissile.Range"),
    function<&number_at<0x8d0014>>(0x5a1d70, "heroes::projectile.DefSentinelMissile.Speed"),
    function<&number_at<0x8d002c>>(0x5a1d80, "heroes::projectile.DefSentinelMissile.Damage"),
    function<&number_at<0x8d0044>>(0x5a1d90, "heroes::projectile.DefSentinelMissile.BlastRadius"),
    function<&number_at<0x8d005c>>(0x5a1da0, "heroes::projectile.DefSentinelMissile.BlastImpulse"),
    function<&number_at<0x8d0074>>(0x5a1db0, "heroes::projectile.DefSentinelMissile.BlastDamage"),
    function<&number_at<0x8d008c>>(0x5a1dc0, "heroes::projectile.DefSentinelMissile.ProximityRadius"),
    function<&number_at<0x8d00a4>>(0x5a1dd0, "heroes::projectile.DefSentinelMissile.MaxTurn"),
    function<&number_at<0x8d00bc>>(0x5a1de0, "heroes::projectile.DefSentinelMissile.VisionAngle"),
    function<&number_at<0x8d00d4>>(0x5a1df0, "heroes::projectile.FlySentinelMissile.Range"),
    function<&number_at<0x8d00ec>>(0x5a1e00, "heroes::projectile.FlySentinelMissile.Speed"),
    function<&number_at<0x8d0104>>(0x5a1e10, "heroes::projectile.FlySentinelMissile.Damage"),
    function<&number_at<0x8d011c>>(0x5a1e20, "heroes::projectile.FlySentinelMissile.BlastRadius"),
    function<&number_at<0x8d0134>>(0x5a1e30, "heroes::projectile.FlySentinelMissile.BlastImpulse"),
    function<&number_at<0x8d014c>>(0x5a1e40, "heroes::projectile.FlySentinelMissile.BlastDamage"),
    function<&number_at<0x8d0164>>(0x5a1e50, "heroes::projectile.FlySentinelMissile.ProximityRadius"),
    function<&number_at<0x8d017c>>(0x5a1e60, "heroes::projectile.FlySentinelMissile.MaxTurn"),
    function<&number_at<0x8d0194>>(0x5a1e70, "heroes::projectile.FlySentinelMissile.VisionAngle"),
    function<&number_at<0x8d01ac>>(0x5a1e80, "heroes::projectile.JetPackMissile.Range"),
    function<&number_at<0x8d01c4>>(0x5a1e90, "heroes::projectile.JetPackMissile.Speed"),
    function<&number_at<0x8d01dc>>(0x5a1ea0, "heroes::projectile.JetPackMissile.Damage"),
    function<&number_at<0x8d01f4>>(0x5a1eb0, "heroes::projectile.JetPackMissile.BlastRadius"),
    function<&number_at<0x8d020c>>(0x5a1ec0, "heroes::projectile.JetPackMissile.BlastImpulse"),
    function<&number_at<0x8d0224>>(0x5a1ed0, "heroes::projectile.JetPackMissile.BlastDamage"),
    function<&number_at<0x8d023c>>(0x5a1ee0, "heroes::projectile.JetPackMissile.ProximityRadius"),
    function<&number_at<0x8d0254>>(0x5a1ef0, "heroes::projectile.JetPackMissile.MaxTurn"),
    function<&number_at<0x8d026c>>(0x5a1f00, "heroes::projectile.JetPackMissile.VisionAngle"),
    function<&number_at<0x8d0284>>(0x5a1f10, "heroes::projectile.RocketSldNC.Range"),
    function<&number_at<0x8d029c>>(0x5a1f20, "heroes::projectile.RocketSldNC.Speed"),
    function<&number_at<0x8d02b4>>(0x5a1f30, "heroes::projectile.RocketSldNC.Damage"),
    function<&number_at<0x8d02cc>>(0x5a1f40, "heroes::projectile.RocketSldNC.BlastRadius"),
    function<&number_at<0x8d02e4>>(0x5a1f50, "heroes::projectile.RocketSldNC.BlastImpulse"),
    function<&number_at<0x8d02fc>>(0x5a1f60, "heroes::projectile.RocketSldNC.BlastDamage"),
    function<&number_at<0x8d0314>>(0x5a1f70, "heroes::projectile.RocketSldNC.ProximityRadius"),
    function<&number_at<0x8d032c>>(0x5a1f80, "heroes::projectile.RocketSldNC.MaxTurn"),
    function<&number_at<0x8d0344>>(0x5a1f90, "heroes::projectile.RocketSldNC.VisionAngle"),
    function<&number_at<0x8d035c>>(0x5a1fa0, "heroes::projectile.RocketSldWO.Range"),
    function<&number_at<0x8d0374>>(0x5a1fb0, "heroes::projectile.RocketSldWO.Speed"),
    function<&number_at<0x8d038c>>(0x5a1fc0, "heroes::projectile.RocketSldWO.Damage"),
    function<&number_at<0x8d03a4>>(0x5a1fd0, "heroes::projectile.RocketSldWO.BlastRadius"),
    function<&number_at<0x8d03bc>>(0x5a1fe0, "heroes::projectile.RocketSldWO.BlastImpulse"),
    function<&number_at<0x8d03d4>>(0x5a1ff0, "heroes::projectile.RocketSldWO.BlastDamage"),
    function<&number_at<0x8d03ec>>(0x5a2000, "heroes::projectile.RocketSldWO.ProximityRadius"),
    function<&number_at<0x8d0404>>(0x5a2010, "heroes::projectile.RocketSldWO.MaxTurn"),
    function<&number_at<0x8d041c>>(0x5a2020, "heroes::projectile.RocketSldWO.VisionAngle"),
    function<&number_at<0x8d0434>>(0x5a2030, "heroes::projectile.Hailstorm.Range"),
    function<&number_at<0x8d044c>>(0x5a2040, "heroes::projectile.Hailstorm.Speed"),
    function<&number_at<0x8d0464>>(0x5a2050, "heroes::projectile.Hailstorm.Damage"),
    function<&number_at<0x8d047c>>(0x5a2060, "heroes::projectile.Hailstorm.BlastRadius"),
    function<&number_at<0x8d0494>>(0x5a2070, "heroes::projectile.Hailstorm.BlastImpulse"),
    function<&number_at<0x8d04ac>>(0x5a2080, "heroes::projectile.Hailstorm.BlastDamage"),
    function<&number_at<0x8d04c4>>(0x5a2090, "heroes::projectile.Hailstorm.ProximityRadius"),
    function<&number_at<0x8d04dc>>(0x5a20a0, "heroes::projectile.Hailstorm.MaxTurn"),
    function<&number_at<0x8d04f4>>(0x5a20b0, "heroes::projectile.Hailstorm.VisionAngle"),
    function<&number_at<0x8d050c>>(0x5a20c0, "heroes::projectile.Hailstorm.Gravity"),
    function<&number_at<0x8d0524>>(0x5a20d0, "heroes::projectile.Fireball.Range"),
    function<&number_at<0x8d053c>>(0x5a20e0, "heroes::projectile.Fireball.Speed"),
    function<&number_at<0x8d0554>>(0x5a20f0, "heroes::projectile.Fireball.Damage"),
    function<&number_at<0x8d056c>>(0x5a2100, "heroes::projectile.Fireball.BlastRadius"),
    function<&number_at<0x8d0584>>(0x5a2110, "heroes::projectile.Fireball.BlastImpulse"),
    function<&number_at<0x8d059c>>(0x5a2120, "heroes::projectile.Fireball.BlastDamage"),
    function<&number_at<0x8d05b4>>(0x5a2130, "heroes::projectile.Fireball.ProximityRadius"),
    function<&number_at<0x8d05cc>>(0x5a2140, "heroes::projectile.Fireball.MaxTurn"),
    function<&number_at<0x8d05e4>>(0x5a2150, "heroes::projectile.Fireball.VisionAngle"),
    function<&number_at<0x8d05fc>>(0x5a2160, "heroes::projectile.SliceAir.Range"),
    function<&number_at<0x8d0614>>(0x5a2170, "heroes::projectile.SliceAir.Speed"),
    function<&number_at<0x8d062c>>(0x5a2180, "heroes::projectile.SliceAir.Damage"),
    function<&number_at<0x8d0644>>(0x5a2190, "heroes::projectile.FlySentBurst.Range"),
    function<&number_at<0x8d065c>>(0x5a21a0, "heroes::projectile.FlySentBurst.Speed"),
    function<&number_at<0x8d0674>>(0x5a21b0, "heroes::projectile.FlySentBurst.Damage"),
};

constexpr port::Binding kEffects[] = {
    method<zge::plain<&ParticleEffect::create>>(0x5a8e10, "heroes::ParticleEffect::create"),
    method<zge::plain<&ParticleEffect::destroy>>(0x5a8e30, "heroes::ParticleEffect::destroy"),
    method<zge::plain<&ParticleEffect::set_count>>(0x5a8e60, "heroes::ParticleEffect::set_count"),
    method<zge::plain<&ParticleEffect::move>>(0x5a8e90, "heroes::ParticleEffect::move"),
    method<zge::plain<&ParticleEffect::load_definition>>(0x5a8eb0, "heroes::ParticleEffect::load_definition"),
    method<zge::plain<&ParticleEffect::load>>(0x5a8f10, "heroes::ParticleEffect::load"),
    method<zge::plain<&ParticleEffect::show>>(0x5a8f50, "heroes::ParticleEffect::show"),
    function<&destroy_hit_marks>(0x5a51c0, "heroes::destroy_hit_marks"),
    function<&make_hit_marks>(0x5a5200, "heroes::make_hit_marks"),
    function<&show_hit_mark>(0x5a5640, "heroes::show_hit_mark"),
    function<&forget_ice_boulders>(0x5a5aa0, "heroes::forget_ice_boulders"),
    method<zge::plain<&IceBoulder::hide>>(0x5a5ad0, "heroes::IceBoulder::hide"),
    method<zge::plain<&IceBoulder::set_listener>>(0x5a5b10, "heroes::IceBoulder::set_listener"),
    method<zge::plain<&IceBoulder::construct_boulder>>(0x5a5b30, "heroes::IceBoulder::construct_boulder"),
    method<zge::plain<&IceBoulder::destroy_boulder>>(0x5a5d10, "heroes::IceBoulder::destroy_boulder"),
    function<&new_ice_boulder>(0x5a5db0, "heroes::new_ice_boulder"),
    method<zge::plain<&IceBoulder::receive_message>>(0x5a5de0, "heroes::IceBoulder::receive_message"),
    method<zge::plain<&IceBoulder::place_at>>(0x5a5fa0, "heroes::IceBoulder::place_at"),
    function<&disarm_ice_boulders>(0x5a6080, "heroes::disarm_ice_boulders"),
    method<zge::plain<&IceBoulder::release_boulder>>(0x5a60e0, "heroes::IceBoulder::release_boulder"),
    method<zge::plain<&IceBoulder::arm>>(0x5a6100, "heroes::IceBoulder::arm"),
    method<zge::plain<&IceBoulder::update>>(0x5a6220, "heroes::IceBoulder::update"),
};

constexpr port::Binding kTeleportSmoke[] = {
    method<zge::plain<&TeleportSmoke::destroy>>(0x5a2250, "heroes::TeleportSmoke::destroy"),
    method<zge::plain<&TeleportSmoke::create>>(0x5a22b0, "heroes::TeleportSmoke::create"),
    method<zge::plain<&ParticleEffect::release_particles_of>>(0x5a24b0, "heroes::ParticleEffect::release"),
    method<zge::plain<&TeleportSmoke::update>>(0x5a2520, "heroes::TeleportSmoke::update"),
    function<&make_teleport_smoke>(0x5a31c0, "heroes::make_teleport_smoke"),
    method<zge::plain<&TeleportSmoke::release_smoke>>(0x5a3260, "heroes::TeleportSmoke::release_smoke"),
    function<&destroy_teleport_smoke>(0x5a3320, "heroes::destroy_teleport_smoke"),
    function<&update_teleport_smoke>(0x5a3340, "heroes::update_teleport_smoke"),
    function<&vanish>(0x5a3470, "heroes::vanish"),
    function<&appear>(0x5a3680, "heroes::appear"),
};

constexpr port::Binding kLightning[] = {
    function<&destroy_storm_lightning>(0x5a6470, "heroes::destroy_storm_lightning"),
    method<zge::plain<&StormLightning::create>>(0x5a6510, "heroes::StormLightning::create"),
    method<zge::plain<&StormLightning::forget_target>>(0x5a6600, "heroes::StormLightning::forget_target"),
    method<zge::plain<&StormLightning::destroy>>(0x5a6610, "heroes::StormLightning::destroy"),
    method<zge::plain<&StormLightning::choose_place>>(0x5a66a0, "heroes::StormLightning::choose_place"),
    method<zge::plain<&StormLightning::strike>>(0x5a66f0, "heroes::StormLightning::strike"),
    method<zge::plain<&StormLightning::strike_at>>(0x5a6780, "heroes::StormLightning::strike_at"),
    method<zge::plain<&StormLightning::hurt>>(0x5a6870, "heroes::StormLightning::hurt"),
    function<&make_storm_lightning>(0x5a6b80, "heroes::make_storm_lightning"),
    method<zge::plain<&StormLightning::release_lightning>>(0x5a7590, "heroes::StormLightning::release_lightning"),
    method<zge::plain<&StormLightning::update>>(0x5a75b0, "heroes::StormLightning::update"),
    method<zge::plain<&ElectricArc::destroy>>(0x5a6bb0, "heroes::ElectricArc::destroy"),
    method<zge::plain<&ElectricArc::create>>(0x5a7ba0, "heroes::ElectricArc::create"),
    method<zge::plain<&ElectricArc::update>>(0x5a7db0, "heroes::ElectricArc::update"),
    function<&destroy_electric_arcs>(0x5a8130, "heroes::destroy_electric_arcs"),
    function<&make_electric_arcs>(0x5a8630, "heroes::make_electric_arcs"),
};

// The original box_around leaves garbage of its stack in both w's, also when it is called inside of a function that is being compared.
void watch_box(const guest::Call& c, bool after) {
    if (!after) return;
    port::garbage(guest::ptr<uint8_t>(c.args[0] + 0xc), 4);
    port::garbage(guest::ptr<uint8_t>(c.args[0] + 0x1c), 4);
}
// Inside of a comparison the original attack step runs, and leaves the direction of the blow in its own stack.
void watch_attack_step(const guest::Call& c, bool after) {
    const guest::addr frame = ((guest::to_guest(c.args) - 8) & ~31u) - 0x160;
    if (after) take_blow_direction(guest::ptr<Vector>(frame + 0x40));
}
std::vector<std::span<const port::Binding>> bindings() {
    port::watch(0x410370, &watch_box);
    port::watch(0x58e690, &watch_attack_step);
    return {kLevels, kOther, kHeroes, kThree, kNightcrawler, kHeroBody, kIceman, kWolverine, kWolverineCommands, kIceBeam, kProjectiles, kEffects, kTeleportSmoke, kLightning, kLife, kTargets, kAttackTargets, kScenes, kCommands, kIcemanCommands, kNightcrawlerCommands};
}
} // namespace xmn::heroes
