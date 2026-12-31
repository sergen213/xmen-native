// Reads the trees of behaviours (assets/BTrees/*.xml).
#include "world/behavior_tree.h"
#include "zge/string.h"
#include "zge/text.h"
#include "core/c_library.h"

namespace xmn::world {
using zge::name_hash;
namespace {
// A text on the guest's stack, for original functions that take one.
class GuestText {
    struct Room { char text[40]; };
    port::Temporary<Room> room_;
public:
    explicit GuestText(const char* s) { std::strncpy(room_->text, s, sizeof room_->text - 1); }
    operator const char*() const { return room_->text; }
};
class Attribute {
    port::Temporary<zge::String> text_;
public:
    Attribute(void* xml, const char* name) { original::read_attribute(xml, &*text_, GuestText(name)); }
    ~Attribute() { text_->destroy(); }
    Attribute(const Attribute&) = delete;
    explicit operator bool() const { return text_->length >= 1; }
    const char* text() const { return text_->text.get(); }
    uint32_t hash() const { return name_hash(0, text()); }
    // Like sscanf: `to` keeps its value when there is no number.
    template <class T> void read(T& to) const {
        static_assert(sizeof(T) == 4);
        c_library::scan(text(), std::is_floating_point_v<T> ? "%f" : std::is_signed_v<T> ? "%d" : "%u", &to);
    }
};
template <class T> void read(void* xml, const char* name, T& to) { if (const Attribute a(xml, name); a) a.read(to); }
template <class T> void read(void* xml, const char* name, T& to, std::type_identity_t<T> otherwise) {
    if (const Attribute a(xml, name); a) a.read(to);
    else to = otherwise;
}
void read_name(void* xml, const char* name, uint32_t& to) { if (const Attribute a(xml, name); a) to = a.hash(); }
void read_name(void* xml, const char* name, uint32_t& to, uint32_t otherwise) {
    const Attribute a(xml, name);
    to = a ? a.hash() : otherwise;
}
void read_flag(void* xml, const char* name, uint32_t& to, uint32_t otherwise) {
    int32_t number = 0;
    const Attribute a(xml, name);
    if (a) a.read(number);
    to = a ? number != 0 : otherwise;
}
void read_time(void* xml, const char* name, float& to) {
    if (const Attribute a(xml, name); a) a.read(to);
    else read(xml, "ActiveTime", to, 0);
}
void read_percent(void* xml, const char* name, float& to) {
    const Attribute a(xml, name);
    if (a) a.read(to), to = to * x87(0.00999999978f);
    else to = -1;
}
void read_mask(void* xml, const char* name, uint32_t& mask) { if (const Attribute a(xml, name); a) mask |= mask_of_key(a.hash()); }
bool is_element(void* xml, const char* name) { return original::element_name(xml) == name_hash(0, name); }
uint32_t shoot_mode(uint32_t name) {
    switch (name) {
    case name_hash(0, "SingleFire"): return 1;
    case 0xa93aa05: return 2;
    case name_hash(0, "TaggedAnim"): return 3;
    default: return 0;                                     // burstFire
    }
}
uint32_t stance(uint32_t name) {
    switch (name) {
    case name_hash(0, "Kneeling"): return 1;
    case name_hash(0, "Prone"): return 2;
    default: return 0;
    }
}
}
BehaviorNode* add_node(RunningBehaviors* all, const char* name) {
    BehaviorNode* const n = static_cast<BehaviorNode*>(zge::take(original::node_memory().get()));
    std::memset(static_cast<void*>(n), 0, sizeof *n);
    std::strncpy(n->text, name, 0x3f);
    n->index = all->count;
    all->nodes[all->count++] = to_ptr(n);
    n->name = name_hash(0, name);
    BehaviorSettings& s = n->settings;
    s.interruptible = 1;
    s.routing_key = s.link_key = -1;
    n->children = {guest::to_guest(zge::create_array(0x20))};
    return n;
}
// Attributes that are not there are those of the parent, or the usual ones: both happens.
BehaviorNode* read_node(RunningBehaviors* all, void* xml, BehaviorNode* parent, const char* tree) {
    BehaviorNode* const n = [&] { const Attribute name(xml, "Name"); return add_node(all, name.text()); }();
    n->parent = parent->index;
    BehaviorSettings& s = n->settings;
    s = parent->settings;
    s.impulse = is_element(xml, "Impulse");
    s.container = is_element(xml, "ContainerBehavior");
    read_name(xml, "Type", s.scheme, name_hash(0, "ListScheme"));
    read(xml, "MaxRange", s.max_range);
    read(xml, "MinRange", s.min_range);
    read(xml, "InitRange", s.init_range);
    read(xml, "MinVertRange", s.min_vert_range);
    s.dist_adjust_pct = 0;
    read(xml, "DistAdjustPct", s.dist_adjust_pct);
    read(xml, "MaxVertRange", s.max_vert_range);
    read(xml, "MaxAngleOff", s.max_angle_off);
    read(xml, "DelayTime", s.delay_time, 0);
    read_time(xml, "MaxActiveTime", s.max_active_time);
    read_time(xml, "MinActiveTime", s.min_active_time);
    {
        const Attribute most(xml, "RandomActiveTimeMax"), least(xml, "RandomActiveTimeMin");
        s.has_random_active_time = most && least;
        s.random_active_time_min = s.random_active_time_max = 0;
        if (s.has_random_active_time) most.read(s.random_active_time_max), least.read(s.random_active_time_min);
    }
    read_name(xml, "State", s.state, 0);
    read(xml, "Velocity", s.velocity);
    read(xml, "Velocity2", s.velocity_2);
    read(xml, "InitVelocity", s.init_velocity);
    read(xml, "Leash", s.leash);
    read(xml, "MaxNumAllowed", s.max_num_allowed);
    read(xml, "Repeat", s.repeat, 0);
    s.probability = 100;
    read(xml, "Probability", s.probability);
    s.probability = s.probability * x87(0.00999999978f);
    if (s.probability > 1) s.probability = 1;
    {
        const Attribute attack(xml, "AttackData");
        s.has_attack_data = bool(attack);
        if (attack) s.attack_data = attack.hash();
    }
    {
        const Attribute animation(xml, "Animation");
        s.has_animation = bool(animation);
        if (animation) s.animation = animation.hash();
    }
    read_flag(xml, "Interruptible", s.interruptible, 1);
    read_flag(xml, "Lockout", s.lockout, 0);
    read_flag(xml, "FaceTarget", s.face_target, 1);
    read_flag(xml, "PlayOnce", s.play_once, 0);
    read(xml, "CheckTeam", s.check_team, 0);
    read_mask(xml, "MaskKey", s.mask);
    read_mask(xml, "MaskKey2", s.mask);
    { const Attribute mode(xml, "ShootMode"); s.shoot_mode = mode ? shoot_mode(mode.hash()) : 0; }
    { const Attribute a(xml, "Stance"); s.stance = a ? stance(a.hash()) : 0; }
    read(xml, "AnimBlendValue", s.anim_blend_value, 0.1f);
    read_percent(xml, "LowHealthFraction", s.low_health_fraction);
    read_percent(xml, "LowAmmoFraction", s.low_ammo_fraction);
    { const Attribute a(xml, "IgnoreFleeHealthCheck"); s.ignore_flee_health_check = a && std::strcmp(zge::to_upper_case(const_cast<char*>(a.text())), "TRUE") == 0; }
    read(xml, "FleeMaxDistance", s.flee_max_distance, -1);
    read_flag(xml, "ForceActive", s.force_active, 0);
    read_name(xml, "RoutingKey", reinterpret_cast<uint32_t&>(s.routing_key));
    read_name(xml, "LinkKey", reinterpret_cast<uint32_t&>(s.link_key));
    read_name(xml, "BlockKey", s.block_key);
    read_name(xml, "ChatterKey", s.chatter_key, ~0u);
    read_name(xml, "MyKey", s.my_key, ~0u);
    if (original::enter_element(xml)) {
        do n->children->append(read_node(all, xml, n, tree));
        while (original::next_element(xml, nullptr));
        original::leave_element(xml);
    }
    read_name(xml, "ExData", s.ex_data, 0);
    read(xml, "PlayDirectorSet", s.play_director_set, 0);
    read(xml, "StopDirectorSet", s.stop_director_set, 0);
    return n;
}
// The "Blackboard" element: a delay for each kind of action. No file of the game has one. The walk stays inside the element.
ActionTimes* read_times(void* xml, const char*) {
    if (!original::enter_element(xml)) return nullptr;
    ActionTimes* const times = guest::ptr<ActionTimes>(original::allocate(sizeof(ActionTimes)));
    if (times) construct_times(times);
    do {
        uint32_t kind = 5;                                 // any other element; the original writes its delay behind the object
        switch (original::element_name(xml)) {
        case name_hash(0, "BlockTag"): kind = 0; break;
        case name_hash(0, "EvadeTag"): kind = 1; break;
        case name_hash(0, "RangedAttackTag"): kind = 2; break;
        case name_hash(0, "MeleeAttackTag"): kind = 3; break;
        default: break;
        }
        const Attribute delay(xml, "DelayTime");
        if (kind == 5) continue;
        if (!delay) times->kinds[kind].left = 0;
        else delay.read(times->kinds[kind].left);
    } while (original::next_element(xml, nullptr));
    return times;
}
void read_nodes(RunningBehaviors* all, const char* name) {
    struct Document { uint32_t words[0xd0 / 4]; };
    Local<Document> xml;
    original::construct_xml(&*xml);
    original::load_xml(&*xml, name);
    original::next_element(&*xml, GuestText("BehaviorTree"));
    if (original::enter_element(&*xml)) {
        BehaviorNode* const root = add_node(all, "Root");
        all->root = to_ptr(root);
        do {
            if (is_element(&*xml, "Blackboard")) all->times = to_ptr(read_times(&*xml, name));
            else root->children->append(read_node(all, &*xml, root, name));
        } while (original::next_element(&*xml, nullptr));
    }
    original::destruct_xml(&*xml);
}
RunningBehaviors* construct_nodes(RunningBehaviors* all, const char* name) {
    all->count = 0;
    for (auto& n : all->nodes) n = {};
    ++original::read_trees();
    all->root = {};
    all->times = {};
    read_nodes(all, name);
    all->name = name_hash(0, name);
    all->cleared_2c8 = 0;
    all->users = 0;
    return all;
}
void destruct_nodes(RunningBehaviors* all) {
    if (all->times) zge::operator_delete(all->times.get());
    for (int32_t i = 0; i < all->count; ++i) {
        BehaviorNode* const n = all->at(i);
        if (!n) continue;
        zge::destroy(n->children->array());
        zge::give_back(original::node_memory().get(), n);
    }
    --original::read_trees();
}

// ---- the trees that were read
struct BehaviorLibrary : zge::Tree {};
struct LibraryEntry : zge::TreeNode { char text[0x40]; Ptr<RunningBehaviors> nodes; };
static_assert(sizeof(LibraryEntry) == 0x58);
BehaviorLibrary* behavior_library() {
    Ptr<BehaviorLibrary>& library = original::behavior_library();
    if (library) return library.get();
    BehaviorLibrary* const l = guest::ptr<BehaviorLibrary>(original::allocate(0xc));
    for (const auto& [memory, size] : {std::pair{&original::library_memory(), 0x58u}, {&original::node_memory(), 0x130u}, {&original::pair_memory(), 8u}})
        if (!*memory) *memory = to_ptr(zge::create_pool(size, 0x20, 0, 0, 0));
    zge::create(l, original::kCompareNumbers, 0);
    library = to_ptr(l);
    return l;
}
static LibraryEntry* add_tree(BehaviorLibrary* library, const char* name) {
    LibraryEntry* const e = static_cast<LibraryEntry*>(zge::take(original::library_memory().get()));
    std::memset(static_cast<void*>(e), 0, sizeof *e);
    std::strncpy(e->text, name, sizeof e->text - 1);
    e->key = name_hash(0, name);
    e->nodes = to_ptr(construct_nodes(guest::ptr<RunningBehaviors>(original::allocate(sizeof(RunningBehaviors))), name));
    ++e->nodes->users;
    zge::insert(library, e);
    return e;
}
RunningBehaviors* behaviors_named(BehaviorLibrary* library, const char* name) {
    LibraryEntry* e = zge::find<LibraryEntry>(*library, name_hash(0, name));
    if (!e) e = add_tree(library, name);
    ++e->nodes->users;
    return e->nodes.get();
}
int destroy_tree(LibraryEntry* e, void*) {
    if (!e) return 1;
    RunningBehaviors* const nodes = e->nodes.get();
    --nodes->users;
    destruct_nodes(nodes);
    zge::operator_delete(nodes);
    e->nodes = {};
    zge::give_back(original::library_memory().get(), e);
    return 1;
}
void forget_behaviors(BehaviorLibrary* library, uint32_t name) {
    const LibraryEntry* const e = zge::find<LibraryEntry>(*library, name);
    if (!e || !e->nodes) return;
    if (int32_t(--e->nodes->users) >= 1) return;
    port::Temporary<uint32_t> key;
    *key = name;
    destroy_tree(static_cast<LibraryEntry*>(zge::extract(library, &*key)));
}
void destroy_library_memory(BehaviorLibrary*) {
    for (Ptr<zge::Pool>* memory : {&original::library_memory(), &original::node_memory(), &original::pair_memory()})
        if (*memory) {
            zge::destroy(memory->get());
            *memory = {};
        }
}
void destroy_behavior_library() {
    if (BehaviorLibrary* const library = original::behavior_library().get()) {
        zge::clear(library, {original::kDestroyTree}, nullptr);
        destroy_library_memory(library);
        zge::operator_delete(library);
    }
    original::behavior_library() = {};
}
} // namespace xmn::world
