// Libraries of director scripts, and how they are read from XML.
#include "zge/director.h"
#include "zge/memory.h"
#include "zge/original.h"
#include "zge/text.h"
#include "zge/runtime_types.h"
#include <cstring>
#include <xmmintrin.h>

namespace xmn::zge {
using guest::ptr;
using guest::ref;
struct Condition;
namespace {
constexpr uint32_t kPathTag = 0xd36b334, kTriggerTag = 0xff56732; // of names that no file of the game uses
Tree& libraries() { return ref<Tree>(original::kScriptLibraries); }
Tree& action_classes() { return ref<Tree>(original::kActionClasses); }
Tree& condition_classes() { return ref<Tree>(original::kConditionClasses); }
template <class T> T* take_new(addr pool) { return static_cast<T*>(ref<ClassPool>(pool).take()); }
template <class T> void put_back(addr pool, T* element) {
    AnyPtr& unused = ref<ClassPool>(pool).unused;
    *reinterpret_cast<AnyPtr*>(element) = unused;
    unused = {guest::to_guest(element)};
}
ScriptObject* object_of(TreeNode* n) { return ptr<ScriptObject>(guest::to_guest(n) - offsetof(ScriptObject, node)); }
DirectorAction* action_of(TreeNode* n) { return ptr<DirectorAction>(guest::to_guest(n) - offsetof(DirectorAction, node)); }

// ---- classes of actions and conditions ----
struct ClassNode : TreeNode { addr create; };
using CreateAction = Callback<DirectorAction*(ScriptObject*, XmlDocument*)>;
using CreateCondition = Callback<Condition*(ScriptTrigger*, Condition* outer, XmlDocument*)>;
void add_class(Tree* to, const char* name, addr create) {
    auto* const n = static_cast<ClassNode*>(engine_heap().allocate(16, sizeof(ClassNode)));
    n->key = name_hash(0, name);
    n->create = create;
    insert(to, n);
}
struct NamedClass { const char* name; addr create; };
constexpr NamedClass kActions[] = {
    {"SetLoop", 0x490880}, {"SetMaterialVisibility", 0x490950}, {"SwapTexture", 0x490ae0}, {"AlphaTexture", 0x490d50}, {"SetVisible", 0x479350},
    {"SetBloom", 0x474d00}, {"SetGamma", 0x490eb0}, {"SetFxPass", 0x490fe0}, {"SetRenderLayer", 0x4911b0}, {"SetBillboardMode", 0x491310},
    {"SetPriority", 0x491430}, {"DeleteObject", 0x491580}, {"SetEmitterRate", 0x491740}, {"SetEmitterRateVar", 0x4918c0}, {"SetEmitterColor", 0x491aa0},
    {"SetEmitterInitialSpeed", 0x491c40}, {"SetEmitterInitialSize", 0x491d50}, {"SetEmitterEndSize", 0x491e60}, {"SetCollision", 0x491f70}, {"SetColMethod", 0x492150},
    {"SetCollisionLayer", 0x492340}, {"SetEmit", 0x4791c0}, {"PlayAnim", 0x4924d0}, {"StopAnim", 0x4926b0}, {"StopDirector", 0x4927a0},
    {"FrameChange", 0x4928c0}, {"AlphaBlend", 0x492a10}, {"Impulse", 0x492ca0}, {"AttachObject", 0x4932d0}, {"SetLightGroup", 0x493680},
    {"MoveObject", 0x4939c0}, {"SetFogParams", 0x493c30}, {"StreamAnimation", 0x494480}, {"SetLightIntensity", 0x4948e0}, {"SetShadow", 0x494a80},
    {"CallDirector", 0x494c00}, {"AnimPosition", 0x494d80}, {"EnableVisBox", 0x494f10},
};
constexpr NamedClass kConditions[] = {{"and", 0x495100}, {"true", 0x495170}, {"or", 0x495230}, {"angle", 0x4953b0}};
} // namespace
void add_action_class(const char* name, addr create) { add_class(&action_classes(), name, create); }
void add_condition_class(const char* name, addr create) { add_class(&condition_classes(), name, create); }
void remove_action_class(const char* name) {
    TreeNode* const n = find(action_classes(), name_hash(0, name));
    if (!n) return;
    erase(&action_classes(), n);
    engine_heap().release(n);
}
int start_directors() {
    for (Tree* const t : {&action_classes(), &condition_classes(), &libraries()}) create(t, original::kKeyLess, 0);
    for (const NamedClass& c : kActions) add_action_class(c.name, c.create);
    for (const NamedClass& c : kConditions) add_condition_class(c.name, c.create);
    create(&ref<Tree>(original::kDirectorTree), original::kKeyLess, 0);
    reset_directors();
    return 1;
}

// ---- life ------------------------------------------------------------------------------------------------------------------------
int time_less(const float* a, const float* b) { return *b > *a; }
int event_less(const uint32_t* a, const uint32_t* b) { return *a < *b; }
ScriptObject* create_object(ScriptObject* o, uint32_t name) {
    o->node.key = name;
    o->table = original::kScriptObjectTable;
    o->index = ~0u;
    o->delay = 0;
    o->library = 0;
    o->unknown_30 = o->unknown_32 = 0;
    o->entity = {};
    o->relative_name = o->relative_part = o->instance = 0;
    o->relative = o->source = {};
    o->flags = (o->flags & ~0x379u) | 6 | ScriptObject::Watched;
    o->place = o->place_spread = o->angle_spread = {0, 0, 0, 0};
    o->turn = {0, 0, 0, 1};
    return o;
}
ScriptObject* destroy_object(ScriptObject* o, uint32_t with_memory) {
    o->table = original::kScriptObjectTable;
    if (o->entity) operator_delete(o->entity.get());
    if (with_memory & 1) put_back(original::kScriptObjectPool, o);
    return o;
}
int delete_object(TreeNode* n) { port::virtual_call<void>(object_of(n), 0, 1u); return 1; }
int delete_action(TreeNode* n) { port::virtual_call<void>(action_of(n), DirectorAction::Destroy, 1u); return 1; }
void clear_script(Script* s) {
    clear(&s->objects, {original::kDeleteScriptObject}, nullptr);
    clear(&s->actions, {original::kDeleteAction}, nullptr);
    clear(&s->late_actions, {original::kDeleteAction}, nullptr);
}
void leave_script(Script* s) {
    if (--s->users > 0) return;
    clear_script(s);
    put_back(original::kScriptPool, s);
}
int leave_script_node(TreeNode* n) { if (n) leave_script(static_cast<Script*>(n)); return 1; }
uint32_t delete_trigger(TreeNode* n) {                   // of a library; its count of users is at +18
    constexpr uint32_t kUsers = 0x18;
    constexpr addr kTriggerPool = 0x4ab1080;
    if (!n) return 0;
    if (--ref<uint32_t>(guest::to_guest(n) + kUsers)) return guest::to_guest(n);
    put_back(kTriggerPool, n);
    return 1;
}
void clear_library(ScriptLibrary* l) {
    --ref<int32_t>(original::kLibraryCount);
    clear(&l->scripts, {original::kLeaveScript}, nullptr);
    clear(&l->triggers, {original::kDeleteTrigger}, nullptr);
}
ScriptLibrary* add_library(uint32_t name) {
    auto* const l = take_new<ScriptLibrary>(original::kLibraryPool);
    l->key = name;
    create(&l->scripts, original::kKeyLess, 0);
    ++ref<int32_t>(original::kLibraryCount);
    create(&l->triggers, original::kKeyLess, 0);
    insert(&libraries(), l);
    return l;
}
void forget_scripts(uint32_t name) {
    auto* const l = find<ScriptLibrary>(libraries(), name);
    if (!l) return;
    erase(&libraries(), l);
    clear_library(l);
    put_back(original::kLibraryPool, l);
}
struct ScriptSearch { uint32_t name; Ptr<Script> found; };
int search_library(ScriptLibrary* l, ScriptSearch* s) {
    auto* const script = find<Script>(l->scripts, s->name);
    if (!script) return 1;
    s->found = ptr_to(script);
    return 0;
}
Script* find_script(uint32_t name) {
    const port::Temporary<ScriptSearch> s;
    s->name = name;
    for_each(&libraries(), {original::kSearchLibrary}, &*s);
    return s->found.get();
}

// ---- reading ------------------------------------------------------------------------------------------------------------------------
namespace {
uint32_t hash(const char* text) { return name_hash(0, text); }
uint32_t flag(XmlDocument* xml, const char* name, int32_t usual) {
    const port::Temporary<int32_t> to;
    read_flag(xml, name, usual, &*to);
    return uint32_t(*to);
}
uint32_t name(XmlDocument* xml, const char* attribute) {
    const port::Temporary<uint32_t> to;
    read_name(xml, attribute, 0, &*to, nullptr);
    return *to;
}
void read(XmlDocument* xml, const char* attribute, float* to, float* spread = nullptr) { read_range(xml, attribute, 0, to, spread); }
void in_lower_case(String* s) {
    const TemporaryString lower;
    lower_case(&*lower, *s);
    s->assign(*lower);
}
bool has(const String& s, const char* what) { return std::strstr(s.text.get(), what) != nullptr; }
void put_flag(ScriptObject* o, uint32_t which, uint32_t value) { o->flags = (o->flags & ~which) | (which * (value & 1)); }
ScriptObject* number(Script* s, ScriptObject* o, uint32_t index) { // gives it a place in the lists of an instance
    o->index = index == ~0u ? s->objects.count : index;
    o->flags |= ScriptObject::Watched;
    insert(&s->objects, &o->node);
    return o;
}
ScriptObject* find_object(Script* s, uint32_t name) {
    TreeNode* const n = find(s->objects, name);
    return n ? object_of(n) : nullptr;
}
} // namespace
ScriptObject* need_object(Script* s, uint32_t name, uint32_t index, uint32_t kind) {
    if (ScriptObject* const o = find_object(s, name)) return o;
    ScriptObject* const o = create_object(take_new<ScriptObject>(original::kScriptObjectPool), name);
    o->flags = (o->flags & ~uint32_t(ScriptObject::KindMask)) | (kind & ScriptObject::KindMask);
    return number(s, o, index);
}
void read_actions(XmlDocument* xml, Script* s, ScriptObject* o) {
    do {
        const TemporaryString only;
        xml->attribute(&*only, "platform");
        in_lower_case(&*only);
        bool wanted = !*only->text || has(*only, "xbox"); // the program for Windows kept the scripts of the Xbox
        {
            const TemporaryString mode;
            xml->attribute(&*mode, "screenmode");
            only->assign(*mode);
        }
        in_lower_case(&*only);
        const bool wide = ref<uint32_t>(original::kWideScreen) != 0;
        if (*only->text && ((has(*only, "wide") && !wide) || (has(*only, "normal") && wide))) wanted = false;
        const auto* const c = wanted ? find<ClassNode>(action_classes(), xml->hashed_name()) : nullptr;
        DirectorAction* const a = c && c->create ? CreateAction{c->create}(o, xml) : nullptr;
        if (!a) continue;
        // 0x5e9d00 copies nine words of its stack into the action and sets only two bytes of the last one, "pass" and "clearZ" at esp + 0x28.
        if (c->create == original::kMakeSaturationStep) port::garbage(ptr(guest::to_guest(a) + 0x46), 2);
        // 0x5e66e0 copies eight words and never reads the last one, a probability for "director4" at esp + 0x28.
        if (c->create == original::kMakeCallStep) port::garbage(ptr(guest::to_guest(a) + 0x44), 4);
        if (a->event) insert(&s->late_actions, &a->node);
        else {
            insert(&s->actions, &a->node);
            if (a->time > s->duration) s->duration = a->time;
        }
    } while (xml->next(nullptr));
}
namespace {
void read_actions_inside(XmlDocument* xml, Script* s, ScriptObject* o) {
    if (!xml->into()) return;
    read_actions(xml, s, o);
    xml->out_of();
}
void read_placed(XmlDocument* xml, Script* s, uint32_t kind) { // Spawn and SpawnVFX
    const TemporaryString own_name;
    xml->attribute(&*own_name, "name");
    ScriptObject* const o = need_object(s, hash(own_name->text.get()), ~0u, kind);
    o->flags |= ScriptObject::Watched;
    put_flag(o, ScriptObject::Attached, flag(xml, "attached", 0));
    put_flag(o, ScriptObject::Persistent, flag(xml, "persistent", kind == ScriptObject::Effect));
    put_flag(o, ScriptObject::OwnTurn, flag(xml, "absRot", 0));
    read(xml, "delay", &o->delay);
    o->instance = name(xml, "instance");
    o->relative_name = name(xml, "relObj");
    o->relative_part = name(xml, "relPart");
    read(xml, "offX", &o->place.x, &o->place_spread.x);
    read(xml, "offY", &o->place.y, &o->place_spread.y);
    read(xml, "offZ", &o->place.z, &o->place_spread.z);
    const port::Temporary<Vector> angles;
    read(xml, "rotX", &angles->x, &o->angle_spread.x);
    read(xml, "rotY", &angles->y, &o->angle_spread.y);
    read(xml, "rotZ", &angles->z, &o->angle_spread.z);
    static const float kDegree = 65536.0f / 360;
    const auto angle = [](float degrees) { return int16_t(_mm_cvttss_si32(_mm_set_ss(degrees * kDegree))); };
    o->turn = quaternion_of(Angles{angle(angles->x), angle(angles->y), angle(angles->z)});
    put_flag(o, ScriptObject::Mirrored, flag(xml, "mirror", 0));
    put_flag(o, ScriptObject::Copied, flag(xml, "duplicate", 0));
    const TemporaryString entity;
    xml->attribute(&*entity, "entityname");
    if (o->entity) operator_delete(o->entity.get());
    const auto length = uint32_t(std::strlen(entity->text.get()));
    o->entity = {};
    if (length) o->entity = ptr_to(copy_text(static_cast<char*>(operator_new(length + 1)), entity->text.get()));
    read_actions_inside(xml, s, o);
}
} // namespace
// The names in a script become pointers when all of its objects are known.
int link_object(TreeNode* n, Script* s) {
    ScriptObject* const o = object_of(n);
    if (o->kind() != ScriptObject::Spawned && o->kind() != ScriptObject::Effect) return 1;
    o->source = ptr_to(need_object(s, o->instance, ~0u, ScriptObject::Named));
    ScriptObject* const r = need_object(s, o->relative_name, ~0u, o->relative_name == hash("world") ? ScriptObject::World : ScriptObject::Found);
    if (r->kind() == ScriptObject::Named) r->flags &= ~uint32_t(ScriptObject::KindMask);
    o->relative = ptr_to(r);
    if (r->kind() != ScriptObject::World) r->flags |= ScriptObject::Watched;
    return 1;
}
int link_action(TreeNode* n, Script* s) {
    struct WithOneObject { DirectorAction action; uint32_t unknown_20; Ptr<ScriptObject> object; uint32_t name; };
    struct WithSecondObject { DirectorAction action; uint32_t unknown_20, unknown_24; Ptr<ScriptObject> object; uint32_t name; };
    const auto link = [s](auto* a) {
        ScriptObject* const o = need_object(s, a->name, ~0u, ScriptObject::Found);
        if (o->kind() == ScriptObject::Named) o->flags &= ~uint32_t(ScriptObject::KindMask);
        o->flags |= ScriptObject::Watched;
        a->object = ptr_to(o);
    };
    DirectorAction* const a = action_of(n);
    if (void* const one = dynamic_cast_to(a, original::kActionType, original::kActionWithObject)) link(static_cast<WithOneObject*>(one));
    else if (void* const two = dynamic_cast_to(a, original::kActionType, original::kActionWithSecondObject)) link(static_cast<WithSecondObject*>(two));
    return 1;
}
void read_objects(Script* s, XmlDocument* xml) {
    for (bool more = true; more;) {
        const TemporaryString platform;
        xml->attribute(&*platform, "platform");
        in_lower_case(&*platform);
        if (!*platform->text || has(*platform, "xbox")) {
            switch (xml->hashed_name()) {
            case name_hash(0, "Object"): {
                const TemporaryString own_name;
                xml->attribute(&*own_name, "name");
                const uint32_t key = hash(own_name->text.get());
                ScriptObject* o = find_object(s, key);
                if (!o) {
                    o = create_object(take_new<ScriptObject>(original::kScriptObjectPool), key);
                    o->flags &= ~uint32_t(ScriptObject::KindMask);
                    number(s, o, ~0u);
                }
                read_actions_inside(xml, s, o);
                o->flags |= ScriptObject::Watched;
                break;
            }
            case kPathTag: {
                const TemporaryString own_name;
                xml->attribute(&*own_name, "name");
                ScriptObject* const o = need_object(s, hash(own_name->text.get()), ~0u, ScriptObject::Found);
                o->unknown_32 |= 1;
                read_actions_inside(xml, s, o);
                o->flags |= ScriptObject::Watched;
                break;
            }
            case name_hash(0, "Spawn"): read_placed(xml, s, ScriptObject::Spawned); break;
            case name_hash(0, "SpawnVFX"): read_placed(xml, s, ScriptObject::Effect); break;
            case name_hash(0, "Call"): {
                const TemporaryString own_name, library;
                xml->attribute(&*own_name, "name");
                xml->attribute(&*library, "library");
                need_object(s, hash(own_name->text.get()), ~0u, ScriptObject::Call)->library = hash(library->text.get());
                break;
            }
            default: break;
            }
        }
        more = xml->next(nullptr);
    }
    for_each(&s->objects, {original::kLinkScriptObject}, s);
    for_each(&s->actions, {original::kLinkAction}, s);
    for_each(&s->late_actions, {original::kLinkAction}, s);
}
void read_conditions(XmlDocument* xml, ScriptTrigger* t, Condition* outer) {
    do {
        const auto* const c = find<ClassNode>(condition_classes(), xml->hashed_name());
        Condition* const made = c && c->create ? CreateCondition{c->create}(t, outer, xml) : nullptr;
        if (made && port::virtual_call<int>(made, 2) && xml->into()) { // it holds others
            read_conditions(xml, t, made);
            xml->out_of();
        }
    } while (xml->next(nullptr));
}
void read_library(XmlDocument* xml, uint32_t library, char* names, uint32_t stride) {
    auto* l = find<ScriptLibrary>(libraries(), library);
    if (!l) l = add_library(library);
    do {
        const uint32_t tag = xml->hashed_name();
        if (tag == name_hash(0, "Director")) {
            const TemporaryString own_name;
            xml->attribute(&*own_name, "name");
            const char* const text = own_name->text.get();
            if (names) names = copy_text(names, text) + stride;
            const uint32_t persistent = flag(xml, "persistent", 0), loops = flag(xml, "loop", 0);
            auto* const s = take_new<Script>(original::kScriptPool);
            create(&s->objects, original::kKeyLess, 0);
            create(&s->actions, original::kTimeLess, 1);
            create(&s->late_actions, original::kEventLess, 1);
            s->key = hash(text);
            s->library = ptr_to(l);
            s->unknown_8c = 0;
            s->duration = 0;
            s->persistent = persistent;
            s->loops = loops;
            s->users = 1;
            insert(&l->scripts, s);
            copy_text(s->name, text);
            if (xml->into()) {
                read_objects(s, xml);
                xml->out_of();
            }
        } else if (tag == kTriggerTag) {
            const TemporaryString own_name;
            xml->attribute(&*own_name, "name");
            auto* const t = take_new<ScriptTrigger>(original::kTriggerPool);
            t->key = hash(own_name->text.get());
            t->unknown_14 = t->unknown_1c = 0;
            t->users = 1;
            insert(&l->triggers, t);
            if (xml->into()) read_conditions(xml, t, nullptr); // and never leaves it
        } else if (tag == name_hash(0, "Import")) {
            const TemporaryString file;
            xml->attribute(&*file, "file");
            load_scripts(file->text.get(), library, nullptr, 0);
        }
    } while (xml->next(nullptr));
}
int load_scripts(const char* path, uint32_t library, char* names, uint32_t stride) {
    const port::Temporary<XmlDocument> room;
    XmlDocument* const xml = &*room;
    xml->create();
    const bool found = xml->load(path) && xml->next("AnimScripts");
    if (found && xml->into()) {
        read_library(xml, library, names, stride);
        xml->out_of();
    }
    xml->destroy();
    return found;
}

// ---- scripts inside other files --------------------------------------------------------------------------------------------------
struct ScriptScope {                                    // "DirectorXMLScopeLoader"
    addr table;
    uint32_t name;
    Link link;                                          // in the list of all loaders. previous: the link, or the head, that points here
    uint8_t flags;                                      // 1: is in the list
    uint32_t library;                                   // 0: that of the file
};
static_assert(sizeof(ScriptScope) == 0x18);
void start_script_scope() {
    auto* const s = take_new<ScriptScope>(original::kScopePool);
    s->name = 0x7c0cbb3;
    Link* const head = ptr<Link>(ref<addr>(original::kScopeLoaders) + 4);
    s->link = {head->next, ptr_to(head)};
    head->next->previous = ptr_to(&s->link);
    head->next = ptr_to(&s->link);
    s->flags |= 1;
    s->table = original::kScriptScopeTable;
    s->library = 0;
    ref<Ptr<ScriptScope>>(original::kScriptScope) = ptr_to(s);
}
ScriptScope* destroy_script_scope(ScriptScope* s, uint32_t with_memory) {
    s->table = original::kScopeLoaderTable;
    if (s->flags & 1) {
        s->link.next->previous = s->link.previous;
        s->link.previous->next = s->link.next;
        s->link = {};
        s->flags &= 0xfe;
    }
    if (with_memory & 1) put_back(original::kScopePool, s);
    return s;
}
void end_script_scope() { if (auto* const s = ref<Ptr<ScriptScope>>(original::kScriptScope).get()) port::virtual_call<void>(s, 0, 1u); }
void set_scope_library(uint32_t library) { ref<Ptr<ScriptScope>>(original::kScriptScope)->library = library; }
int read_script_scope(ScriptScope* s, XmlDocument* xml, const char* file, uint32_t) {
    const uint32_t library = s->library ? s->library : hash(file);
    if (xml->into()) {
        read_library(xml, library, nullptr, 0);
        xml->out_of();
    }
    return 1;
}
} // namespace xmn::zge
