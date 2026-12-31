#pragma once
// Directors: small scripts that move objects, effects and animations of the scene over time. Files "AnimScripts" define them, a library for
// each file; the game starts instances of them.
#include "zge/containers.h"
#include "zge/effect_order.h"
#include "zge/math.h"
#include "zge/xml.h"

namespace xmn::zge {
struct Director;
struct SceneObject;
struct Script;
struct DirectorAction {                                 // one step of a script
    enum Slot : uint32_t { Destroy = 0, Run = 1, Undo = 2 };
    addr table;
    TreeNode node;                                      // key: the time, or the number of an event
    float time;
    uint32_t event;                                     // not 0: runs behind the end
};
static_assert(sizeof(DirectorAction) == 0x20);

struct ScriptObject {                                   // something that the actions of a script deal with
    enum Kind : uint32_t { Found = 0, Named = 1, Spawned = 2, Effect = 3, Call = 4, World = 5, KindMask = 15 };
    enum Flag : uint32_t { Attached = 0x10, Persistent = 0x20, OwnTurn = 0x40, Watched = 0x80, Mirrored = 0x100, Copied = 0x200 };
    addr table;
    uint32_t unknown_04[3];
    TreeNode node;                                      // +10; key: hash of the name
    uint32_t flags;
    uint32_t library;                                   // of the kind Call; 0: the same
    uint32_t index;                                     // in the lists of an instance
    uint16_t unknown_30, unknown_32;
    uint32_t unknown_34[3];
    Vector place, place_spread;                         // within the object `relative`
    Quaternion turn;
    Vector angle_spread;                                // degrees
    Ptr<char> entity;                                   // name of its component, or 0
    uint32_t relative_name, relative_part, instance;    // instance: what is copied
    float delay;
    Ptr<ScriptObject> relative, source;
    uint32_t kind() const { return flags & KindMask; }
};
static_assert(sizeof(ScriptObject) == 0x9c && offsetof(ScriptObject, place) == 0x40 && offsetof(ScriptObject, entity) == 0x80 && offsetof(ScriptObject, source) == 0x98);

struct ScriptLibrary : TreeNode { Tree scripts, triggers; }; // key: hash of the file name
TreeNode* find_library_script(uint32_t library, uint32_t name); // a script of a loaded library; 0 without
struct Script : TreeNode {                              // key: hash of the name
    int32_t users;
    char name[64];
    Ptr<ScriptLibrary> library;
    Tree objects, actions, late_actions;
    float duration;
    uint32_t persistent, loops;
    uint32_t unknown_8c;
};
static_assert(sizeof(ScriptLibrary) == 0x2c && sizeof(Script) == 0x90);
Script* find_script_in(const ScriptLibrary*, uint32_t name);   // 0 if the library has none of this name
struct ScriptTrigger : TreeNode { uint32_t unknown_14, users, unknown_1c; };

struct RunningAction { addr table; Link link; };        // begun by an action, goes on over several frames
struct Tracker : TreeNode {};                           // key: address of an instance
struct Effect;
struct Director {                                       // a running script
    enum Slot : uint32_t { SlotDestroy = 0, Update = 1, Start = 3, FindObject = 5, Spawn = 6, SpawnEffect = 7, CallScript = 8, ChildCount = 9, Child = 10, Release = 12, Goes = 13, Rewind = 15, Place = 17 };
    addr table;
    uint32_t unknown_04[3];
    Link link;                                          // +10; in the list of the active or of the waiting ones
    Ptr<Script> script;
    uint32_t unknown_1c, unknown_20;
    Ptr<Ptr<SceneObject>> objects;                      // by ScriptObject::index. An effect stands there with its part +10
    Ptr<Ptr<ScriptObject>> definitions;
    List running;
    uint32_t object_count;
    uint32_t stays;                                     // after its end, until somebody starts it again
    uint32_t active, paused, unknown_48, loops, initialized, ended;
    float last_time;                                    // of the last action
    uint32_t unknown_5c;
    Vector place;                                       // of the object "world"
    Quaternion turn;
    Ptr<Tracker> tracker;
    float time;

