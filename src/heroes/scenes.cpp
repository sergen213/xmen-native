#include "zge/animation_player.h"
#include "zge/director.h"
#include "zge/paths.h"
#include "zge/libraries.h"
#include "zge/properties.h"
#include "world/ai_task.h"
#include "world/original.h"
#include "heroes/scenes.h"
#include "heroes/original_scenes.h"
#include "zge/memory.h"
#include <cstring>

namespace xmn::heroes {
namespace {
using port::addr;
using namespace original;
template <class T = uint32_t> T& at(addr object, uint32_t offset) { return guest::ref<T>(object + offset); }
struct Count { uint32_t &made = guest::ref<uint32_t>(kObjectsMade), &present = guest::ref<uint32_t>(kObjectsPresent); };
void remove_from(CursorArray* a, addr what) {
    for (int32_t i = 0; i < a->count; ++i)
        if (a->data.get()[i] == what) {
            remove_at(a, i);
            return;
        }
}
bool contains(const CursorArray* a, addr what) {
    for (int32_t i = 0; i < a->count; ++i)
        if (a->data.get()[i] == what) return true;
    return false;
}
Entity* owner_of(uint32_t node) { return guest::ptr<Entity>(entity_of_model(node)); }
template <class F> void for_children(SceneInstance* s, F f) {
    for (addr c = s->children->first(); c; c = s->children->next()) f(guest::ptr<SceneInstance>(c));
}
bool is_done(SceneInstance* s) { return port::virtual_call<bool>(s, 18); }
}

addr CursorArray::first() {
    if (!count) {
        cursor = -1;
        return 0;
    }
    cursor = 0;
    return *data;
}
addr CursorArray::next() {
    if (cursor >= 0 && ++cursor < count) return data.get()[cursor];
    cursor = -1;
    return 0;
}

// ---- life ------------------------------------------------------------------------------------------------------------------------------
SceneInstance* SceneInstance::construct_base(const void* definition_, uint32_t value_20) {
    construct_scene(this, definition_, value_20);
    table = kSceneTable;
    listener_table = kSceneListenerTable;
    place = 0;
    children = watchers = {};
    children = {make_cursor_array(4)};
    watchers = {make_cursor_array(4)};
    ++guest::ref<uint32_t>(kSceneCount);
    is_kept = 0;
    auto& newest = guest::ref<Ptr<SceneInstance>>(kNewestScene);
    next = newest;
    newest = keep(this);
    return this;
}
// ---- the scene that only names what it would play
UICallbackScene* UICallbackScene::construct(const void* definition, const char* name_) {
    base()->construct_base(definition, 1);
    base()->table = 0x7cd8e4;
    base()->listener_table = 0x7cd8d4;
    items = {{}, 0, zge::PhysicsArray<uint32_t>::kForeign};
    original::copy_part_of_text(name, guest::to_guest(name_), sizeof name);
    name[sizeof name - 1] = 0;
    return this;
}
void UICallbackScene::take_items(const uint32_t* list) {
    for (items.count = 0; *list; ++list) items.add(*list);
}
// The original writes the line, with the path of every item, into a buffer that nothing reads.
bool UICallbackScene::done() { return base()->all_children_done(); }
void UICallbackScene::destruct() {
    items.free();
    base()->destroy_base();
}
UICallbackScene* UICallbackScene::release(uint32_t release_) {
    destruct();
    if (release_ & 1) return_to_scene_pool(kUICallbackScenePool, this);
    return this;
}
void SceneInstance::destroy_base() {
    table = kSceneTable;
    listener_table = kSceneListenerTable;
    tell_watchers();
    while (const addr c = children->first()) {
        auto* const child = guest::ptr<SceneInstance>(c);
        remove_from(child->watchers.get(), guest::to_guest(&listener_table));
        end_director(reinterpret_cast<Director*>(child));
        remove_at_cursor(children.get());
    }
    destroy_array(guest::to_guest(children.get()));
    children = {};
    destroy_array(guest::to_guest(watchers.get()));
    watchers = {};
    --guest::ref<uint32_t>(kSceneCount);
    Ptr<SceneInstance>* link = &guest::ref<Ptr<SceneInstance>>(kNewestScene);
    while (link->get() != this) link = &(*link)->next;
    *link = next;
    listener_table = kNoListenerTable;
    destroy_scene(this);
}
SceneInstance* SceneInstance::construct_free(const void* definition_, uint32_t value_20) {
    construct_base(definition_, value_20);
    table = kFreeSceneTable;
    listener_table = kFreeSceneListenerTable;
    extra = 0;
    extra = make_empty_model();
    hide_model(extra, 0);
    place = extra;
    return this;
}
SceneInstance* SceneInstance::construct_with_reference(const void* definition_, uint32_t value_20) {
    construct_base(definition_, value_20);
    table = kReferenceSceneTable;
    listener_table = kReferenceSceneListenerTable;
    extra = 0;
    return this;
}
SceneInstance* SceneInstance::release_base(uint32_t release) {
    destroy_base();
    if (release & 1) return_to_scene_pool(kScenePool, this);
    return this;
}
SceneInstance* SceneInstance::release_free(uint32_t release) {
    table = kFreeSceneTable;
    listener_table = kFreeSceneListenerTable;
    if (extra) {
        destroy_model(extra);
        extra = 0;
    }
    destroy_base();
    if (release & 1) return_to_scene_pool(kFreeScenePool, this);
    return this;
}
SceneInstance* SceneInstance::release_with_reference(uint32_t release) {
    table = kReferenceSceneTable;
    listener_table = kReferenceSceneListenerTable;
    extra = 0;
    destroy_base();
    if (release & 1) return_to_scene_pool(kReferenceScenePool, this);
    return this;
}
void SceneInstance::adopt(SceneInstance* child) {
    child->is_kept = 1;
    child->add_watcher(guest::to_guest(&listener_table));
    add_to_array(guest::to_guest(children.get()), child);
}
SceneInstance* SceneInstance::play_within(const void* definition_, uint32_t as_child) {
    auto* const s = static_cast<SceneInstance*>(take_from_scene_pool(kScenePool))->construct_base(definition_, 1);
    s->place = place;
    if (as_child) adopt(s);
    return s;
}
SceneInstance* SceneInstance::play_within_with_reference(const void* definition_, uint32_t as_child) {
    auto* const s = static_cast<SceneInstance*>(take_from_scene_pool(kReferenceScenePool))->construct_with_reference(definition_, 1);
    port::virtual_call<void>(s, 19, extra);
    s->place = place;
    if (as_child) adopt(s);
    return s;
}
// The effect of that name in the director that it refers to.
zge::Effect* SceneInstance::find_effect_of_reference(uint32_t name) const {
    auto* const referred = guest::ptr<zge::Director>(extra);
    return referred ? referred->find_effect(name) : nullptr;
}
void SceneInstance::add_watcher(addr listener) {
    if (listener && !contains(watchers.get(), listener)) add_to_array(guest::to_guest(watchers.get()), guest::ptr<void>(listener));
}
void SceneInstance::tell_watchers() {
    while (const addr w = watchers->first()) {
        remove_at_cursor(watchers.get());
        port::virtual_call<void>(guest::ptr<void>(w), 1, this);
    }
}
void forget_child(addr listener, uint32_t child) { remove_from(guest::ref<Ptr<CursorArray>>(listener + 8).get(), child); }
void end_all_scenes() {
    const auto& newest = guest::ref<Ptr<SceneInstance>>(kNewestScene);
    while (newest) {
        end_director(reinterpret_cast<Director*>(newest.get()));
        if (newest) port::virtual_call<void>(newest.get(), 0, 1u);
    }
}

// ---- children ----------------------------------------------------------------------------------------------------------------------------
bool SceneInstance::all_children_done() {
    for (addr c = children->first(); c; c = children->next())
        if (!is_done(guest::ptr<SceneInstance>(c))) return false;
    return true;
}
bool SceneInstance::done() { return !stays_open && all_children_done(); }
void SceneInstance::pause() {
    pause_scene(this);
    for_children(this, [](SceneInstance* c) { port::virtual_call<void>(c, 14); });
}
void SceneInstance::go_on() {
    continue_scene(this);
    for_children(this, [](SceneInstance* c) { port::virtual_call<void>(c, 15); });
}
uint32_t SceneInstance::child_count() { return children->room; }
uint32_t SceneInstance::child_at(int32_t i) { return i < children->room ? element(reinterpret_cast<uint8_t*>(children.get()), uint32_t(i)) : 0; }

// ---- the objects of a scene ----------------------------------------------------------------------------------------------------------------
Entity* SceneInstance::object_of(const SceneEvent* e, uint32_t name) {
    const uint32_t node = objects && e->track->object < object_count ? objects.get()[e->track->object] : 0;
    if (name)
        if (Entity* const found = find_by_name(name)) return found;
    if (!node) return nullptr;
    if (Entity* const owner = owner_of(node)) return owner;
    const addr kind = guest::ref<uint32_t>(node + 0x34);
    const addr name_of = kind ? guest::ref<uint32_t>(kind + 0x1c) : 0;
    return name_of ? find_by_name(port::Original<uint32_t(uint32_t)>{"xmen", name_of, port::Convention::Cdecl}(node)) : nullptr;
}
void SceneInstance::start_track(const SceneTrack* t) {
    start_scene_track(this, t);
    const uint32_t node = objects.get()[t->object];
    if (Entity* const owner = node ? owner_of(node) : nullptr) port::virtual_call<void>(owner, 17);
}
uint32_t place_free_scene(SceneInstance* s, const Matrix* m) {
    place_model(s->extra, m);
    return 1;
}
uint32_t SceneInstance::find_object(uint32_t name, uint32_t, const uint8_t* flags, uint32_t only_existing) {
    constexpr uint32_t kNobody = 0x584a24, kWhereItIs = 0x58ce3, kBoss = 0x47483;
    if (*flags & 1) {                              // a sound
        const uint32_t sound = find_scene_sound(name);
        void* const room = sound ? zge::take_scene_sound_room() : nullptr;
        const uint32_t made = room ? make_scene_sound(room, sound) : 0;
        return made ? made + 0x10 : 0;
    }
    const uint32_t mode = guest::ref<uint32_t>(kSceneMode);
    switch (name) {
    case 0x4a6d3: case 0x4ca6f: case 0x50a74: case 0x473679: case 0x513b5e: case 0x515c3a3:
    case "Wolverine"_id: case "IceMan"_id: case "NightCrawler"_id: case "Magneto"_id: return the_hero()->model();
    case kNobody: case "VFXDEFs"_id: return 0;
    case kWhereItIs: return place;
    case "Camera"_id: {
        const addr camera = mode ? guest::to_guest(the_camera()) : guest::to_guest(the_hero()->player->view.get());
        return port::virtual_call<uint32_t>(guest::ptr<void>(camera), 6);
    }
    case kBoss: {
        const port::Temporary<addr> boss;
        *boss = 0;
        for (uint32_t i = 0; i < 3 && !*boss; ++i) for_all_of_kind(guest::ref<uint32_t>(kBossKinds + i * 4), kFindBoss, guest::to_guest(&*boss));
        return port::virtual_call<uint32_t>(guest::ptr<void>(*boss), 6);
    }
    }
    uint32_t node = find_model(name, 0, 0);
    if (!node && !guest::ref<uint32_t>(kSceneMode))
        if (Entity* const e = scene_object(name)) node = e->model();
    if (!node && !only_existing && (mode == 1 || mode == 2))
        if (const uint32_t found = find_in_files(name)) node = make_from_files(found);
    return node;
}
uint32_t SceneInstance::find_object_by_reference(uint32_t name, uint16_t* groups, uint16_t* flags, uint32_t only_existing) {
    if (extra) {
        const port::Temporary<uint32_t> node;
        const port::Temporary<addr> about;
        if (port::virtual_call<bool>(guest::ptr<void>(extra), 16, name, &*node, &*about)) {
            *groups = guest::ref<uint16_t>(*about + 0x30);
            *flags = guest::ref<uint16_t>(*about + 0x32);
            return *node;
        }
    }
    return find_object(name, guest::to_guest(groups), reinterpret_cast<const uint8_t*>(flags), only_existing);
}
// A new object of the level: a copy of another one, or one that files describe under this name.
uint32_t SceneInstance::make_object(const uint32_t* from, uint32_t name, uint32_t flags, addr text) {
    constexpr uint32_t kFigure = 4, kOwnBones = 2, kWholeLight = 1;
    struct Extras { uint32_t unknown_00; addr material; uint32_t unknown_08; addr figure; uint32_t unknown_10[2]; };
    struct Room { Extras extras; char text[256]; };
    const port::Temporary<Room> room;
    std::memset(&*room, 0, sizeof(Room));
    addr& figure = room->extras.figure;
    uint32_t made = 0, kind = 0;
    const auto make_figure_with = [&](addr bones, addr skin) {
        if (flags & kOwnBones) figure = combine_figure(bones, skin);
        else if (const addr copy = copy_bones(bones)) {
            figure = combine_figure(copy, skin);
            release_bones(copy);
        }
        if (!figure) return;
        at<uint8_t>(figure, 4) |= 1;
        made = model_of_figure(figure, 1);
        release_figure(figure);
    };
    if (from) {
        const uint32_t node = guest::to_guest(from);
        if ((*from & 0x1f) == kFigure) {
            const addr parts = parts_of_figure(node);
            make_figure_with(at(parts, 0x90), at(parts, 0x14));
        } else made = copy_model(node, 1);
        if (Entity* const owner = owner_of(node)) kind = port::virtual_call<uint32_t>(owner, 10);
    } else {
        uint32_t properties = 0;
        if (const addr mesh = find_mesh(name)) {
            properties = at(mesh, 7);              // not aligned in the file
            const addr drawn = use_mesh(mesh, flags & kWholeLight ? 9 : 1);
            room->extras.material = drawn;
            const uint32_t part = mesh_data(mesh, at<uint8_t>(drawn, 0x1c) & 0xf);
            if (const uint32_t first = part ? first_part(part, 0) : 0)
                if (const addr about = parts_of_mesh(first); about && at<uint8_t>(about, 0x4e) & 0x10) at(drawn, 0) |= 0x80;
            made = model_of_mesh(drawn, 0);
        } else if (const uint32_t file = zge::find_loaded_model(1, name)) {
            made = copy_model(file, 3);
            const addr about = mesh_of_model(made);
            room->extras.material = about;
            if (at<uint8_t>(about, 0) & 8) {
                hide_model(made, 1);
                set_in_world(about, 0, 1);
            }
            kind = type_of_text(0, reinterpret_cast<const char*>(guest::ptr<uint8_t>(kAnimObjText)));
        }
        if (!made)
            if (const addr bones = find_figure(name)) {
                properties = properties_of_figure(bones);
                make_figure_with(bones, skin_of_figure(bones));
            }
        if (properties && !kind) kind = zge::kind_of_properties(properties);
    }
    if (!made) return 0;
    const Count count;
    ++count.made;
    ++count.present;
    room->extras.material = mesh_of_model(made);
    char* const name_text = room->text;
    if (!kind) {                                   // before the first underline of its name
        copy_part_of_text(name_text, name_of_model(made), 0xff);
        if (char* const end = find_character(name_text, '_')) {
            *end = 0;
            kind = type_of_text(0, name_text);
        }
        name_text[0] = 0;
    }
    if (text) print_text(name_text, kTextFormat, text);
    else print_clone(name_text, kCloneFormat, made, kind, count.made);
    const addr objects_of_level = guest::ref<uint32_t>(guest::to_guest(the_level()) + 0xc) + 4;
    at(objects_of_level, 0x94) = 0;
    if (add_object(objects_of_level, kind, name_text, &room->extras, -1) && figure) start_figure(figure);
    at(objects_of_level, 0x94) = 1;
    return made;
}
uint8_t* SceneInstance::make_picture(uint32_t name, uint32_t, uint32_t place_, uint32_t, uint32_t) {
    const Frame frame = Frame::aligned(0xc0, 32);
    auto* const r = frame.local<PictureRequest>(0x20);
    frame.next_call(2);
    reinterpret_cast<zge::EffectOrder*>(r)->construct(place_, 0);
    at<uint8_t>(guest::to_guest(r), 0x90) |= 0x20;
    at(guest::to_guest(r), 0x28) = name;
    frame.next_call(1);
    uint8_t* const made = original::make_picture(r);
    r->table = kPictureRequestTable;
    frame.next_call(2);
    if (uint32_t* const more = r->holder.get()) port::virtual_call<void>(more, 0, 1u);
    return made;
}
void SceneInstance::release_object(uint32_t node, uint32_t, uint32_t owns) {
    if (!node || !owns) return;
    if (const addr kind = guest::ref<uint32_t>(node + 0x34))
        if (const addr release = guest::ref<uint32_t>(kind + 0x24)) port::Original<void(uint32_t)>{"xmen", release, port::Convention::Cdecl}(node);
    Entity* const owner = owner_of(node);
    --Count().present;
    if (owner) remove_object(guest::ref<uint32_t>(guest::to_guest(the_level()) + 0xc) + 4, owner);
    else {
        xmn::zge::stop_animations(guest::ptr<zge::SceneObject>(node));
        destroy_model(node);
    }
}

// ---- events -----------------------------------------------------------------------------------------------------------------------------------
void SceneEvent::start(addr table_, const SceneTrack* t, float frame_, uint32_t name_) {
    frame = frame_;
    track = keep(t);
    name = name_;
    if (name_) key = name_;
    else std::memcpy(&key, &frame, sizeof key);
    table = table_;
}
port::addr find_scene_library(uint32_t name) {
    return guest::to_guest(zge::find(guest::ref<zge::Tree>(kSceneLibraries), name));
}
void SelectEvent::fire(SceneInstance* s) {
    static const float kPerUnit = 4.65661287e-10f;
    const addr from = library ? find_scene_library(library) : guest::ref<uint32_t>(guest::to_guest(s->definition.get()) + 0x58);
    if (!from) return;
    const float number = float(x87(int32_t(next_random() & 0x7fffffff)) * kPerUnit);
    const Choice* chosen = &choices[0];
    x87 sum = 0;
    for (const Choice& c : choices) {
        if (!c.scene) continue;
        // The original compares with the probability alone, not with the sum.
        const x87 probability = c.probability <= 0 ? 1.0f : c.probability;
        if (number > sum && number <= probability) {
            chosen = &c;
            break;
        }
        sum += probability;
        sum = !(sum < 1) ? 1 : sum <= 0 ? 0 : sum;
    }
    const uint32_t scene = guest::to_guest(zge::find_script_in(guest::ptr<zge::ScriptLibrary>(from), chosen->scene));
    if (!scene) return;
    if (auto* const made = port::virtual_call<SceneInstance*>(s, 8, scene, 1u)) port::virtual_call<void>(made, 3, 0u);
}
void BlurEvent::fire_start(SceneInstance*) { start_blur(strength); }
void BlurEvent::fire_stop(SceneInstance*) { stop_blur(seconds); }
void ShakeEvent::fire(SceneInstance*) {
    void* const room = zge::operator_new(sizeof(ShakeCamera));
    ShakeCamera* const shake = room ? static_cast<ShakeCamera*>(room)->construct(values[0], values[1], values[2], values[3], values[4], values[5], values[6], values[7]) : nullptr;
    GameCamera* const camera = the_camera();
    add_modifier(camera->behaviour_count ? camera->top() : nullptr, shake);
}
void SplineEvent::fire(SceneInstance*) {
    void* const camera = the_camera();
    if (!place) {
        place = guest::to_guest(zge::find_path(place_name));
        if (place) target = guest::to_guest(zge::find_path(target_name));
    }
    switch_splines(camera, place, target);
}
namespace {
HealthState* health_state(const SceneInstance* s, const SceneEvent* e) { return s->objects ? health_state_of(s->objects.get()[e->track->object]) : nullptr; }
// The computer player that the track of an event moves.
xmn::world::AIEntity* actor(const SceneInstance* s, const SceneEvent* e) {
    if (!s->objects) return nullptr;
    const addr entity = entity_of_model(s->objects.get()[e->track->object]);
    return xmn::world::original::cast<xmn::world::AIEntity>(guest::ptr(entity), xmn::world::original::kAIEntityType);
}
void switch_behaviour(const SceneInstance* s, const SceneEvent* e, uint32_t off) {
    constexpr uint32_t kBehaviour = 0x4e8, kOff = 0x24;
    if (const xmn::world::AIEntity* const who = actor(s, e)) guest::ref<uint32_t>(guest::ref<uint32_t>(guest::to_guest(who) + kBehaviour) + kOff) = off;
}
}
void BehaviourEvent::fire_disable(SceneInstance* s) { switch_behaviour(s, this, 1); }
void BehaviourEvent::fire_enable(SceneInstance* s) { switch_behaviour(s, this, 0); }
void ActionEvent::fire_advance(SceneInstance* s) {
    constexpr uint32_t kPlaces = 0xea778d4, kMove = 8;
    // The original reads both places without having set them when there is nothing to copy (docs/parity.md).
    const port::Temporary<xmn::world::Vec> from, to;
    *from = *to = {};
    const auto copy = [](xmn::world::Vec* into, const void* place) {
        if (place) std::memcpy(static_cast<void*>(into), place, 12);
    };
    if (values[1]) copy(&*to, zge::place_of_name(kPlaces, values[1]));
    xmn::world::AIEntity* const who = actor(s, this);
    if (!who) return;
    copy(&*from, port::virtual_call<const void*>(who, 13));
    xmn::world::TaskRunner* const tasks = who->tasks.get();
    auto* const task = static_cast<xmn::world::MoveTask*>(xmn::world::take(xmn::world::original::task_pool()));
    if (!task) tasks->queue(kMove, nullptr, 0);
    else tasks->queue(kMove, xmn::world::construct_move_task(task, &*to, &*from, values[2], 1, 0, 0, 0), 0);
}
void ActionEvent::fire_idle(SceneInstance* s) {
    constexpr uint32_t kPlay = 0x12;
    xmn::world::AIEntity* const who = actor(s, this);
    if (!who) return;
    float seconds;
    std::memcpy(&seconds, &values[1], sizeof seconds);
    who->tasks->queue(kPlay, xmn::world::new_play_task(values[2], seconds, 1), 0);
}
uint32_t find_boss(Entity* e, uint32_t* to) {
    constexpr uint32_t kDefinition = 0x4d0, kRank = 0x7c, kBoss = 2;
    if (guest::ref<uint32_t>(guest::ref<uint32_t>(guest::to_guest(e) + kDefinition) + kRank) != kBoss) return 1;
    *to = guest::to_guest(e);
    return 0;
}
void ApplyDamageEvent::fire(SceneInstance* s) {
    if (source) {
        const port::Temporary<uint32_t> node;
        *node = 0;
        port::virtual_call<void>(s, 16, source, &*node, 0u);
        damage.attacker = {entity_of_model(*node)};
    }
    if (HealthState* const h = health_state(s, this)) port::virtual_call<void>(guest::ptr<void>(guest::ref<uint32_t>(guest::to_guest(h) + 4)), 0, &damage, 0u);
}
void AddRuleEvent::fire(SceneInstance* s) {
    HealthState* const h = health_state(s, this);
    if (!h) return;
    if (const uint8_t* const rule = find_damage_rule(h, uint32_t(pool), uint32_t(state), uint32_t(output), uint32_t(source), uint32_t(kind), 0)) {
        guest::ref<float>(guest::to_guest(rule) + 8) = factor;
        return;
    }
    const port::Temporary<DamageRule> rule;
    make_damage_rule(&*rule, source, kind, factor, state, pool);
    rule->output = uint8_t(output);
    add_damage_rule(h, &*rule);
}
void RulesEvent::fire_reset(SceneInstance* s) {
    if (HealthState* const h = health_state(s, this)) h->clear_rules();
}
void RulesEvent::fire_add_threshold(SceneInstance* s) {
    if (HealthState* const h = health_state(s, this)) port::virtual_call<void>(h, 8, percent, 0u);
}
void RulesEvent::fire_reset_thresholds(SceneInstance* s) {
    if (HealthState* const h = health_state(s, this)) port::virtual_call<void>(h, 9, 0u);
}
void SoundEvent::fire(SceneInstance* s) {
    constexpr uint8_t kStream = 5;
    const addr tracked = guest::to_guest(&tracker);
    follow_with_sound(tracked, nullptr);
    if (!object) play_scene_sound(tracked, &sound, nullptr, 0, 0, 1, 0);
    else if (Entity* const e = s ? s->object_of(this, object) : find_by_name(object)) {
        follow_with_sound(tracked, e);
        play_scene_sound(tracked, &sound, e->position(), 0, 0, 1, 0);
    }
    if (stops_with_scene & 1 && guest::ref<uint8_t>(guest::to_guest(&playing) + 2) == kStream && is_slot_playing(guest::to_guest(&playing))) stop_stream_with_scene(guest::ref<uint16_t>(guest::to_guest(&playing)), 1);
}
} // namespace xmn::heroes
