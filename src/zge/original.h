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
struct ModelPart;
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
inline constexpr addr kSceneObjects = 0x49b50c4, kSceneFamilies = 0x49b50c8, kSortedObjects = 0x49b50dc, kNewObjects = 0x49b50e0, kFoundChild = 0x49b50d4;
inline constexpr addr kWorldMatrix = 0x49b5080, kEmptyObjectType = 0x85cc50, kNoText = 0x4aaf300;
inline constexpr addr kCompareObjects = 0x40df90, kObjectName = 0x40dff0;
inline constexpr addr kNoRun = 0x85cce4;                    // number that no running animation has; its listener is kLooseListener
inline constexpr addr kLastRun = 0x4aaf37c, kLooseListener = 0x4aaf380;
inline constexpr addr kMixedPlaces = 0x85cce8, kMixedScales = 0x85ccec, kMixedTurns = 0x85ccf0, kMixedSet = 0x85ccf4, kNewSet = 0x85ccf8; // pointers to arrays, by bone
inline constexpr addr kEventListeners = 0x9b484c, kChannelListeners = 0x9b4840; // trees, by hash of the name
inline constexpr addr kEventListenerPool = 0x4aaf2c4, kChannelListenerPool = 0x4aaf2c8;
inline constexpr addr kRequestPool = 0x4aaf2b4, kOverlayPool = 0x4aaf2b8, kAnimatedPool = 0x4aaf2bc, kLayerPool = 0x4aaf2c0, kNeverBlend = 0x4aaf2cc;
inline constexpr addr kLibraries = 0x9b4868, kUnknownLibrary = 0x9b4864;
inline constexpr addr kEventHandler = 0x4aaf370, kChannelHandler = 0x4aaf374;
inline constexpr addr kLoadHooks = 0x49b51a0;
inline constexpr addr kLoadedAnimation = 0x4aaf36c, kEventSet = 0x4aaf378, kWideRotations = 0x4aaf390, kAnimationsReady = 0x4aaf340;
inline constexpr addr kLevelMemory = 0x4aaf384, kLevelMemoryLeft = 0x4aaf388, kLargestAnimation = 0x4aaf38c;
inline constexpr addr kLibraryHook = 0x85ca40, kKeepAnimation = 0x402a90, kIsNamed = 0x437430, kAddFromPack = 0x402900;
inline constexpr addr kTrackPool = 0x4aaf344, kPlayingPool = 0x4aaf368, kEventKindPool = 0x4aaf358, kEventFieldPool = 0x4aaf35c, kEventPool = 0x4aaf360;
inline constexpr addr kLoaderPools[] = {0x4aaf348, 0x4aaf34c, 0x4aaf350, 0x4aaf354, 0x4aaf364}; // rotations, positions, scales, channels, animations
struct AnimationReader { char id[5]; addr read; };
inline constexpr AnimationReader kAnimationReaders[] = {{"ANI1", 0x414f50}, {"ANIM", 0x414f30}, {"ADAT", 0x415290}, {"DEFI", 0x415160}, {"AFLR", 0x415340}, {"AROT", 0x415350}, {"ATRA", 0x415a00},
    {"ATRW", 0x415db0}, {"ASCA", 0x416010}, {"AGCA", 0x4162a0}, {"AGCB", 0x4166b0}, {"ACBH", 0x416b20}, {"ACBD", 0x416f60}, {"ACBI", 0x416f10}};