    Director* create(Script*, uint32_t);
    void destroy();
    // the rest of the functions of its table that no script of the game reaches
    static Director* destroy_and_give_back(Director*, uint32_t release); // slot 0; release & 1: the record, too
    static SceneObject* find_named(Director*, uint32_t name, uint16_t* of_level, uint16_t* unused, uint32_t kind); // slot FindObject
    static SceneObject* copy_of(Director*, SceneObject* source, uint32_t instance, uint32_t flags, const char* entity); // slot Spawn
    static Director* child_of(Director*, Script*, uint32_t flags);      // slot CallScript: a new director for the script
    static void let_go(Director*, SceneObject*, uint32_t unused, uint32_t own); // slot Release
    void initialize();
    bool update(float seconds);                         // false: it is over
    void start(uint32_t pause);
    void restart();
    void rewind();
    void end();                                         // runs what is left, at once
    void finish();                                      // and undoes it, with its children
    void run_until(float seconds);
    void place_object(ScriptObject*);                   // of the kind Spawned
    void place_effect(ScriptObject*);
    void spawn(ScriptObject*);
    void spawn_effect(ScriptObject*);
    void drop_object(SceneObject*, uint32_t release);
    void drop_objects();
    void replace(uint32_t name, SceneObject*);
    bool find(uint32_t name, Ptr<SceneObject>* object, Ptr<ScriptObject>* definition) const;
    Effect* find_effect(uint32_t name);                 // among the effects that stand with its objects; 0: none
};
static_assert(sizeof(Director) == 0x88 && offsetof(Director, last_time) == 0x58 && offsetof(Director, tracker) == 0x80);

struct Effect;
struct EffectObject {                                   // "VFXZObj": lets an effect stand among scene objects
    static constexpr uint32_t Kind = 8;                 // of the part that is like a scene object
    addr table;
    uint32_t unknown_04[3];
    SceneObject* object() { return reinterpret_cast<SceneObject*>(unknown_10); }
    uint32_t unknown_10[28];
    Ptr<Effect> effect;                          // +80
    uint32_t unknown_84[3];
};
static_assert(sizeof(EffectObject) == 0x90);
struct Effect {
    uint32_t unknown_00[16];
    Matrix place;                                       // +40
    uint32_t unknown_80[4];
    uint8_t unknown_90, changed;
    uint8_t unknown_92[2];
    uint32_t unknown_94[3];
    Held held;                                          // +a0: it hangs on a holder
    uint32_t unknown_ac[30];
    Ptr<Ptr<Effect>> holder;                            // +124; whoever points here
};
static_assert(offsetof(Effect, changed) == 0x91 && offsetof(Effect, held) == 0xa0 && offsetof(Effect, holder) == 0x124);
SceneObject* create_effect_object(EffectObject*, Effect*); // its part
struct Watch;                                             // on an object that a script uses
void start_watch(Watch*, uint32_t object, const ScriptObject&); // the first user
EffectObject* destroy_effect_object(EffectObject*, uint32_t with_memory);

void* take_part_container();                             // room for what hangs an effect on a bone
void* take_scene_sound_room();                           // room for the sound of a scene (0x90 bytes)
int start_directors();                                  // always 1
int reset_directors();                                  // always 1
void update_directors(float seconds);
Director* delete_director(Director*);                   // the one behind it if it was active
void delete_directors();
void drop_directors_of(const Director* except, SceneObject*, uint32_t script, uint32_t all); // all: whatever they show

void add_action_class(const char* name, addr create);
void remove_action_class(const char* name);
void add_condition_class(const char* name, addr create);
int load_scripts(const char* path, uint32_t library, char* names, uint32_t stride); // writes the names of the scripts if wanted
void forget_scripts(uint32_t library);
void leave_script(Script*);                             // gone with its last user
Script* find_script(uint32_t name);                     // in any library
} // namespace xmn::zge
