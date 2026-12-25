#pragma once
// Places in the original program that the engine still needs: variables whose readers are original code, and functions not yet rewritten.
#include "port/port.h"

namespace xmn::zge {
struct Animation;
struct AnimationListener;
struct Body;
struct Entity;
struct GraphicObject;
struct Light;
struct Matrix;
struct ModelInstance;
struct Pose;
struct Quaternion;
struct SceneObject;
struct TreeNode;
struct TuningTable;
struct TuningVariable;
struct Vector;
}
namespace xmn::zge::original {
using guest::addr;
// ---- variables ----
inline constexpr addr kEngineHeap = 0x9b4df0, kEngineHeapReady = 0x4aaf2d4;
inline constexpr addr kEngineHeapMemory = 0x9b4e70, kEngineHeapEnd = 0x49b4e70;
inline constexpr addr kEmptyBlocks = 0x4ab0800;            // blocks of size 0 that operator new took from the C library
inline constexpr addr kTreeEnd = 0x85ca50;                 // the node that stands for "none" in all trees
inline constexpr addr kPoolsReady = 0x4a4c080, kPools = 0x4a4c084;
inline constexpr addr kArrayPoolReady = 0x9b4de8, kArrayPool = 0x9b4dec;
inline constexpr addr kClassPools = 0x4aaf2f4;             // first of all class pools
inline constexpr addr kStringTable = 0x7abf68;             // virtual table of String
inline constexpr addr kRandomState = 0x4bdf178;
inline constexpr addr kEntityTable = 0x7f9f9c, kNextEntity = 0x4aaf33c, kEntityType = 0x4ab1084;
inline constexpr addr kNoRun = 0x85cce4;                    // number that no running animation has; its listener is kLooseListener
inline constexpr addr kLastRun = 0x4aaf37c, kLooseListener = 0x4aaf380;
inline constexpr addr kMixedPlaces = 0x85cce8, kMixedScales = 0x85ccec, kMixedTurns = 0x85ccf0, kMixedSet = 0x85ccf4, kNewSet = 0x85ccf8; // pointers to arrays, by bone
inline constexpr addr kEventListeners = 0x9b484c, kChannelListeners = 0x9b4840; // trees, by hash of the name
inline constexpr addr kEventListenerPool = 0x4aaf2c4, kChannelListenerPool = 0x4aaf2c8;
inline constexpr addr kRequestPool = 0x4aaf2b4, kOverlayPool = 0x4aaf2b8, kAnimatedPool = 0x4aaf2bc, kLayerPool = 0x4aaf2c0, kNeverBlend = 0x4aaf2cc;
inline constexpr addr kLibraries = 0x9b4868, kUnknownLibrary = 0x9b4864;
inline constexpr addr kEventHandler = 0x4aaf370, kChannelHandler = 0x4aaf374;
inline constexpr addr kLoadHooks = 0x49b51a0;
inline constexpr addr kTrackPool = 0x4aaf344, kPlayingPool = 0x4aaf368, kEventKindPool = 0x4aaf358, kEventFieldPool = 0x4aaf35c, kEventPool = 0x4aaf360;
inline constexpr addr kLoaderPools[] = {0x4aaf348, 0x4aaf34c, 0x4aaf350, 0x4aaf354, 0x4aaf364};
inline constexpr addr kBoneNames = 0x49b5180;              // room for 8
inline constexpr addr kRotateSteps = 0x49b51d0;
inline constexpr addr kIdentity = 0x85ce80;
inline constexpr addr kAnimatedObjects = 0x9b4858;         // tree, key: address of the scene object
inline constexpr addr kTuningTables[] = {0x7fa048, 0x7fa02c, 0x7fa010, 0x7fa064}, kTuningBaseTable = 0x7ab35c; // virtual, by TuningKind
inline constexpr addr kXmlDocumentTable = 0x7f91a8, kPlaceArrayTable = 0x7f91a0;
inline constexpr addr kPreferCompiled = 0x4aaf2e8;         // .xbf even where there is an .xml
inline constexpr addr kCharacterSetsMade = 0x4ac00e0, kSpaces = 0x4ac0090, kSigns = 0x4ac0040, kForgetSpaces = 0x796ac0, kForgetSigns = 0x796a90;
inline constexpr addr kIntegerFormat = 0x7f92ec, kFloatFormat = 0x7f9538;
inline constexpr addr kCallName = 0x4abf478, kCallArguments = 0x4abf3e8, kCallArgumentPointers = 0x4abf468;
// ---- functions that the original calls through pointers ----
inline constexpr addr kStepDone = 0x402870, kRequestDone = 0x403020, kUpdateAnimated = 0x402cf0, kTellEvent = 0x401f80, kTellChannel = 0x401fd0;
inline constexpr addr kRunStep = 0x41b8e0, kReleaseStep = 0x41b8c0;
inline constexpr addr kSetOwner = 0x4122b0, kRemoveSceneObject = 0x412150;
inline constexpr addr kKeyLess = 0x4043d0;
inline constexpr addr kAllocateChunk = 0x462410, kAllocateChunkHigh = 0x462450, kRelease = 0x405ca0, kAllocateRingLink = 0x404ec0;
// ---- C library of the original ----
inline void* c_malloc(uint32_t bytes) { return port::Original<void*(uint32_t)>{"xmen", 0x775a98, port::Convention::Cdecl}(bytes); }
inline void c_free(void* p) { port::Original<void(void*)>{"xmen", 0x775a9e, port::Convention::Cdecl}(p); }
inline void c_qsort(void* first, uint32_t count, uint32_t size, addr compare) { port::Original<void(void*, uint32_t, uint32_t, addr)>{"xmen", 0x775da8, port::Convention::Cdecl}(first, count, size, compare); }
inline void c_atexit(addr function) { port::Original<int(addr)>{"xmen", 0x7759e6, port::Convention::Cdecl}(function); }
inline int c_sscanf(const char* text, const char* format, void* to) { return port::Original<int(const char*, const char*, void*)>::call(guest::ref<addr>(0x85cbf0), port::Convention::Cdecl, text, format, to); }
// ---- files ----
inline int file_exists(const char* path, int32_t* to, addr done) { return port::Original<int(const char*, int32_t*, addr)>{"xmen", 0x406670, port::Convention::Cdecl}(path, to, done); }
inline void* open_file(const char* path, uint32_t mode, addr done) { return port::Original<void*(const char*, uint32_t, addr)>{"xmen", 0x406770, port::Convention::Cdecl}(path, mode, done); }
inline int close_file(void* file, addr done) { return port::Original<int(void*, addr)>{"xmen", 0x406970, port::Convention::Cdecl}(file, done); }
inline uint32_t read_file(void* file, void* to, uint32_t bytes, addr done) { return port::Original<uint32_t(void*, void*, uint32_t, addr)>{"xmen", 0x4069d0, port::Convention::Cdecl}(file, to, bytes, done); }
inline int file_size(void* file, uint32_t* to) { // by the functions of its file system
    const addr system = static_cast<const addr*>(file)[1];
    return port::Original<int(void*, uint32_t*, addr)>::call(guest::ref<addr>(system + 0x4c), port::Convention::Cdecl, file, to, 0);
}
// ---- tuning ----
inline TuningTable* tuning_table() { return port::Original<TuningTable*()>{"xmen", 0x4ce140, port::Convention::Cdecl}(); }
inline void register_tuning(TuningTable* t, TuningVariable* v) { port::OriginalAt<void(TuningTable*, TuningVariable*), port::At::None, port::At::Eax, port::At::Ebx>{0x426ba0}(t, v); }
// ---- start ----
inline constexpr addr kHavokMemory = 0x9b1660, kSingleBase = 0x563ac0, kSingleBaseEnd = 0x563a50;
inline void create_shader_part(const char* source, const char* name, void* object) { port::OriginalAt<void(const char*, const char*, void*), port::At::None, port::At::Eax, port::At::Ecx, port::At::Edx>{0x4ca9d0}(source, name, object); }
// ---- scene ----
using port::At;
using port::Convention;
template <class R, class... A> R cdecl_call(addr at, A... args) { return port::Original<R(A...)>{"xmen", at, Convention::Cdecl}(args...); }
inline SceneObject* find_scene_object(uint32_t name, uint32_t kind, SceneObject* after) { return cdecl_call<SceneObject*>(0x40d750, name, kind, after); }
inline void update_scene_object(SceneObject* o) { cdecl_call<void>(0x40c7f0, o); }
inline void skin_again(SceneObject* o, uint32_t a, uint32_t children) { cdecl_call<void>(0x457130, o, a, children); }
inline int can_be_seen(GraphicObject* o) { return port::Original<int(GraphicObject*)>{"xmen", 0x42f320}(o); }
inline void mix_overlay(Pose* pose, const Animation* a, SceneObject* o, float time, float weight, addr done, AnimationListener* l) {
    port::OriginalAt<void(Pose*, const Animation*, SceneObject*, float, float, addr, AnimationListener*), At::None, At::Edi, At::Eax, At::Stack, At::Stack, At::Stack, At::Stack, At::Stack>{0x419170}(pose, a, o, time, weight, done, l);
}
inline void visit_objects(GraphicObject* o, addr visit, void* context) { cdecl_call<void>(0x42e790, o, visit, context); }
inline void visit_children(SceneObject* o, addr visit, void* context) { cdecl_call<void>(0x40daf0, o, visit, context); }
inline void forget_target(uint32_t ecx, uint32_t kind, void* target, uint32_t a) { port::OriginalAt<void(uint32_t, uint32_t, void*, uint32_t), At::None, At::Ecx, At::Ebx, At::Edi>{0x431b40}(ecx, kind, target, a); }
inline void delete_scene_object(SceneObject* o) { cdecl_call<void>(0x40cc90, o); }
inline SceneObject* new_scene_object() { return cdecl_call<SceneObject*>(0x40cc50); }
inline SceneObject* scene_object_for(GraphicObject* o, uint32_t a) { return cdecl_call<SceneObject*>(0x458500, o, a); }
inline SceneObject* scene_object_for_body(Body* b, uint32_t a) { return cdecl_call<SceneObject*>(0x4632d0, b, a); }
inline void turn_scene_object(SceneObject* o, const Quaternion* q) { cdecl_call<void>(0x40d490, o, q); }
inline void move_scene_object(SceneObject* o, const Vector* v) { cdecl_call<void>(0x40cf30, o, v); }
inline ModelInstance* find_model(uint32_t name, uint32_t index) { return cdecl_call<ModelInstance*>(0x45acd0, name, index); }
inline void object_moved(GraphicObject* o) { cdecl_call<void>(0x42ea00, o); }
inline void set_object_matrix(GraphicObject* o, const Matrix* m) { cdecl_call<void>(0x42e860, o, m); }
inline void move_body(Body* b, const Matrix* m) { cdecl_call<void>(0x4416f0, b, m); }
inline void release_body(Body* b) { cdecl_call<void>(0x441340, b); }
inline void move_light(Light* l, const Vector* v) { port::OriginalAt<void(Light*, const Vector*), At::None, At::Esi, At::Edi>{0x461e10}(l, v); }
} // namespace xmn::zge::original