inline constexpr addr kReadLibraryName = 0x401000;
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
inline void* open_file(const char* path, uint32_t mode, addr done) { return port::Original<void*(const char*, uint32_t, addr)>{"xmen", 0x406770, port::Convention::Cdecl}(path, mode, done); }
inline int queue_file_work(uint32_t kind, const addr* done, uint32_t a, uint32_t b, uint32_t c, uint32_t d) { return port::Original<int(uint32_t, const addr*, uint32_t, uint32_t, uint32_t, uint32_t)>{"xmen", 0x406170, port::Convention::Cdecl}(kind, done, a, b, c, d); }
inline constexpr addr kFilePool = 0x4bdf4b8, kBytesRead = 0x4bdf4bc, kFileSystems = 0x4bdf428, kFileSystemCount = 0x4bdf424, kUsualFileSystem = 0x4bdf468;
inline constexpr addr kMemorySystem = 0x85cbe4, kPathInSystem = 0x49b4f30, kFileError = 0x4bdf46c, kPackDone = 0x564780;
inline constexpr addr kNameAddress = 0x7f9074, kNameSize = 0x7f906c; // texts "ADDRESS", "SIZE"
inline constexpr addr kChunksReady = 0x49cf380, kChunkReaderPool = 0x49cf384, kChunkHandlerPool = 0x49cf388, kChunkHandlers = 0x49cf38c, kChunkFlags = 0x49cf390;
inline constexpr addr kFirstHeader = 0x49cf394, kFirstHeaderBytes = 0x49cf39c;
inline constexpr addr kProgressTime = 0x49cf3a0, kProgress = 0x49cf3a4, kProgressContext = 0x49cf3a8, kProgressInterval = 0x49cf3ac, kClock = 0x49cf1fc;
inline constexpr addr kPackPool = 0x4a47490, kPacksReady = 0x4a4748c, kDestroyPack = 0x594ff0;
inline constexpr addr kPackReaders[] = {0x457900, 0x457950, 0x4579b0, 0x457a10, 0x457a70, 0x457ad0};
inline int unpack(void* to, uint32_t* bytes, const void* from, uint32_t packed) { return port::Original<int(void*, uint32_t*, const void*, uint32_t)>{"xmen", 0x4b8530, port::Convention::Cdecl}(to, bytes, from, packed); } // LZO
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
inline void forget_shadow(SceneObject* o) { cdecl_call<void>(0x46bc80, o); }
inline void bone_matrix(ModelInstance* m, ModelPart* part, Matrix* to, uint32_t a) { cdecl_call<void>(0x45b370, m, part, to, a); }
inline void skin_again(SceneObject* o, uint32_t a, uint32_t children) { cdecl_call<void>(0x457130, o, a, children); }
inline int can_be_seen(GraphicObject* o) { return port::Original<int(GraphicObject*)>{"xmen", 0x42f320}(o); }
inline void mix_overlay(Pose* pose, const Animation* a, SceneObject* o, float time, float weight, addr done, AnimationListener* l) {
    port::OriginalAt<void(Pose*, const Animation*, SceneObject*, float, float, addr, AnimationListener*), At::None, At::Edi, At::Eax, At::Stack, At::Stack, At::Stack, At::Stack, At::Stack>{0x419170}(pose, a, o, time, weight, done, l);
}
inline void visit_objects(GraphicObject* o, addr visit, void* context) { cdecl_call<void>(0x42e790, o, visit, context); }
inline void forget_target(uint32_t ecx, uint32_t kind, void* target, uint32_t a) { port::OriginalAt<void(uint32_t, uint32_t, void*, uint32_t), At::None, At::Ecx, At::Ebx, At::Edi>{0x431b40}(ecx, kind, target, a); }
inline SceneObject* scene_object_for(GraphicObject* o, uint32_t a) { return cdecl_call<SceneObject*>(0x458500, o, a); }
inline SceneObject* scene_object_for_body(Body* b, uint32_t a) { return cdecl_call<SceneObject*>(0x4632d0, b, a); }
inline ModelInstance* find_model(uint32_t name, uint32_t index) { return cdecl_call<ModelInstance*>(0x45acd0, name, index); }
inline void object_moved(GraphicObject* o) { cdecl_call<void>(0x42ea00, o); }
inline void set_object_matrix(GraphicObject* o, const Matrix* m) { cdecl_call<void>(0x42e860, o, m); }
inline void move_body(Body* b, const Matrix* m) { cdecl_call<void>(0x4416f0, b, m); }
inline void release_body(Body* b) { cdecl_call<void>(0x441340, b); }
inline void move_light(Light* l, const Vector* v) { port::OriginalAt<void(Light*, const Vector*), At::None, At::Esi, At::Edi>{0x461e10}(l, v); }
} // namespace xmn::zge::original
