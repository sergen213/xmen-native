#include "world/game_state.h"
#include "world/level.h"
#include "zge/components.h"
#include "zge/bodies.h"
#include "world/program.h"
#include "zge/director.h"
#include "zge/light.h"
#include "zge/physics_world.h"
#include "zge/libraries.h"
#include "world/attack_files.h"
#include "world/spawner.h"
#include "world/aiming.h"
#include "world/behavior_tree.h"
#include "world/definitions.h"
#include "world/entity_life.h"
#include "world/mobile.h"
#include "world/sights.h"
#include "world/original.h"
#include "zge/chunk_file.h"
#include "zge/director.h"
#include "zge/files.h"
#include "zge/original.h"
#include "zge/scene.h"
#include "zge/text.h"
#include <cstdio>
#include <cstring>

namespace xmn::world {
using zge::name_hash;
namespace {
namespace old = original;
enum Kind : int { Bytes = 2, Bits = 1, Numbers = 4, Floats = 5 }; // of properties
addr properties(Spawner* s) { return s->call<addr>(Spawner::Properties); }
addr properties(const zge::SceneObject* point) { return zge::extra_of(point); }
uint32_t bit(addr from, uint32_t number) { return zge::has_property(from, Bits, number) ? 1 : 0; }
addr new_effect(uint32_t name) {
    const addr definition = name ? old::find_effect(name) : 0;
    if (!definition) return 0;
    const addr memory = old::effect_memory(0xb0);
    return memory ? old::construct_effect(memory, definition, 1) : 0;
}
void start_effect_on(addr effect, addr model) {
    guest::ref<addr>(effect + 0x94) = model;
    port::virtual_call<void>(guest::ptr(effect), 3, 0);
}
AIDefinition* kind_of(const Spawner* s) { return guest::ptr<AIDefinition>(s->definition); }
struct Folder { char text[0x100]; };
struct File { char text[0x120]; };
constexpr uint32_t kSpawnerBytes = 0x230;
bool has_parts(addr mesh) { return guest::ref<uint8_t>(mesh) & 8; }
}

// ---- the points
int add_spawn_point(zge::SceneObject* object, void* spawner) {
    constexpr uint32_t kMarker = 7;
    Spawner* const s = static_cast<Spawner*>(spawner);
    if (s->point_count >= Spawner::kPoints) return 0;
    if (object->kind() != kMarker) return 1;
    const addr from = properties(object);
    Spawner::Point& p = s->points[s->point_count++];
    p = {to_ptr(object), zge::name_of(object), 0, 0};
    p.enabled = bit(from, 0);
    return 1;
}
int Spawner::may_use(Spawner* s, const Point* p) {
    if (!p->enabled || p->uses >= zge::whole_property(properties(p->object.get()), Numbers, 4)) return 0;
    return s->checks_room ? s->call<int>(HasRoom, p->object) : 1;
}
zge::SceneObject* Spawner::choose_point(Spawner* s) {
    enum : uint8_t { InTurn, Random };
    if (!s->point_count) return nullptr;
    switch (zge::flag_property(properties(s), Bytes, 0x40)) {
    case InTurn: return s->call<zge::SceneObject*>(NextPoint);
    case Random: return s->call<zge::SceneObject*>(RandomPoint);
    default: return nullptr;
    }
}
zge::SceneObject* Spawner::next_point(Spawner* s) {
    const uint32_t first = s->last_point == ~0u ? 0 : (s->last_point + 1) % s->point_count;
    for (uint32_t i = 0; i < s->point_count; ++i) {
        const uint32_t at = (first + i) % s->point_count;
        Point& p = s->points[at];
        if (!s->call<int>(MayUse, &p)) continue;
        s->last_point = at;
        ++p.uses;
        return p.object.get();
    }
    return nullptr;
}
zge::SceneObject* Spawner::random_point(Spawner* s) {
    uint32_t usable[kPoints], count = 0;
    for (uint32_t i = 0; i < s->point_count; ++i)
        if (s->call<int>(MayUse, &s->points[i])) usable[count++] = i;
    if (!count) return nullptr;
    s->last_point = usable[next_random() % count];
    Point& p = s->points[s->last_point];
    ++p.uses;
    return p.object.get();
}
int Spawner::has_room(Spawner*, zge::SceneObject* point) {
    struct Box { Vec least, most; };
    const zge::Vector& at = zge::world_matrix(point)->row[3];
    Local<Box> box;
    *box = {{-1 + at.x, -4 + at.y, -1 + at.z, 0}, {1 + at.x, 0 + at.y, 1 + at.z, 0}};
    return room_in_physics(&*box, 5, 0, nullptr, nullptr);
}
namespace {
void switch_point(Spawner* s, uint32_t name, uint32_t on) {
    for (uint32_t i = 0; i < s->point_count; ++i) {
        if (s->points[i].name != name) continue;
        if ((s->points[i].enabled != 0) != (on != 0)) s->points[i].enabled = on;
        return;
    }
}
}
void Spawner::enable_point(Spawner* s, uint32_t name) { switch_point(s, name, 1); }
void Spawner::disable_point(Spawner* s, uint32_t name) { switch_point(s, name, 0); }
void Spawner::show_point(Spawner*, zge::SceneObject* point) {
    if (const addr effect = new_effect(zge::whole_property(properties(point), Numbers, 8))) start_effect_on(effect, guest::to_guest(point));
}
void Spawner::show(Spawner* s) {
    if (const addr effect = new_effect(zge::whole_property(properties(s), Numbers, 0x44))) start_effect_on(effect, s->call<addr>(6));
}

// ---- creation and end
Spawner* Spawner::construct(Spawner* s, const char* name, const void* source) {
    old::construct_entity(s, name, source);
    s->table = old::kSpawnerTable;
    s->watcher = old::kSpawnerWatcherTable;
    s->spawned = s->starts_with_update = s->has_place = s->point_count = 0;
    s->checks_room = 1;
    s->since = 0;
    s->figure = {};
    s->members = {};
    s->member_count = 0;
    s->member_room = 0x80000000;
    s->last_point = ~0u;
    const addr from = guest::to_guest(s->entity()->unknown_11());
    s->total = zge::whole_property(from, Numbers, 0x28);
    s->at_start = zge::whole_property(from, Numbers, 0x2c);
    s->enabled = bit(from, 0);
    s->has_no_limit = bit(from, 2);
    s->least = zge::whole_property(from, Numbers, 0x30);
    s->most = zge::whole_property(from, Numbers, 0x34);
    s->interval = zge::number_property(from, Floats, 0x3c);
    s->at_once = zge::whole_property(from, Numbers, 0x38);
    s->starts_again = bit(from, 1);
    s->listener_count = 0;
    s->name[0] = 0;
    return s;
}
void Spawner::destruct(Spawner* s) {
    constexpr uint32_t kForeign = 0x80000000, kRoom = 0x3fffffff;
    s->table = old::kSpawnerTable;
    s->watcher = old::kSpawnerWatcherTable;
    for (int32_t i = 0; i < s->member_count; ++i) old::stop_watching(guest::ptr(s->members.get()[i]), &s->watcher);
    if (!(s->member_room & kForeign)) old::release_physics(s->members.value, (s->member_room & kRoom) * 4);
    s->watcher = old::kNoWatcherTable;
    s->table = old::kGameEntityTable;
    old::destruct_entity(s);
}
void Spawner::set_up(Spawner* s) {
    constexpr int32_t kLeast = 8;
    zge::visit_children(guest::ptr<zge::SceneObject>(s->call<addr>(6)), {old::kAddSpawnPoint}, s);
    if (const int32_t room = s->member_room & 0x3fffffff; room < kLeast) old::reserve_array(&s->members, room * 2 > kLeast ? room * 2 : kLeast, 4);
    zge::GraphicObject* const object = s->entity()->object();
    const char* const text = old::text_of_object(object);
    const char* const part = std::strchr(text, '_');       // "kind_name"
    std::strncpy(s->name, part && part[1] ? part + 1 : text, sizeof s->name - 1);
    s->name[0x1a] = 0;
    if (object) {
        const addr instance = guest::to_guest(object);
        old::show_instance(instance, 0, 1);
        xmn::zge::set_in_world(guest::ptr<zge::GraphicObject>(instance), 0, 1);
        zge::destroy_body_of(guest::ptr<zge::GraphicObject>(instance));
    }
    if (s->enabled) s->call<void>(Start);
}

// ---- one new one
bool Spawner::may_spawn_now(Spawner* s) {
    if (!s->enabled) return false;
    const uint32_t living = s->call<uint32_t>(LivingOfAll);
    return living < s->call<uint32_t>(MostOfAll) && (s->spawned < s->total || s->has_no_limit);
}
bool Spawner::is_done(Spawner* s) { return s->spawned >= s->total && !s->has_no_limit; }
int Spawner::spawn(Spawner* s) {
    s->call<addr>(Properties);
    if (!s->enabled) return Disabled;
    const uint32_t living = s->call<uint32_t>(LivingOfAll);
    if (living >= s->call<uint32_t>(MostOfAll)) return TooMany;
    if (!s->figure) s->figure = {zge::find_loaded_model(1, s->call<uint32_t>(Figure))};
    return s->call<int>(Create, s->call<uint32_t>(ClassName));
}
void Spawner::spawn_at(Spawner* s, const Vec* place, const Vec* rotation) {
    s->has_place = 1;
    s->place.x = place->x, s->place.y = place->y, s->place.z = place->z;
    s->rotation = *rotation;
    s->call<int>(Spawn);
    s->has_place = 0;
}
int Spawner::prepare(Spawner* s, SpawnOrder* o) {
    o->properties = properties(s);
    o->point = {};
    if (!s->has_place) {
        o->point = to_ptr(s->call<zge::SceneObject*>(ChoosePoint));
        if (!o->point) return NoPoint;
    }
    o->model = old::copy_figure(s->figure.value, 3);
    o->mesh = mesh_of_model(guest::ptr<zge::SceneObject>(o->model));
    if (has_parts(o->mesh)) {
        xmn::zge::hide(guest::ptr<zge::SceneObject>(o->model), 1);
        xmn::zge::set_in_world(guest::ptr<zge::GraphicObject>(o->mesh), 1, 1);
    }
    if (s->has_place) {
        old::move_figure(o->model, &s->place);
        old::turn_figure(o->model, &s->rotation);
    } else {
        std::memcpy(static_cast<void*>(&o->axes), zge::world_matrix(o->point.get()), sizeof(Matrix));
        Local<Vec> place, rotation;
        *place = o->axes.position;
        old::rotation_of(&*rotation, &o->axes);
        old::move_figure(o->model, &*place);
        old::turn_figure(o->model, &*rotation);
    }
    // A value of the point comes first. With neither a point nor a value of the spawner the order keeps what the memory had.
    const auto choose = [&](uint32_t& to, uint32_t at_point, uint32_t at_spawner) {
        if (o->point) to = zge::whole_property(properties(o->point.get()), Numbers, at_point);
        if (!to) to = zge::whole_property(o->properties, Numbers, at_spawner);
    };
    choose(o->path, 0xc, 0x48);
    choose(o->target, 0x10, 0x4c);
    choose(o->way, 0x14, 0x50);
    if (o->point && bit(properties(o->point.get()), 1)) o->flags |= 1;
    if (bit(o->properties, 3)) o->flags |= 1;
    std::snprintf(o->name, sizeof o->name, "%s_%d", s->name, int(s->spawned));
    return 3;
}
void Spawner::joined(Spawner* s, const SpawnOrder* o, addr member) {
    ++s->spawned;
    s->since = 0;
    old::watch(guest::ptr(member), &s->watcher);
    if (s->member_count == int32_t(s->member_room & 0x3fffffff)) old::grow_array(&s->members, 4);
    s->members.get()[s->member_count++] = member;
    s->call<void>(OneMore);
    if (o->point) s->call<void>(ShowPoint, o->point);
    s->call<void>(TellListeners, member);
}
void Spawner::member_gone(addr watcher, addr member) {
    Spawner* const s = guest::ptr<Spawner>(watcher - offsetof(Spawner, watcher));
    addr* const members = s->members.get();
    int32_t i = 0;
    while (i < s->member_count && members[i] != member) ++i;
    if (i >= s->member_count) return;
    members[i] = members[--s->member_count];
    s->call<void>(OneLess);
    if (s->call<bool>(IsDone) && !s->member_count) s->call<void>(Show);
}

// ---- when
void Spawner::update(Spawner* s, float dt) {
    if (!s->may_spawn()) return;
    if (s->starts_with_update) return s->call<void>(Start);
    const uint32_t living = uint32_t(s->member_count);
    if (living < s->most) s->since = dt + x87(s->since);
    if (living < s->least) {
        for (uint32_t i = 0; i < s->least - living && s->may_spawn(); ++i) s->call<int>(Spawn);
        return;
    }
    if (!(s->since > s->interval) || living >= s->most) return;
    // Not until there is room for all of them, except for the last ones.
    if (living > s->most - s->at_once && (s->has_no_limit || s->total - s->spawned >= s->at_once)) return;
    for (uint32_t i = 0; i < s->at_once && uint32_t(s->member_count) <= s->most && s->may_spawn(); ++i) s->call<int>(Spawn);
}
void Spawner::start(Spawner* s) {
    if (s->member_count) {
        s->starts_with_update = 1;                         // when it is asked again after its last one is gone
        return;
    }
    for (uint32_t i = 0; i < s->at_start; ++i) s->call<int>(Spawn);
    s->starts_with_update = 0;
}
void Spawner::remove_mobiles(Spawner* s) {
    for (int32_t i = 0; i < s->member_count; ++i) {
        Level& level = guest::ref<Level>(guest::ref<addr>(objects_of_mode() + 0xc));
        reinterpret_cast<zge::ComponentRegistry*>(level.registry)->end(guest::ptr<zge::Component>(s->members.get()[i]));
    }
}
void Spawner::reset(Spawner* s) {
    s->call<void>(RemoveAll);
    const addr from = properties(s);
    s->enabled = bit(from, 0);
    s->since = 0;
    s->spawned = 0;
    s->most = zge::whole_property(from, Numbers, 0x34);
    s->total = zge::whole_property(from, Numbers, 0x28);
    s->last_point = ~0u;
    for (uint32_t i = 0; i < s->point_count; ++i) {
        Point& p = s->points[i];
        const addr of_point = properties(p.object.get());
        p.uses = 0;
        p.enabled = bit(of_point, 0);
    }
    if (s->enabled) s->call<void>(Start);
}
void enable_spawner(Spawner* s, uint32_t on) {
    if (s->enabled == on) return;
    s->enabled = on;
    if (on && !s->spawned) s->call<void>(Spawner::Start);
}
int Spawner::count_living(Spawner* s) {
    int count = 0;
    for (int32_t i = 0; i < s->member_count; ++i)
        if (!port::virtual_call<int>(guest::ptr(s->members.get()[i] + offsetof(AIEntity, damage_interface)), 5)) ++count;
    return count;
}
uint32_t Spawner::get_most(Spawner* s) { return s->most; }
uint32_t Spawner::get_spawned(Spawner* s) { return s->spawned; }
uint32_t Spawner::get_total(Spawner* s) { return s->total; }
void Spawner::set_checks_room(Spawner* s, uint32_t v) { s->checks_room = v; }
void Spawner::add_listener(Spawner* s, addr object, uint32_t value) {
    s->listeners[s->listener_count] = {object, value};
    ++s->listener_count;
}
void Spawner::remove_listener(Spawner* s, addr object) {
    for (uint32_t i = 0; i < s->listener_count;)
        if (s->listeners[i].object == object) s->listeners[i] = s->listeners[--s->listener_count];
        else ++i;
}
void Spawner::tell_listeners(Spawner* s, addr member) {
    for (uint32_t i = 0; i < s->listener_count; ++i) port::virtual_call<void>(guest::ptr(s->listeners[i].object), 0, member, s->listeners[i].value);
}
int Spawner::message(Spawner* s, uint32_t name, void* data) {
    constexpr uint32_t kUpdate = 0, kNoneLeft = 2, kNoAutoReset = 0x17b87a4, kChangeMost = 0x41d1548, kSetUp = 0x49bd240, kHeroDied = 0x7282044, kSpawn = 0xb0300ce, kChangeTotal = 0xd7d6c4c;
    const uint32_t number = guest::to_guest(data);         // some messages carry a number instead of an address
    const auto changed = [&](uint32_t v) { return int32_t(v + number) > 0 ? v + number : 0; };
    switch (name) {
    case kUpdate: s->call<void>(Update, *static_cast<const float*>(data)); return 1;
    case kNoneLeft: s->call<void>(NoneLeft); return 1;
    case kNoAutoReset: s->starts_again = 0; return 1;
    case kChangeMost: s->most = changed(s->most); return 1;
    case kChangeTotal: s->total = changed(s->total); return 1;
    case kSetUp: s->call<void>(SetUp); return 0;
    case kSpawn: s->call<int>(Spawn); return 1;
    case kHeroDied:
        if (s->starts_again) s->call<void>(Reset);
        return 1;
    case name_hash(0, "RESET"): s->call<void>(Reset); return 1;
    case name_hash(0, "Enable"): enable_spawner(s, 1); return 1;
    case name_hash(0, "Disable"): s->enabled = 0; return 1;
    case name_hash(0, "ENABLE_AUTO_RESET"): s->starts_again = 1; return 1;
    case name_hash(0, "DESPAWN"): s->call<void>(RemoveAll); return 1;
    case name_hash(0, "ENABLE_SPAWN_POINT"): s->call<void>(EnablePoint, number); return 1;
    case name_hash(0, "DISABLE_SPAWN_POINT"): s->call<void>(DisablePoint, number); return 1;
    case name_hash(0, "FORCE_INCREMENTAL_SPAWN"):
        for (uint32_t i = 0; i < s->at_once && uint32_t(s->member_count) < s->most; ++i) s->call<int>(Spawn);
        return 1;
    default: return 0;
    }
}

// ---- figures
void open_figures() { if (!old::figure_pack()) old::figure_pack() = to_ptr(zge::open_pack("assets\\NPC.zal")); }
void close_figures() {
    if (!old::figure_pack()) return;
    zge::close(old::figure_pack().get());
    old::figure_pack() = {};
}
FigureLoader* FigureLoader::construct(FigureLoader* f, Spawner* s, uint32_t name, uint32_t) {
    f->spawner = to_ptr(s);
    f->is_reading = f->is_cancelled = 0;
    f->name = name;
    f->memory = {};
    f->size = 0;
    f->table = old::kFigureLoaderTable;
    Catalog::construct(&f->library, old::kLibraryWasRead, guest::to_guest(f));
    f->parts_done = 0;
    f->table = old::kMobileFigureLoaderTable;
    return f;
}
void FigureLoader::destruct(FigureLoader* f) {
    f->table = old::kFigureLoaderTable;
    if (f->memory) zge::engine_heap().release(guest::ptr(f->memory.value));
    Catalog::destruct(&f->library);
}
namespace {
FigureLoader* destroy(FigureLoader* f, addr table, uint32_t with_memory) {
    f->table = table;
    FigureLoader::destruct(f);
    if (with_memory & 1) zge::operator_delete(f);
    return f;
}
// Starts to read the figure of a new spawner unless it is there.
void read_figure(Spawner* s, uint32_t name, addr table) {
    if (!s->figure) s->figure = {zge::find_loaded_model(1, name)};
    if (s->figure) return;
    FigureLoader* const f = FigureLoader::construct(guest::ptr<FigureLoader>(old::allocate(sizeof(FigureLoader))), s, name, 0);
    f->table = table;
    zge::List& all = table == old::kMobileFigureLoaderTable ? old::mobile_figure_loaders() : old::enemy_figure_loaders();
    if (all.first) {
        FigureLoader& newest = guest::ref<FigureLoader>(all.first.value - offsetof(FigureLoader, link));
        if (newest.name == name && newest.is_reading) newest.is_cancelled = 1;
    }
    zge::push_front(&all, &f->link);
    zge::Pack* const pack = old::figure_pack().get();
    zge::select(pack, f->name);
    const uint32_t alignment = zge::alignment_of_selected(pack);
    f->size = (zge::size_of_selected(pack) + alignment - 1) / alignment * alignment;
    void* const memory = zge::engine_heap().allocate(alignment, f->size);
    f->memory = {guest::to_guest(memory)};
    f->is_reading = 1;
    zge::read_selected(pack, memory, 0);
    struct Done { Ptr<FigureLoader> loader; uint32_t unknown_04[3]; };
    port::Temporary<Done> done;
    done->loader = to_ptr(f);
    figure_was_read(&done->loader);
}
template <void F(FigureLoader*)> void end_loaders(zge::List& all) {
    close_figures();
    while (all.first) {
        FigureLoader* const f = guest::ptr<FigureLoader>(all.first.value - offsetof(FigureLoader, link));
        zge::remove(&all, &f->link);
        F(f);
    }
}
void delete_loader(FigureLoader* f) { port::virtual_call<void>(f, 0, 1); }
// The effects of a character, from character.xml beside its animations; read once.
addr effects_of(uint32_t name) {
    if (zge::HashEntry* const known = zge::find(&old::characters(), name)) return guest::to_guest(known);
    if (!zge::find_entry(nullptr, 0, name, 0, 0)) return 0;
    port::Temporary<Folder> folder;
    port::Temporary<File> path;
    std::snprintf(folder->text, sizeof folder->text, "%s", zge::path_of_animation_bank(name));
    char* const end = std::strrchr(folder->text, '\\');
    *(end ? end : folder->text) = 0;
    std::snprintf(path->text, sizeof path->text, "%s\\character.xml", folder->text);
    port::Temporary<int32_t> size;
    zge::exists(path->text, &*size);
    return *size ? old::construct_character(old::allocate(0x30), name, path->text) : 0;
}
}
FigureLoader* FigureLoader::destroy_enemy(FigureLoader* f, uint32_t with_memory) { return destroy(f, old::kEnemyFigureLoaderTable, with_memory); }
FigureLoader* FigureLoader::destroy_mobile(FigureLoader* f, uint32_t with_memory) { return destroy(f, old::kMobileFigureLoaderTable, with_memory); }
FigureLoader* destroy_plain_loader(FigureLoader* f, uint32_t with_memory) { return destroy(f, old::kFigureLoaderTable, with_memory); }
void Spawner::enable_all_points(Spawner* s, uint32_t on) {
    for (uint32_t i = 0; i < s->point_count; ++i) s->points[i].enabled = on;
}
void finish_loader(FigureLoader* f) {
    enum Slot : uint32_t { Delete, ListOfIts };            // of a loader
    Spawner* const first = f->spawner.get();
    if (!first->figure) first->figure = {zge::find_loaded_model(1, f->name)};
    if (Spawner* const s = f->spawner.get()) s->call<void>(Spawner::Create, f->unknown_14);
    zge::List* const list = port::virtual_call<zge::List*>(f, ListOfIts);
    zge::remove(list, &f->link);
    port::virtual_call<void>(f, Delete, 1u);
    // The others that wait in the list share what has just been read.
    const auto loader_of = [](zge::Link* l) { return l ? reinterpret_cast<FigureLoader*>(reinterpret_cast<uint8_t*>(l) - offsetof(FigureLoader, link)) : nullptr; };
    for (FigureLoader* waiting = loader_of(list->first.get()); waiting;) {
        FigureLoader* const next = loader_of(waiting->link.next.get());
        zge::remove(list, &waiting->link);
        if (Spawner* const s = waiting->spawner.get()) s->call<void>(Spawner::Spawn);
        port::virtual_call<void>(waiting, Delete, 1u);
        waiting = next;
    }
}
void library_was_read(uint32_t, FigureLoader* f) {
    if (++f->parts_done >= 2) finish_loader(f);
}
void figure_was_read(Ptr<FigureLoader>* done) {
    FigureLoader* const f = done->get();
    if (f->is_cancelled) f->is_reading = 0;
    else {
        Spawner* const s = f->spawner.get();
        if (!s->figure) s->figure = {guest::to_guest(zge::figure_from_memory(0, f->name, f->memory.get(), f->size))};
        zge::engine_heap().release(guest::ptr(f->memory.value));
        f->memory = {};
        f->is_reading = 0;
        const addr mesh = mesh_of_model(s->figure.get());
        if (has_parts(mesh)) {
            xmn::zge::hide(guest::ptr<zge::SceneObject>(s->figure.value), 0);
            xmn::zge::set_in_world(guest::ptr<zge::GraphicObject>(mesh), 0, 1);
        }
    }
    if (++f->parts_done >= 2) finish_loader(f);
}

// ---- both kinds
namespace {
Spawner* new_spawner(const char* name, void* source, addr table, addr watcher, addr definition) {
    Spawner* const s = Spawner::construct(guest::ptr<Spawner>(old::allocate(kSpawnerBytes)), name, source);
    s->table = table;
    s->watcher = watcher;
    s->definition = definition;
    return s;
}
struct SpawnerSource { uint32_t unknown_00; addr object; uint32_t unknown_08[3]; addr definition; };
struct Name { char text[0x40]; };
void read_name(const SpawnerSource& source, char* to) { zge::text_property(xmn::world::first_properties(source.object), 6, 4, to); }
}
// ---- enemies
void start_enemy_spawners() {
    open_figures();
    zge::clear(&old::enemy_figure_loaders());
}
void end_enemy_spawners() { end_loaders<delete_loader>(old::enemy_figure_loaders()); }
Spawner* create_enemy_spawner(const char* name, void* source_at) {
    auto& source = *static_cast<SpawnerSource*>(source_at);
    port::Temporary<Name> kind;
    read_name(source, kind->text);
    source.definition = guest::to_guest(find_definition(create_definitions(), kind->text));
    Spawner* const s = new_spawner(name, &source, old::kEnemySpawnerTable, old::kEnemySpawnerWatcherTable, source.definition);
    load_enemy(s);
    return s;
}
void destruct_enemy_spawner(Spawner* s) {
    port::Temporary<std::array<char, 0x100>> path;
    std::snprintf(path->data(), path->size(), "%s/%s.xml", "Assets/Btrees", kind_of(s)->behaviors);
    s->table = old::kEnemySpawnerTable;
    s->watcher = old::kEnemySpawnerWatcherTable;
    forget_behaviors(behavior_library(), name_hash(0, path->data()));
    Spawner::destruct(s);
}
Spawner* delete_enemy_spawner(Spawner* s, uint32_t with_memory) {
    destruct_enemy_spawner(s);
    if (with_memory & 1) zge::operator_delete(s);
    return s;
}
void set_up_enemies(Spawner* s) {
    constexpr uint32_t kNewSpawner = 0x17b87b2;
    Spawner::set_up(s);
    const uint32_t group = zge::whole_property(properties(s), Numbers, 0x24);
    if (!group) return;
    if (const addr g = old::find_named(old::named_objects(), group)) port::virtual_call<int>(guest::ptr(g), 8, kNewSpawner, s);
}
void remove_enemies(Spawner* s) {
    for (int32_t i = 0; i < s->member_count; ++i) {
        AIEntity* const e = guest::ptr<AIEntity>(s->members.get()[i]);
        const AIDefinition* const d = e->definition.get();
        e->call<void>(34, d && d->name == name_hash(0, "JasonLittle") ? 0 : 1);
    }
}
int create_enemy(Spawner* s, uint32_t class_name) {
    (void)class_name;
    enum Sight : uint32_t { Calm = 1, Far, Near, Endless, Unlimited };
    // For a new one at a given place the original leaves path, target and way unset, and Prepare asks the spawner for them only when the
    // stack held 0 there. Ours are always 0: it always asks, so every copy of Multiple Man gets the target of its spawner.
    Local<SpawnOrder> order;
    const int result = s->call<int>(Spawner::Prepare, &*order);
    if (result != 3) return result;
    const addr from = properties(s);
    const AIDefinition* const d = kind_of(s);
    port::Temporary<EntitySource> source;
    source->scene_object[0] = old::skeleton_of(order->model);
    source->spawner = zge::whole_property(from, Numbers, 0x24);
    source->path = order->path;
    source->definition = to_ptr(const_cast<AIDefinition*>(d));
    source->team = zge::flag_property(from, Bytes, 0x55);
    source->target = order->target;
    source->way = order->way;
    source->order_flag_1 = order->flags & 1;
    source->spawner_itself = guest::to_guest(s);
    source->setting_5c = zge::whole_property(from, Numbers, 0x5c);
    AIEntity* const e = guest::ptr<AIEntity>(old::make_component(old::registry_of_game(), d->voice, order->name, &*source, 0));
    const uint32_t sight = zge::flag_property(from, Bytes, 0x54), animation = zge::whole_property(from, Numbers, 0x58);
    if (!d->spawns_quietly || animation) {
        PlayTask* const task = new_task<PlayTask>();
        std::memset(&task->animation, 0, offsetof(PlayTask, place) - offsetof(PlayTask, animation));
        task->place.x = 0;                                 // sic: the rest of the place stays unset, nothing reads it here
        task->animation = animation;
        add_task(e->tasks.get(), Task(0x1e), task);
        Ptr<PlayTask> mine = to_ptr(task);
        release(mine);
    }
    const addr test = sight == Calm ? old::kCalmSight : sight == Far ? old::kFarSight : sight == Endless ? old::kEndlessSight : sight == Unlimited ? old::kUnlimitedSight : old::kNearSight;
    add_member(target_manager(), e, e->team, 5, test, 0);
    s->call<void>(Spawner::Joined, &*order, e);
    return 3;
}
int load_enemy(Spawner* s) {
    struct Motion { uint8_t unknown_00[0x20], is_loaded, unknown_21[3]; uint32_t name; addr record; }; // an animation of a weapon
    properties(s);
    port::Temporary<std::array<uint32_t, 0x82>> reactions; // the tables exist as long as one of these does
    port::Temporary<std::array<uint32_t, 2>> attacks;
    construct_reactions(reinterpret_cast<Reactions*>(reactions->data()));
    construct_attacks(reinterpret_cast<Attacks*>(attacks->data()));
    AIDefinition* const d = kind_of(s);
    const uint32_t figure = d->figure;
    port::Temporary<Folder> path;
    port::Temporary<File> file;
    std::snprintf(path->text, sizeof path->text, "%s/%s.xml", "Assets/Btrees", d->behaviors);
    behaviors_named(behavior_library(), path->text);
    const auto library = [] { return guest::ref<addr>(guest::ref<addr>(xmn::world::objects_of_mode() + 0xc) + 0x158); };
    for (int32_t i = 0; i < d->weapons.count; ++i) {
        const auto& motions = guest::ref<Array<Ptr<Motion>>>(d->weapons.items.get()[i].weapon + 0x30);
        for (int32_t k = 0; k < motions.count; ++k) {
            Motion& m = *motions.items.get()[k];
            if (m.is_loaded) continue;
            zge::load_animations(zge::picture_set(), m.name);
            std::snprintf(path->text, sizeof path->text, "%s", zge::path_of_animation_bank(m.name));
            char* const end = std::strrchr(path->text, '\\');
            *(end ? end : path->text) = 0;
            std::snprintf(file->text, sizeof file->text, "%s\\DIRECTOR.XML", path->text);
            port::Temporary<int32_t> size;
            zge::exists(file->text, &*size);
            if (*size) {
                zge::load_scripts(file->text, library(), nullptr, 0);
                if (const addr director = guest::to_guest(zge::find_library_script(library(), m.name))) {
                    const addr memory = old::effect_memory(0xb0);
                    const addr effect = memory ? old::construct_effect(memory, director, 1) : 0;
                    guest::ref<uint32_t>(effect + 0x3c) = 0;
                    port::virtual_call<void>(guest::ptr(effect), 3, 0);
                }
                m.record = old::effect_record(m.name);
            }
            m.is_loaded = 1;
        }
    }
    const bool known = zge::find(&old::characters(), d->scene) != nullptr;
    const addr effects = effects_of(d->scene);
    if (!known) {
        if (effects) old::newest_character_effects() = guest::ref<uint32_t>(effects + 0x10);
        share_attacks(reinterpret_cast<Attacks*>(&d->attacks));
    }
    d->effects = effects;
    read_figure(s, figure, old::kEnemyFigureLoaderTable);
    destruct_attacks(reinterpret_cast<Attacks*>(attacks->data()));
    destruct_reactions(reinterpret_cast<Reactions*>(reactions->data()));
    return 3;
}
uint32_t class_of_enemy(Spawner* s) { return kind_of(s)->voice; }
uint32_t enemies_living(Spawner*) { return old::enemies_living(); }
void one_enemy_more(Spawner*) { ++old::enemies_living(); }
void one_enemy_less(Spawner*) { if (old::enemies_living()) --old::enemies_living(); }
void no_enemies_left(Spawner*) { old::enemies_living() = 0; }

// ---- mobiles
void start_mobile_spawners() {
    open_figures();
    zge::clear(&old::mobile_figure_loaders());
}
void end_mobile_spawners() { end_loaders<delete_loader>(old::mobile_figure_loaders()); }
Spawner* create_mobile_spawner(const char* name, void* source_at) {
    auto& source = *static_cast<SpawnerSource*>(source_at);
    port::Temporary<Name> kind;
    read_name(source, kind->text);
    effects_of(name_hash(0, kind->text));
    source.definition = guest::to_guest(mobile_definition(mobile_definitions(), kind->text));
    Spawner* const s = new_spawner(name, &source, old::kMobileSpawnerTable, old::kMobileSpawnerWatcherTable, source.definition);
    load_mobile(s);
    return s;
}
Spawner* delete_mobile_spawner(Spawner* s, uint32_t with_memory) {
    s->table = old::kMobileSpawnerTable;
    s->watcher = old::kMobileSpawnerWatcherTable;
    Spawner::destruct(s);
    if (with_memory & 1) zge::operator_delete(s);
    return s;
}
int create_mobile(Spawner* s, uint32_t class_name) {
    (void)class_name;
    constexpr uint32_t kLayer = 5;
    Local<SpawnOrder> order;
    const int result = s->call<int>(Spawner::Prepare, &*order);
    if (result != 3) return result;
    properties(s);
    Local<Vec> rotation, velocity;
    port::Temporary<MobileOrder> wanted;
    port::Temporary<MobileSource> source;
    source->scene_object[0] = old::skeleton_of(order->model);
    old::rotation_of(&*rotation, &order->axes);
    wanted->definition = to_ptr(static_cast<const char*>(guest::ptr<MobileDefinition>(s->definition)->text));
    wanted->layer = kLayer;
    wanted->place = to_ptr(static_cast<const Vec*>(&order->axes.position));
    wanted->rotation = to_ptr(static_cast<const Vec*>(&*rotation));
    wanted->velocity = to_ptr(static_cast<const Vec*>(&*velocity));
    wanted->model = order->model;
    wanted->path = order->path;
    source->order = to_ptr(static_cast<const MobileOrder*>(&*wanted));
    const addr made = old::make_named_component(old::registry_of_game(), text::kMobile, order->name, &*source, 0);
    s->call<void>(Spawner::Joined, &*order, made);
    return 3;
}
int load_mobile(Spawner* s) {
    properties(s);
    MobileDefinition* const d = guest::ptr<MobileDefinition>(s->definition);
    const uint32_t figure = d->geometry;
    d->effects = effects_of(d->path_name);
    read_figure(s, figure, old::kMobileFigureLoaderTable);
    return 3;
}
uint32_t class_of_mobile(Spawner* s) { return guest::ptr<MobileDefinition>(s->definition)->name; }
uint32_t mobiles_living(Spawner*) { return old::mobiles_living(); }
void one_mobile_more(Spawner*) { ++old::mobiles_living(); }
void one_mobile_less(Spawner*) { if (old::mobiles_living()) --old::mobiles_living(); }
void no_mobiles_left(Spawner*) { old::mobiles_living() = 0; }
} // namespace xmn::world
