#include "world/sound_sets.h"
#include "world/mobile.h"
#include "world/xml.h"
#include <cstring>

namespace xmn::world {
using zge::name_hash;
namespace {
namespace old = original;
struct Text { char text[0x100]; };
constexpr const char* kRoot = "MobileDef";
using Field = std::pair<const char*, float*>;
void read_numbers(const Document& xml, std::initializer_list<Field> fields) { for (const auto& [name, to] : fields) zge::read_range(xml, name, *to, to, nullptr); }
uint32_t name_in(const Document& xml, const char* attribute) {
    uint32_t name = 0;
    zge::read_name(xml, attribute, 0, &name, nullptr);
    return name;
}
bool is_called(const Document& xml, const char* name) { return name_hash(0, name) == xml->hashed_name(); }
template <class F> void each_in(const Document& xml, const char* section, F f) {
    if (!enter_section(xml, kRoot, section) || !xml->into()) return;
    do f(); while (xml->next(nullptr));
}
void inherit(MobileDefinition* d, const MobileDefinition* from) {
    const auto copy = [&]<class T>(T MobileDefinition::* field) { std::memcpy(&(d->*field), &(from->*field), sizeof(T)); };
    const auto copy_all = [&](auto... fields) { (copy(fields), ...); };
    using D = MobileDefinition;                            // not `respawns`
    copy_all(&D::on_radar, &D::targetable, &D::freezes, &D::points, &D::directors, &D::director_count, &D::pools, &D::filters, &D::filter_count, &D::behavior,
        &D::radius, &D::mass, &D::geometry, &D::full_size_distance, &D::navigator, &D::explosion, &D::proximity, &D::cloud);
    port::virtual_call<void>(&d->sounds, 3, &from->sounds);
    copy_all(&D::data, &D::datum_count);
}
int32_t way_to_freeze(uint32_t mode) {
    switch (mode) {
    case name_hash(0, "HealthHigh"): return 1;
    case name_hash(0, "HealthLow"): return 2;
    case name_hash(0, "Status"): return 3;
    default: return 0;
    }
}
uint32_t flight_model(uint32_t name) {
    using Navigator = MobileDefinition::Navigator;
    switch (name) {
    case name_hash(0, "Missile"): return Navigator::Chases;
    case name_hash(0, "Spline"): return Navigator::FollowsPath;
    case 0xa0eeff5: return Navigator::Drifts;
    default: return 0;
    }
}
void read_navigator(const Document& xml, MobileDefinition::Navigator& n) {
    n.model = flight_model(name_in(xml, "FlightModel"));
    read_numbers(xml, {{"CruiseSpeed", &n.cruise_speed}, {"ChaseSpeed", &n.chase_speed}, {"ChargeSpeed", &n.charge_speed}, {"Acceleration", &n.acceleration},
        {"AvoidYaw", &n.avoid_yaw}, {"AvoidPitch", &n.avoid_pitch}, {"LookAheadTime", &n.look_ahead_time}, {"LookAheadMinDist", &n.look_ahead_least},
        {"LookAheadMaxDist", &n.look_ahead_most}, {"MaxSpeedToNavPoint", &n.most_speed_to_point}, {"MaxYawDelta", &n.most_yaw}, {"MaxPitchDelta", &n.most_pitch},
        {"MaxRotation", &n.most_rotation}, {"VisionAngle", &n.vision_angle}});
}
void read_attacks(const Document& xml, MobileDefinition* d) {
    const auto type = [&] { return old::read_damage_type(xml.get(), old::type_attribute()); };
    if (enter_section(xml, kRoot, "ProximityAttack")) {
        auto& p = d->proximity;
        read_numbers(xml, {{"Radius", &p.radius}, {"Damage", &p.damage}, {"Impulse", &p.impulse}, {"Acceleration", &p.acceleration}});
        p.type = type();
        p.hurts = !near_zero(p.damage);
    }
    if (enter_section(xml, kRoot, "ToxicCloud")) {
        auto& c = d->cloud;
        read_numbers(xml, {{"MinSpacing", &c.least_spacing}, {"MinRange", &c.least_range}, {"MaxRange", &c.most_range}, {"FollowedTime", &c.followed_time}, {"AttackTime", &c.attack_time}});
        c.type = type();
    }
    if (enter_section(xml, kRoot, "Explosion")) {
        auto& e = d->explosion;
        zge::read_flag(xml, "OnCollision", e.on_collision, &e.on_collision);
        zge::read_flag(xml, "OnDeath", e.on_death, &e.on_death);
        read_numbers(xml, {{"Damage", &e.damage}, {"Radius", &e.radius}, {"Impulse", &e.impulse}, {"MinRange", &e.least_range}, {"MaxRange", &e.most_range}});
        e.type = type();
        read_numbers(xml, {{"RigidBodyAcceleration", &e.body_acceleration}});
        e.hurts = !near_zero(e.damage);
    }
}
void read_datum(const Document& xml, MobileDefinition* d) {
    if (!is_called(xml, "Data")) return;
    const uint32_t name = name_in(xml, "Name");
    uint32_t at = d->datum_count;
    for (uint32_t i = 0; i < d->datum_count; ++i) if (d->data[i].name == name) at = i;
    auto& datum = d->data[at];
    datum.name = name;
    zge::read_name(xml, "Type", 0, &datum.type, nullptr);
    port::Temporary<float> number;                         // the C library of the game writes there
    port::Temporary<int32_t> whole;
    switch (datum.type) {
    case name_hash(0, "Float"): zge::read_range(xml, "Value", 0, &*number, nullptr), datum.value = std::bit_cast<uint32_t>(*number); break;
    case name_hash(0, "StringHash"): zge::read_name(xml, "Value", 0, &datum.value, nullptr); break;
    case name_hash(0, "Integer"): zge::read_number(xml, "Value", 0, &*whole), datum.value = uint32_t(*whole); break;
    default: break;
    }
    ++d->datum_count;                                      // also when it took the place of an inherited one
}
}

int enter_mobile_section(void*, zge::XmlDocument* xml, const char* root, const char* section) { return enter_section(xml, root, section); }
MobileDefinition* MobileDefinition::construct(MobileDefinition* d) {
    // The original leaves the filters, the data and `effects` as the memory was.
    d->is_loaded = 0;
    d->text[0] = 0;
    d->parent = {};
    d->on_radar = d->targetable = d->respawns = d->freezes = 0;
    d->points = 0;
    std::memset(d->directors, 0, sizeof d->directors);
    d->director_count = d->filter_count = 0;
    std::memset(d->pools, 0, sizeof d->pools);
    d->behavior = d->geometry = 0;
    d->radius = d->mass = d->full_size_distance = 0;
    d->navigator = {};
    d->explosion = {};
    d->proximity = {};
    d->cloud = {};
    d->sounds = old::kNoMobileSoundsTable;
    MobileSoundSet::construct(reinterpret_cast<MobileSoundSet*>(&d->sound_parts), old::kMobileDefinitionName, old::kMobileSoundsName);
    d->sounds = old::kMobileSoundsTable;
    guest::ref<addr>(d->sound(0x864)) = old::kMobileOwnSoundsTable;
    guest::ref<addr>(d->sound(0x890)) = old::kMobileDeathSoundsTable;
    d->datum_count = 0;
    return d;
}
void MobileDefinition::set_director(MobileDefinition* d, uint32_t key, uint32_t name) {
    int32_t i = 0;
    while (i < d->director_count && d->directors[i].key != key) ++i;
    d->directors[i] = {key, name};
    if (i == d->director_count) ++d->director_count;
}
MobileDefinitions* mobile_definitions() {
    Ptr<MobileDefinitions>& all = old::all_mobile_definitions();
    if (!all) {
        const auto made = guest::ptr<MobileDefinitions>(old::allocate(sizeof(MobileDefinitions)));
        made->map = old::construct_map(old::allocate_physics_block(0xc, 0x19));
        all = to_ptr(made);
    }
    return all.get();
}
MobileDefinition* mobile_definition(MobileDefinitions* all, const char* name) {
    port::Temporary<Text> path, key;
    std::snprintf(path->text, sizeof path->text, "Assets/Mobiles/%s.xml", name);
    std::strcpy(key->text, name);
    old::lower_case(key->text);
    const addr at = old::find_key(all->map, key->text);
    port::Temporary<uint8_t> valid;
    old::is_valid_key(all->map, &*valid, at);
    if (*valid) return guest::ptr<MobileDefinition>(old::value_of_key(all->map, at));
    MobileDefinition* const d = add_mobile_definition(all, key->text);
    load_mobile_definition(all, d, path->text);
    return d;
}
MobileDefinition* add_mobile_definition(MobileDefinitions* all, const char* name) {
    MobileDefinition* const d = MobileDefinition::construct(guest::ptr<MobileDefinition>(old::allocate(sizeof(MobileDefinition))));
    std::strncpy(d->text, name, sizeof d->text);
    d->text[sizeof d->text - 1] = 0;
    d->name = name_hash(0, d->text);
    old::insert_key(all->map, d->text, guest::to_guest(d));
    return d;
}
void load_mobile_definition(MobileDefinitions* all, MobileDefinition* d, const char* path) {
    const Document xml;
    if (!xml->load(path)) {
        d->is_loaded = 0;
        return;
    }
    d->path_name = name_hash(0, d->text);
    xml->next(kRoot);
    const Value parent(xml, "Inherit");
    MobileDefinition* base = parent ? mobile_definition(all, parent.text()) : nullptr;
    if (base && !base->is_loaded) base = nullptr;
    if (base) inherit(d, base);
    d->parent = to_ptr(base);
    if (enter_section(xml, kRoot, "Flags")) {
        zge::read_flag(xml, "OnRadar", d->on_radar, &d->on_radar);
        zge::read_flag(xml, "IsTargetable", d->targetable, &d->targetable);
        zge::read_flag(xml, "RespawnOnCharDeath", d->respawns, &d->respawns);
    }
    if (enter_section(xml, kRoot, "Freezable")) d->freezes = way_to_freeze(name_in(xml, "Mode"));
    each_in(xml, "Directors", [&] {
        if (!is_called(xml, "Director")) return;
        const uint32_t key = name_in(xml, "Key");
        MobileDefinition::set_director(d, key, name_in(xml, "Name"));
    });
    if (enter_section(xml, kRoot, "Scoring")) read_numbers(xml, {{"Points", &d->points}});
    if (enter_section(xml, kRoot, "Geometry")) {
        read_numbers(xml, {{"Radius", &d->radius}, {"Mass", &d->mass}});
        zge::read_name(xml, "Name", d->geometry, &d->geometry, nullptr);
        read_numbers(xml, {{"MinScaleRange", &d->full_size_distance}});
    }
    enter_section(xml, kRoot, "Behavior");
    zge::read_name(xml, "Type", d->behavior, &d->behavior, nullptr);
    each_in(xml, "DamageFilters", [&] {
        if (is_called(xml, "ClearFilters")) d->filter_count = 0;
        else if (is_called(xml, "Filter")) {
            read_damage_filter(xml, &d->filters[d->filter_count]);
            ++d->filter_count;
        }
    });
    each_in(xml, "HealthPools", [&] {
        if (!is_called(xml, "Pool")) return;
        port::Temporary<int32_t> index;
        zge::read_number(xml, "Index", -1, &*index);
        read_health_pool(xml, &d->pools[*index]);
    });
    if (enter_section(xml, kRoot, "Navigator")) read_navigator(xml, d->navigator);
    read_attacks(xml, d);
    each_in(xml, "ExtendedData", [&] { read_datum(xml, d); });
    if (enter_section(xml, kRoot, "Sounds")) {
        const OpenScope sounds(name_hash(0, "MobileSounds"), old::kSoundScopeTable, &d->sounds);
        read_scopes(xml, path);
    }
    d->is_loaded = 1;
}
void forget_mobile_definitions(MobileDefinitions* all) {
    const auto count = [&] { return guest::ref<int32_t>(all->map + 4); };
    while (count()) {
        const addr at = old::first_key(all->map);
        if (MobileDefinition* const d = guest::ptr<MobileDefinition>(old::value_of_key(all->map, at))) {
            MobileSoundSet::destruct(reinterpret_cast<MobileSoundSet*>(&d->sound_parts));
            d->sounds = old::kNoMobileSoundsTable;
            zge::operator_delete(d);
        }
        old::remove_key(all->map, at);
    }
    if (!all->map) return;
    old::destruct_map(all->map);
    old::release_physics_block(all->map, 0xc, 0x19);
}
void delete_mobile_definitions() {
    Ptr<MobileDefinitions>& all = old::all_mobile_definitions();
    if (all) {
        forget_mobile_definitions(all.get());
        zge::operator_delete(all.get());
    }
    all = {};
}
} // namespace xmn::world
