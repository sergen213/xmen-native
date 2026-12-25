#include "world/definitions.h"
#include "world/entity.h"
#include "zge/animation.h"
#include "zge/animation_player.h"
#include "zge/original.h"
#include "zge/xml.h"
#include <cstring>

namespace xmn::world {
using zge::name_hash, zge::XmlDocument;
namespace {
namespace old = original;
struct Text { char text[0x100]; };
using Path = port::Temporary<Text>;
Definitions* the_definitions() { return guest::ptr<Definitions>(old::definitions()); }

// Up to 32 characters, zeros behind them; there may be no zero at the end.
void fill_name(char* to, const char* from) {
    uint32_t i = 0;
    for (; i < 0x20 && from[i]; ++i) to[i] = from[i];
    for (; i < 0x20; ++i) to[i] = 0;
}

class Document {
    port::Temporary<XmlDocument> xml_;
public:
    Document() { xml_->create(); }
    ~Document() { xml_->destroy(); }
    XmlDocument* operator->() const { return &*xml_; }
    XmlDocument* get() const { return &*xml_; }
};
// Text of an attribute, without the white space around it.
class Value {
    zge::TemporaryString text_;
public:
    Value(const Document& xml, const char* name) {
        zge::TemporaryString whole;
        xml->attribute(&*whole, name);
        zge::trimmed(&*text_, *whole);
    }
    explicit operator bool() const { return text_->length >= 1; }
    const char* text() const { return text_->text.get(); }
    uint32_t hash() const { return name_hash(0, text()); }
    int scan(float* to) const { return zge::original::c_sscanf(text(), guest::ptr<const char>(zge::original::kFloatFormat), to); }
    int scan(int32_t* to) const { return zge::original::c_sscanf(text(), guest::ptr<const char>(zge::original::kIntegerFormat), to); }
    bool flag() const {
        port::Temporary<int32_t> number;                   // 0 if the text is no number
        scan(&*number);
        return *number != 0;
    }
};
// All of these leave `to` alone when the attribute is missing or empty.
template <class T> void read(const Document& xml, const char* name, T& to) { if (const Value v(xml, name); v) v.scan(&to); }
void read(const Document& xml, const char* name, uint32_t& to) { read(xml, name, reinterpret_cast<int32_t&>(to)); }
template <class T> void read_flag(const Document& xml, const char* name, T& to) { if (const Value v(xml, name); v) to = v.flag(); }
template <class T> void read_flag_or_off(const Document& xml, const char* name, T& to) { const Value v(xml, name); to = v ? v.flag() : 0; }
void read_name(const Document& xml, const char* name, uint32_t& to) { if (const Value v(xml, name); v) to = v.hash(); }
void read_text(const Document& xml, const char* name, char (&to)[0x20]) {
    if (const Value v(xml, name); v) std::strncpy(to, v.text(), 0x1f), to[0x1f] = 0;
}
uint32_t name_of(const Document& xml, const char* name) { return Value(xml, name).hash(); } // also of an empty text
bool is_called(const Document& xml, const char* name) { return xml->hashed_name() == name_hash(0, name); }
template <class F> void each(const Document& xml, F f) { do f(); while (xml->next(nullptr)); }

// ---- maps from names to what was read
bool contains(addr map, const char* key, addr* value) {
    const addr at = old::find_key(map, key);
    port::Temporary<uint8_t> valid;
    old::is_valid_key(map, &*valid, at);
    if (*valid) *value = old::value_of_key(map, at);
    return *valid;
}
template <class F> void destroy_map(Ptr<addr> field, F destroy) {
    const auto map = [&] { return *field; };
    for (;;) {
        const addr at = old::first_key(map());
        port::Temporary<uint8_t> valid;
        old::is_valid_key(map(), &*valid, at);
        if (!*valid) break;
        if (const addr value = old::value_of_key(map(), at)) destroy(value);
        old::remove_key(map(), at);
    }
    if (const addr m = map()) {
        old::destruct_map(m);
        old::release_physics_block(m, 0xc, 0x19);
    }
}
void destroy_object(addr object) { if (object) port::virtual_call<void>(guest::ptr(object), 0, 1); }
template <class T> void release_array(AIDefinition::List<T>& a) {
    if (!(a.room & kForeignMemory)) old::release_physics(a.items.value, (a.room & 0x3fffffff) * sizeof(T));
}

// ---- readers of sounds: while they are open the loader of the game hands them the elements with their name
struct Scope {
    addr table;
    uint32_t name, unknown_08[2];
    uint8_t is_open, unknown_11[3];
    addr target, targets;
    uint32_t count, position;
};
class OpenScope {
    port::Temporary<Scope> scope_;
public:
    OpenScope(uint32_t name, addr table, void* target, bool lists = true) {
        scope_->table = old::kScopeTable;
        scope_->name = name;
        old::open_scope(old::xml_loader(), &*scope_);
        scope_->table = table;
        scope_->target = guest::to_guest(target);
        if (!lists) return;
        scope_->targets = guest::to_guest(&scope_->target);
        scope_->count = 1;
    }
    ~OpenScope() {
        scope_->table = old::kScopeTable;
        if (scope_->is_open & 1) old::close_scope(old::xml_loader(), &*scope_);
    }
};
void read_scopes(const Document& xml, const char* path) { port::virtual_call<void>(guest::ptr(old::xml_loader()), 3, xml.get(), path, 0, 1, 1); }

addr new_ai_sounds(const char* name) {
    const addr sounds = old::allocate(0x5c);
    old::construct_sounds_base(sounds);
    old::construct_ai_sounds(sounds + 4, name, guest::ptr<const char>(old::kAISounds));
    old::finish_ai_sounds(sounds);
    return sounds;
}
addr new_voices(const char* name) { return old::construct_voices(old::allocate(0x10), name, guest::ptr<const char>(old::kAITaskList)); }
addr new_projectile_sounds(const char* path) { return old::construct_projectile_sounds(old::allocate(0x48), path, guest::ptr<const char>(old::kProjectileSounds)); }
}

bool enter_section(XmlDocument* xml, const char* root, const char* section) {
    xml->rewind();
    if (!xml->next(root)) return false;
    xml->into();
    return xml->hashed_name() == name_hash(0, section) || xml->next(section);
}
uint32_t projectile_number(const char* name) {
    static constexpr uint32_t kNames[] = {name_hash(0, "9mmSldGrntNC"), name_hash(0, "9mmSldGrntWO"), 0x3e221d, name_hash(0, "9mmLT"),
        name_hash(0, "45calMM"), name_hash(0, "DefSentinelMissile"), 0x6d5b3b5, name_hash(0, "JetPackMissile"), name_hash(0, "RocketSldNC"),
        name_hash(0, "RocketSldWO"), name_hash(0, "HAILSTORM"), name_hash(0, "Fireball"), name_hash(0, "SliceTheAir"), name_hash(0, "FlySentBurst")};
    const uint32_t hash = name_hash(0, name);
    uint32_t i = 0;
    while (i < std::size(kNames) && kNames[i] != hash) ++i;
    return i;
}
addr target_choice(uint32_t name) {
    switch (name) {
    case name_hash(0, "ColossusCompare"): return old::kByRank;
    case name_hash(0, "GiantSentinelCompare"): return old::kByScore;
    case name_hash(0, "DemonNCCompare"): return old::kByKind;
    default: return 0;
    }
}
addr target_order(uint32_t name) {
    switch (name) {
    case name_hash(0, "GiantSentinelFitness"): return old::kChooseSentinelTarget;
    case name_hash(0, "DemonNCFitness"): return old::kChooseNightcrawlerTarget;
    case name_hash(0, "SpecifiedTarget"): return old::kChooseGivenTarget;
    case name_hash(0, "ColossusFitnessNCC"): return old::kChooseColossusTarget;
    default: return 0;
    }
}

// ---- what a definition holds
uint32_t director_named(const AIDefinition* d, uint32_t key) {
    for (int32_t i = 0; i < d->directors.count; ++i)
        if (const Director& e = d->directors.items.get()[i]; e.key == key) return e.name;
    return 0;
}
const Director* first_director(AIDefinition* d) {
    d->current_director = 0;
    return d->directors.count > 0 ? d->directors.items.get() : nullptr;
}
const Director* next_director(AIDefinition* d) { return ++d->current_director < d->directors.count ? d->directors.items.get() + d->current_director : nullptr; }
Setting* setting_named(const AIDefinition* d, uint32_t name) {
    for (int32_t i = 0; i < d->settings.count; ++i)
        if (Setting* const s = d->settings.items.get() + i; s->name == name) return s;
    return nullptr;
}

AIDefinition* construct_definition(AIDefinition* d) {
    d->loaded = 0;
    d->voice = d->figure = 0;
    d->height = d->radius = d->phantom_offset = d->body_angles[0] = d->body_angles[1] = 0;
    d->body_shape = 0;
    d->collides_by_bones = d->blocked_by_player = 0;
    d->eye_height = 0;
    d->animation_set = 0;
    d->ragdoll_touches = d->falls_as_ragdoll = d->spawns_quietly = 1;
    d->body = AIDefinition::Grunt;
    d->circle_time = 2;
    d->idle_time = 3;
    d->hits_to_counter = 5;
    d->boss_camera_offset = 0;
    d->minds_allies = 1;
    d->animation_library = 0;
    old::construct_attacks(&d->attacks);
    old::construct_reactions(&d->reactions);
    d->animation_factor = d->turn_speed = 0;
    d->movement = AIDefinition::Walks;
    d->health_bar = -1;
    d->most_hits = -1;
    d->shows_health = 1;
    d->invulnerable = 0;
    d->has_ragdoll = 1;
    d->targetable = 1;
    d->always_targetable = d->chooses_target = 0;
    d->target_order = d->target_choice = 0;
    d->middle_bone = d->head_bone = d->freezable = 0;
    d->vulnerable_factor = d->serious_factor = 1;
    d->weapons = {{guest::to_guest(d->first_weapons)}, 0, kForeignMemory | 4};
    d->filters = {{guest::to_guest(d->first_filters)}, 0, kForeignMemory | 4};
    d->directors = {{guest::to_guest(d->first_directors)}, 0, kForeignMemory | 16};
    d->settings = {to_ptr(d->first_settings), 0, kForeignMemory | 4};
    d->sounds = d->voices = 0;
    d->sound_bone_count = 0;
    d->health_bar_of_two = 0;
    d->radar_kind = 1;
    d->text[0] = 0;
    d->name = 0;
    d->animation_bank[0] = d->behaviors[0] = d->attack_file[0] = d->reaction_file[0] = d->health_icon[0] = 0;
    std::memset(d->pools, 0, sizeof d->pools);
    d->current_director = 0;
    d->animations = {};
    d->has_factors[0] = d->has_factors[1] = 0;
    return d;
}
void destruct_definition(AIDefinition* d) {
    destroy_object(d->body_shape);
    destroy_object(d->sounds);
    destroy_object(d->voices);
    destroy_object(d->animations.value);
    release_array(d->settings);
    release_array(d->directors);
    release_array(d->filters);
    release_array(d->weapons);
    old::destruct_reactions(&d->reactions);
    old::destruct_attacks(&d->attacks);
}
void destruct_weapon(WeaponType* w) {
    if (WeaponProperties* const p = w->properties.get()) {
        if (w->kind == kRaycastMelee) {
            destroy_object(static_cast<RayProperties*>(p)->projectile_sounds);
            destroy_object(static_cast<RayProperties*>(w->properties.get())->scanning_sounds);
        } else if (w->kind == kRanged) destroy_object(static_cast<GunProperties*>(p)->projectile_sounds);
        destroy_object(w->properties->sounds);
        zge::operator_delete(w->properties.get());
    }
    if (!(w->assets.room & kForeignMemory)) old::release_physics(w->assets.items.value, (w->assets.room & 0x3fffffff) * 4);
}

// ---- the collection
Definitions* construct_definitions(Definitions* all) {
    for (addr* const map : {&all->types, &all->weapons, &all->assets}) {
        const addr memory = old::allocate_physics_block(0xc, 0x19);
        *map = memory ? old::construct_map(memory) : 0;
    }
    all->animations = zge::create_library();
    all->animation_files = to_ptr(zge::create_array(10));
    return all;
}
Definitions* create_definitions() {
    if (!old::definitions()) old::definitions() = guest::to_guest(construct_definitions(guest::ptr<Definitions>(old::allocate(sizeof(Definitions)))));
    return the_definitions();
}
void destruct_definitions(Definitions* all) {
    zge::destroy(all->animation_files.get());
    zge::close_library(all->animations);
    destroy_map(to_ptr(&all->types), [](addr d) {
        destruct_definition(guest::ptr<AIDefinition>(d));
        zge::operator_delete(guest::ptr(d));
    });
    destroy_map(to_ptr(&all->weapons), [](addr w) {
        destruct_weapon(guest::ptr<WeaponType>(w));
        zge::operator_delete(guest::ptr(w));
    });
    destroy_map(to_ptr(&all->assets), [](addr a) { zge::operator_delete(guest::ptr(a)); });
}
void destroy_definitions() {
    if (Definitions* const all = the_definitions()) {
        destruct_definitions(all);
        zge::operator_delete(all);
    }
    old::definitions() = 0;
}
AIDefinition* add_definition(Definitions* all, const char* name) {
    AIDefinition* const d = construct_definition(guest::ptr<AIDefinition>(old::allocate(sizeof(AIDefinition))));
    fill_name(d->text, name);
    d->text[0x1f] = 0;
    d->name = name_hash(0, d->text);
    old::insert_key(all->types, d->text, guest::to_guest(d));
    return d;
}
WeaponType* add_weapon(Definitions* all, const char* name) {
    WeaponType* const w = guest::ptr<WeaponType>(old::allocate(sizeof(WeaponType)));
    w->loaded = 0;
    w->figure = w->figure_definition = w->kind = 0;
    w->assets = {{}, 0, kForeignMemory};
    w->properties = {};
    fill_name(w->text, name);
    w->text[0x1f] = 0;
    old::insert_key(all->weapons, w->text, guest::to_guest(w));
    return w;
}
SceneAsset* add_asset(Definitions* all, const char* name) {
    SceneAsset* const a = guest::ptr<SceneAsset>(old::allocate(sizeof(SceneAsset)));
    a->loaded = 0;
    a->name = a->unknown_28 = 0;
    fill_name(a->text, name);
    a->text[0x1f] = 0;
    a->loaded = 0;
    a->name = name_hash(0, name);
    old::insert_key(all->assets, a->text, guest::to_guest(a));
    return a;
}
static void set_path(const Path& path, const char* format, const char* name) { std::snprintf(path->text, sizeof path->text, format, name); }
static void set_key(const Path& key, const char* name) {
    std::strncpy(key->text, name, sizeof key->text - 1);
    old::lower_case(key->text);
}
WeaponType* weapon_named(Definitions* all, const char* name) {
    Path path, key;
    set_path(path, "Assets/AIWpns/%s.xml", name);
    set_key(key, name);
    if (addr known = 0; contains(all->weapons, key->text, &known)) return guest::ptr<WeaponType>(known);
    WeaponType* const w = add_weapon(all, key->text);
    load_weapon(all, w, path->text);
    return w;
}
AIDefinition* find_definition(Definitions* all, const char* name) { return definition_named(all, name, 0); }
AIDefinition* definition_named(Definitions* all, const char* name, uint8_t as_parent) {
    Path path, key;
    set_path(path, "Assets/AITypes/%s.xml", name);
    set_key(key, name);
    AIDefinition* d;
    if (addr known = 0; contains(all->types, key->text, &known)) {
        d = guest::ptr<AIDefinition>(known);
        if (!d->loaded || as_parent || d->body_shape) return d;
    } else {
        d = add_definition(all, key->text);
        load_definition(all, d, path->text);
        if (!d->loaded || as_parent) return d;
    }
    Local<Vec> bottom, top;
    top->y = d->height * x87(0.5f);
    bottom->y = -top->y;
    const addr shape = old::allocate_physics_block(0x30, 0x24);
    guest::ref<uint16_t>(shape + 4) = 0x30;
    d->body_shape = old::construct_capsule(shape, &*bottom, &*top, d->radius);
    set_path(path, "Assets/NPCs/NPCAnims/%s.xml", d->animation_bank);
    d->animation_library = all->animations;
    load_animations(all, all->animations, path->text);
    if (*d->attack_file) {
        set_path(path, "Assets/AIAttack/%s.xml", d->attack_file);
        old::read_attacks(&d->attacks, path->text);
    }
    set_path(path, "Assets/AIReact/%s.xml", d->reaction_file);
    old::read_reactions(&d->reactions, path->text);
    set_path(path, "assets/NPCs/NPCAnims/%s.mad", d->animation_bank);
    d->animations = {old::construct_blends(old::allocate(0x10), path->text)};
    return d;
}
void load_animations(Definitions* all, uint32_t library, const char* file) {
    zge::PointerArray* const files = all->animation_files.get();
    const uint32_t hash = name_hash(0, file);
    for (uint32_t i = 0; i < files->count; ++i) if (files->items.get()[i].value == hash) return;
    zge::append(files, guest::ptr(hash));
    Document xml;
    xml->load(file);
    xml->next("AssetLib");
    if (xml->into()) each(xml, [&] {
        if (!is_called(xml, "Asset")) return;
        zge::TemporaryString animation, name;
        xml->attribute(&*animation, "file");
        xml->attribute(&*name, "hashname");
        Path path;
        std::snprintf(path->text, sizeof path->text, "Assets/NPCs/NADs/%s", old::file_name(animation->text.get()));
        zge::load_animation(library, path->text, name_hash(0, name->text.get()));
    });
    zge::end_loading();
}

// ---- weapons
static void read_weapon_sounds(const Document& xml, WeaponType* w, const char* path, addr* projectile, addr* scanning) {
    const addr sounds = old::allocate(0x3c);
    old::construct_sounds_base(sounds);
    old::construct_weapon_sounds(sounds + 4, 0, 0);
    guest::ref<addr>(sounds) = old::kWeaponSoundsTable;
    const OpenScope whole(name_hash(0, "WeaponSounds"), old::kSoundScopeTable, guest::ptr(sounds));
    if (projectile) {
        *projectile = new_projectile_sounds(path);
        if (scanning) *scanning = new_projectile_sounds(path);
        const OpenScope flying(name_hash(0, "ProjectileSounds"), old::kSoundScopeTable, guest::ptr(*projectile));
        const OpenScope scans(name_hash(0, "ScanningSounds"), old::kSoundScopeTable, guest::ptr(scanning ? *scanning : *projectile));
        read_scopes(xml, path);
    } else read_scopes(xml, path);
    w->properties->sounds = sounds;
}
static void read_gun(const Document& xml, GunProperties* gun) {
    enter_section(xml.get(), "Weapon", "Ammunition");
    gun->projectile = projectile_number(Value(xml, "ProjectileType").text());
    read(xml, "ClipSize", gun->clip_size);
    read(xml, "MaxAmmo", gun->most_ammunition);
    read_flag(xml, "RandomInitClip", gun->random_clip);
    read(xml, "ReloadTime", gun->reload_time);
    enter_section(xml.get(), "Weapon", "Firing");
    read(xml, "FireTime", gun->fire_time);
    read(xml, "BurstFireCount", gun->burst_count);
    read(xml, "BurstDelay", gun->burst_delay);
    read_flag_or_off(xml, "AimLROnly", gun->aims_sideways_only);
    read_flag_or_off(xml, "DontLead", gun->does_not_lead);
    gun->muzzle_flash = name_of(xml, "MuzzleFlash");
    gun->muzzle = name_of(xml, "MuzzlePoint");
    gun->create_director = name_of(xml, "CreateDirector");
    gun->fire_director = name_of(xml, "FireDirector");
    read(xml, "CacheSize", gun->cache_size);
}
static void read_ray(const Document& xml, RayProperties* ray) {
    ray->beam_length = 90;
    ray->error = 4;
    ray->duration = 2.86598849f;
    ray->sweep_spread = 45;
    ray->sweep_delay = 0.5f;
    ray->sweep_acceleration = 2;
    ray->target_effect[0] = 0;
    ray->tracks = 0;
    ray->sweeps = 1;
    ray->effect[0] = 0;
    ray->projection_speed = 80;
    ray->fires_outside_cone = 0;
    ray->aim_cone = 45;
    if (!enter_section(xml.get(), "Weapon", "RaycastType")) return;
    zge::read_flag(xml.get(), "DoSweep", ray->sweeps, &ray->sweeps);
    const auto text = [&](const char* name, char (&to)[0x20]) { fill_name(to, Value(xml, name).text()); };
    text("VFXName", ray->effect);
    text("AimingVFXName", ray->aim_effect);
    text("VFXTarget", ray->target_effect);
    text("WarningVFX", ray->warning_effect);
    text("VFXScorch", ray->scorch_effect);
    const auto number = [&](const char* name, float& to) { zge::read_range(xml.get(), name, to, &to, nullptr); };
    number("BeamLength", ray->beam_length);
    number("Error", ray->error);
    number("Duration", ray->duration);
    number("SweepSpread", ray->sweep_spread);
    number("SweepDelay", ray->sweep_delay);
    number("SweepAcceleration", ray->sweep_acceleration);
    number("ProjectionSpeed", ray->projection_speed);
    // Two mistakes of the original: without them in the file, the last two get the value of another one.
    zge::read_flag(xml.get(), "FireIfLeavesCone", ray->fires_outside_cone, &ray->fires_outside_cone);
    zge::read_flag(xml.get(), "Tracking", ray->fires_outside_cone, &ray->tracks);
    zge::read_range(xml.get(), "AimConeLimit", ray->projection_speed, &ray->aim_cone, nullptr);
}
void load_weapon(Definitions* all, WeaponType* w, const char* path) {
    Document xml;
    if (!xml->load(path)) {
        w->loaded = 0;
        return;
    }
    xml->next("Weapon");
    const auto section = [&](const char* name) { return enter_section(xml.get(), "Weapon", name); };
    section("Type");
    w->kind = name_of(xml, "Type");
    if (section("Geometry")) {
        w->figure = name_of(xml, "Weapon");
        w->figure_definition = name_of(xml, "Def");
    } else if (w->kind == kMelee) w->kind = kPhantomMelee;
    GunProperties* gun = nullptr;
    RayProperties* ray = nullptr;
    if (w->kind == kRanged) w->properties = to_ptr<WeaponProperties>(gun = guest::ptr<GunProperties>(old::allocate(sizeof(GunProperties))));
    else if (w->kind == kRaycastMelee) w->properties = to_ptr<WeaponProperties>(ray = guest::ptr<RayProperties>(old::allocate(sizeof(RayProperties))));
    else if (w->kind == kMelee || w->kind == kPhantomMelee) w->properties = {old::allocate(sizeof(WeaponProperties))};
    WeaponProperties* const p = w->properties.get();
    if (section("Collision")) {
        read(xml, "Height", p->height);
        read(xml, "Radius", p->radius);
        p->offset = {};
        read(xml, "XOffset", p->offset.x);
        read(xml, "YOffset", p->offset.y);
        read(xml, "ZOffset", p->offset.z);
        p->allows_filter = 1;
        read(xml, "AllowFilter", p->allows_filter);
        if (gun) gun->hit_director = name_of(xml, "Director");
    }
    p->sounds = 0;
    if (gun) gun->projectile_sounds = 0;
    if (ray) ray->projectile_sounds = ray->scanning_sounds = 0;
    if (section("Sounds")) read_weapon_sounds(xml, w, path, gun ? &gun->projectile_sounds : ray ? &ray->projectile_sounds : nullptr, ray ? &ray->scanning_sounds : nullptr);
    if (w->kind != kPhantomMelee && w->kind != kRaycastMelee) {
        const auto names = [&](const char* part, std::initializer_list<std::pair<const char*, uint32_t*>> list) {
            const bool there = section(part);
            for (const auto& [name, to] : list) *to = there ? name_of(xml, name) : 0;
        };
        names("Flashlight", {{"Create", &p->light_effect}, {"On", &p->light_on}, {"Off", &p->light_off}});
        names("LaserScope", {{"PropDef", &p->laser}, {"Attach", &p->laser_bone}, {"Dot", &p->laser_dot}});
        names("Effect", {{"Director", &p->director}});
        names("VFX_Ambient", {{"Name", &p->ambient_effect}});
        names("VFX_Charge", {{"Name", &p->charge_effect}});
        names("VFX_Shoot", {{"Name", &p->shot_effect}});
        if (w->kind == kRanged) read_gun(xml, gun);
    }
    if (w->kind == kRaycastMelee) read_ray(xml, ray);
    if (section("Assets") && xml->into()) each(xml, [&] {
        if (!is_called(xml, "Asset")) return;
        const Value scene(xml, "Scene");
        addr asset = 0;
        if (!contains(all->assets, scene.text(), &asset)) asset = guest::to_guest(add_asset(all, scene.text()));
        w->assets.push_back({asset});
    });
    w->loaded = 1;
}

// ---- enemies
static void inherit(AIDefinition* d, const AIDefinition* from) {
    const auto copy = [&](auto... member) { ((d->*member = from->*member), ...); };
    const auto copy_text = [&](char (AIDefinition::*member)[0x20]) { fill_name(d->*member, from->*member); };
    using D = AIDefinition;
    copy(&D::voice, &D::figure, &D::height, &D::radius, &D::phantom_offset, &D::eye_height, &D::animation_set, &D::ragdoll_touches, &D::falls_as_ragdoll,
        &D::spawns_quietly, &D::body, &D::circle_time, &D::idle_time, &D::boss_camera_distance, &D::boss_camera_angle, &D::boss_camera_height, &D::minds_allies,
        &D::animation_factor, &D::turn_speed, &D::movement, &D::health_bar, &D::health_bar_of_two, &D::invulnerable, &D::collision_damage, &D::blocked_by_player,
        &D::has_ragdoll, &D::serious_factor, &D::most_hits, &D::targetable, &D::always_targetable, &D::chooses_target, &D::target_order, &D::target_choice,
        &D::middle_bone, &D::head_bone, &D::freezable, &D::radar_kind);
    for (const auto text : {&D::animation_bank, &D::behaviors, &D::attack_file, &D::reaction_file, &D::health_icon}) copy_text(text);
    d->body_shape = 0;
    for (uint32_t i = 0; i < 2; ++i) {
        d->has_factors[i] = from->has_factors[i];
        d->health_factor[i] = from->health_factor[i];
        d->regeneration_factor[i] = from->regeneration_factor[i];
        d->bonus_factor[i] = from->bonus_factor[i];
        d->armor_factor[i] = from->armor_factor[i];
    }
    const auto append = [](auto& to, const auto& list) { for (int32_t i = 0; i < list.count; ++i) to.array().push_back(list.items.get()[i]); };
    append(d->weapons, from->weapons);
    std::memcpy(d->pools, from->pools, sizeof d->pools);
    append(d->filters, from->filters);
    append(d->settings, from->settings);
    append(d->directors, from->directors);
    std::memcpy(d->sound_bones, from->sound_bones, sizeof d->sound_bones);
    d->sound_bone_count = from->sound_bone_count;
    old::sounds_are_inherited() = 1;
    if (from->sounds) {
        d->sounds = new_ai_sounds(guest::ptr<const char>(old::kInheritedAI));
        port::virtual_call<void>(guest::ptr(d->sounds), 3, from->sounds);
    }
    if (from->voices) {
        destroy_object(d->voices);
        d->voices = new_voices(guest::ptr<const char>(old::kInheritedAITasks));
        port::virtual_call<void>(guest::ptr(d->voices), 3, from->voices);
    }
    old::sounds_are_inherited() = 0;
}
static void read_factors(const Document& xml, AIDefinition* d, uint32_t which) {
    d->has_factors[which] = 1;
    d->health_factor[which] = d->armor_factor[which] = d->bonus_factor[which] = d->regeneration_factor[which] = 1;
    read(xml, "HealthMult", d->health_factor[which]);
    read(xml, "RegenMult", d->regeneration_factor[which]);
    read(xml, "BonusMult", d->bonus_factor[which]);
    read(xml, "ArmorMult", d->armor_factor[which]);
}
static void read_ai(const Document& xml, AIDefinition* d) {
    if (const Value kind(xml, "Type"); kind) {
        const uint32_t name = kind.hash();
        d->body = name == name_hash(0, "BOSS") ? AIDefinition::Boss : name == name_hash(0, "Lieut") ? AIDefinition::Lieutenant : AIDefinition::Grunt;
    }
    read_text(xml, "BehTree", d->behaviors);
    read_text(xml, "Attack", d->attack_file);
    read_text(xml, "React", d->reaction_file);
    read(xml, "CircleDuration", d->circle_time);
    read(xml, "IdleDuration", d->idle_time);
    read(xml, "HitReactionsAllowed", d->hits_to_counter);
    read_flag_or_off(xml, "UseBossCam", d->boss_camera);
    read(xml, "BossCamMinDist", d->boss_camera_distance);
    read(xml, "BossCamExtraFOV", d->boss_camera_angle);
    read(xml, "BossCamYOffset", d->boss_camera_height);
    read(xml, "BossCamMaxTargetOffset", d->boss_camera_offset);
    read_flag(xml, "CheckSafeToShoot", d->minds_allies);
}
static void read_health(const Document& xml, AIDefinition* d) {
    read_flag(xml, "Invulnerable", d->invulnerable);
    read(xml, "CollisionDamage", d->collision_damage);
    read(xml, "IncidentalToSeriousMult", d->serious_factor);
    read_flag(xml, "RagdollDeath", d->has_ragdoll);
    if (const Value bar(xml, "HealthBarID"); bar) {
        port::Temporary<int32_t> number;
        bar.scan(&*number);
        d->health_bar = int8_t(*number);
    }
    read(xml, "MaxHitBeforeNotReact", d->most_hits);
    read(xml, "VulnerableDmgMult", d->vulnerable_factor);
    read_flag(xml, "PotentialHealthEnabled", d->health_bar_of_two);
    read_text(xml, "HealthBarIcon", d->health_icon);
}
static void read_targeting(const Document& xml, AIDefinition* d) {
    read_flag(xml, "IsTargetable", d->targetable);
    read_flag(xml, "AlwaysTargetable", d->always_targetable);
    if (d->always_targetable) d->targetable = 1;
    if (const Value kind(xml, "Type"); kind) {
        if (kind.hash() == name_hash(0, "PLAYER")) d->chooses_target = 0;
        else if (kind.hash() == name_hash(0, "TargetList")) d->chooses_target = 1;
    }
    if (const Value name(xml, "Fitness"); name) d->target_order = target_order(name.hash());
    if (const Value name(xml, "Compare"); name) d->target_choice = target_choice(name.hash());
    read_name(xml, "Head", d->head_bone);
    read_name(xml, "CenterOfMass", d->middle_bone);
    read(xml, "Freezable", d->freezable);
    read(xml, "UseTargetTracking", d->looks_around);
    if (const Value blip(xml, "RadarBlipType"); blip) switch (blip.hash()) {
    case name_hash(0, "FriendBlip"): d->radar_kind = 5; break;
    case 0xa2d3ac0: d->radar_kind = 1; break;
    case name_hash(0, "ScenePointBlip"): d->radar_kind = 3; break;
    case 0xda34080: d->radar_kind = 0; break;
    case 0xede7eb0: d->radar_kind = 4; break;
    }
}
static void read_weapons(const Document& xml, Definitions* all, AIDefinition* d) {
    if (const Value inherits(xml, "Inherit"); inherits && !inherits.flag()) d->weapons.count = 0;
    if (xml->into()) each(xml, [&] {
        if (!is_called(xml, "Weapon")) return;
        WeaponType* const type = weapon_named(all, Value(xml, "Name").text());
        if (!type || !type->loaded) return;
        old::prepare_projectile(type);
        port::Temporary<WeaponOfDefinition> weapon;
        weapon->weapon = guest::to_guest(type);
        weapon->attached_to = name_of(xml, "Attach");
        weapon->name = name_of(xml, "AttackTag");
        if (const Value factor(xml, "DamageCoeff"); factor) factor.scan(&weapon->damage_factor);
        else weapon->damage_factor = 1;
        weapon->kind = type->kind;
        d->weapons.array().push_back(*weapon);
    });
}
static void read_sounds(const Document& xml, AIDefinition* d, const char* kind, const char* path) {
    if (!d->sounds) d->sounds = new_ai_sounds(kind);
    if (!d->voices) d->voices = new_voices(kind);
    {
        const OpenScope bones(name_hash(0, "BoneEnable"), old::kSoundBonesScopeTable, d, false);
        const OpenScope sounds(name_hash(0, "AISounds"), old::kSoundScopeTable, guest::ptr(d->sounds));
        const OpenScope voices(name_hash(0, "AITasks"), old::kSoundScopeTable, guest::ptr(d->voices));
        old::sounds_are_inherited() = 1;
        read_scopes(xml, path);
        old::sounds_are_inherited() = 0;
    }
    if (old::no_voices(d->voices)) {
        destroy_object(d->voices);
        d->voices = 0;
    }
}
static void read_hit_effects(const Document& xml, AIDefinition* d) { // needs all six
    constexpr const char *kEffects[] = {"LightVFX", "MediumVFX", "HeavyVFX"}, *kDamage[] = {"MinLightDamage", "MinMediumDamage", "MinHeavyDamage"};
    for (uint32_t i = 0; i < 3; ++i) {
        const Value name(xml, kEffects[i]);
        if (!name) return;
        d->hit_effect[i] = name.hash();
    }
    for (uint32_t i = 0; i < 3; ++i) {
        const Value least(xml, kDamage[i]);
        if (!least) return;
        least.scan(&d->hit_damage[i]);
    }
    d->has_hit_effects = 1;
}
static void read_setting(const Document& xml, port::Temporary<Setting>& s) { // keeps the value of the one before for an unknown type
    zge::read_name(xml.get(), "Name", 0, &s->name, nullptr);
    zge::read_name(xml.get(), "Type", 0, &s->type, nullptr);
    switch (s->type) {
    case name_hash(0, "FLOAT"): zge::read_range(xml.get(), "Value", 0, &s->number, nullptr); break;
    case name_hash(0, "StringHash"): zge::read_name(xml.get(), "Value", 0, reinterpret_cast<uint32_t*>(&s->integer), nullptr); break;
    case name_hash(0, "Integer"): zge::read_number(xml.get(), "Value", 0, &s->integer); break;
    }
}
void load_definition(Definitions* all, AIDefinition* d, const char* path) {
    Document xml;
    if (!xml->load(path)) {
        d->loaded = 0;
        return;
    }
    xml->next("NPCDef");
    d->scene = d->name;
    read_name(xml, "Scene", d->scene);
    AIDefinition* parent = nullptr;
    if (const Value name(xml, "Inherit"); name) {
        parent = definition_named(all, name.text(), 1);
        if (parent->loaded) inherit(d, parent);
        else {
            parent = nullptr;
            d->attack_file[0] = 0;
        }
    }
    d->parent = to_ptr(parent);
    const auto section = [&](const char* name) { return enter_section(xml.get(), "NPCDef", name); };
    const auto enter = [&](const char* name) { return section(name) && xml->into(); };
    section("Class");
    const Value kind(xml, "Class");
    if (kind) d->voice = kind.hash();
    if (section("Geometry")) {
        read_name(xml, "Geom", d->figure);
        read(xml, "PhantomHeight", d->height);
        read(xml, "PhantomRadius", d->radius);
        read(xml, "PhantomOffset", d->phantom_offset);
        read(xml, "PhantomXRot", d->body_angles[0]);
        read(xml, "PhantomZRot", d->body_angles[1]);
        read_flag(xml, "EnableKeyFrameRagDoll", d->collides_by_bones);
        read_flag_or_off(xml, "IgnoreCollidedWithOtherAI", d->blocked_by_player);
        read(xml, "LOSOffset", d->eye_height);
    }
    if (section("Animations")) {
        read_text(xml, "Bank", d->animation_bank);
        read_name(xml, "Prefix", d->animation_set);
        read_flag(xml, "RagdollContact", d->ragdoll_touches);
        read_flag(xml, "RagdollHit", d->falls_as_ragdoll);
        read_flag(xml, "NoSpawnAction", d->spawns_quietly);
    }
    if (section("AI")) read_ai(xml, d);
    if (section("Movement")) {
        read(xml, "AnimMult", d->animation_factor);
        read(xml, "MaxRotSpeed", d->turn_speed);
        if (const Value special(xml, "SpecialMove"); special) switch (special.hash()) {
        case name_hash(0, "Spline"): d->movement = AIDefinition::FollowsSpline; break;
        case name_hash(0, "WaypointFlight"): d->movement = AIDefinition::FliesToWaypoints; break;
        case name_hash(0, "SplineVReg"): d->movement = AIDefinition::FollowsSplineVReg; break;
        case name_hash(0, "FixedHover"): d->movement = AIDefinition::Hovers; break;
        }
    }
    if (section("DiffHard")) read_factors(xml, d, 1);
    if (section("DiffEasy")) read_factors(xml, d, 0);
    if (enter("HealthPools")) each(xml, [&] {
        if (!is_called(xml, "Pool")) return;
        port::Temporary<int32_t> index;
        zge::read_number(xml.get(), "Index", -1, &*index);
        old::read_health_pool(xml.get(), d->pools[*index]);
    });
    if (section("Health")) read_health(xml, d);
    if (section("Targeting")) read_targeting(xml, d);
    if (section("Weapons")) read_weapons(xml, all, d);
    if (section("Sounds")) read_sounds(xml, d, kind.text(), path);
    if (enter("DamageFilters")) each(xml, [&] {
        if (is_called(xml, "ClearFilters")) d->filters.count = 0;
        else if (is_called(xml, "Filter")) {
            port::Temporary<DamageFilter> filter;
            if (old::read_damage_filter(xml.get(), &*filter)) d->filters.array().push_back(*filter);
        }
    });
    if (enter("Directors")) each(xml, [&] {
        if (!is_called(xml, "Director")) return;
        port::Temporary<Director> director;
        zge::read_name(xml.get(), "Key", 0, &director->key, nullptr);
        zge::read_name(xml.get(), "Name", 0, &director->name, nullptr);
        zge::read_name(xml.get(), "SlaveTo", 0, &director->slave_to, nullptr);
        zge::read_number(xml.get(), "MemberOf", 0, &director->member_of);
        d->directors.array().push_back(*director);
    });
    d->has_hit_effects = 0;
    if (section("HitFX")) read_hit_effects(xml, d);
    d->death_record = name_hash(0, "DEATH");
    if (section("DeathFXRecord")) read_name(xml, "Name", d->death_record);
    d->freezes_at_origin = 1;
    if (section("FreezeDamage")) read_flag(xml, "PlayAtOrigin", d->freezes_at_origin);
    d->ambient_effect = 0;
    if (section("AmbientVFX")) read_name(xml, "vfxname", d->ambient_effect);
    if (enter("ExtendedData")) {
        port::Temporary<Setting> setting;
        each(xml, [&] {
            if (!is_called(xml, "Data")) return;
            read_setting(xml, setting);
            d->settings.array().push_back(*setting);
        });
    }
    d->loaded = 1;
}
} // namespace xmn::world
