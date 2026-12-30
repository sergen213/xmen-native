#pragma once
// Places in the original program that the engine still needs: variables whose readers are original code, and functions not yet rewritten.
#include "port/port.h"
#include "zge/math.h"

namespace xmn::zge {
struct LoadedBank;
struct Animation;
struct AnimationListener;
struct Emitter;
struct Camera;
struct Entity;
struct GraphicObject;
struct Light;
struct Drawable;
struct GraphicObject;
struct Material;
struct Matrix;
struct Mesh;
struct ShaderKey;
struct ModelInstance;
struct ModelPart;
struct PointerArray;
struct Pose;
struct Quaternion;
struct SceneObject;
struct Texture;
struct TreeNode;
struct TuningTable;
struct TuningVariable;
struct Vector;
}
namespace xmn::zge::original {
using guest::addr;
inline constexpr addr kDevice = 0x49cf1a8;                 // IDirect3DDevice9*
// ---- variables ----
inline constexpr addr kEngineHeap = 0x9b4df0, kEngineHeapReady = 0x4aaf2d4;
inline constexpr addr kEngineHeapMemory = 0x9b4e70, kEngineHeapEnd = 0x49b4e70;
inline constexpr addr kEmptyBlocks = 0x4ab0800;            // blocks of size 0 that operator new took from the C library
inline constexpr addr kTreeEnd = 0x85ca50;                 // the node that stands for "none" in all trees
inline constexpr addr kPoolsReady = 0x4a4c080, kPools = 0x4a4c084;
inline constexpr addr kArrayPoolReady = 0x9b4de8, kArrayPool = 0x9b4dec;
inline constexpr addr kClassPools = 0x4aaf2f4;             // first of all class pools
// Fields of a pool's element that keep what the last owner left (docs/parity.md, "Words that are read before they are set"):
// MoveToPointAction::to (pool 0x8cca30) and PatrolAction::at_before (pool 0x8cca9c).
struct KeptField { addr pool; uint16_t offset, bytes; };
inline constexpr KeptField kKeptFields[] = {{0x8cca30, 0x20, 12}, {0x8cca9c, 0x38, 4}};
inline constexpr addr kStringTable = 0x7abf68;             // virtual table of String
inline constexpr addr kRandomState = 0x4bdf178;
inline constexpr addr kEntityTable = 0x7f9f9c, kNextEntity = 0x4aaf33c, kEntityType = 0x4ab1084;
inline constexpr addr kSceneObjects = 0x49b50c4, kSceneFamilies = 0x49b50c8, kSortedObjects = 0x49b50dc, kNewObjects = 0x49b50e0, kFoundChild = 0x49b50d4;
inline constexpr addr kSceneFlags = 0x49b50c0, kSceneCall = 0x49b50d0, kSceneReady = 0x49b50e4, kDestroySceneObject = 0x40cc90, kUpdateSceneObjects = 0x40c980, kSceneSource = 0x7f9e74;
inline constexpr addr kModelsReady = 0x4a47494, kGraphicsReady = 0x4a4803c, kEmitterPlacePool = 0x4a4c09c, kEmitterPlacesReady = 0x4a4c098, kReadShadow = 0x465e50, kLightsReady = 0x4a552a0;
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
inline int c_isalnum(int c) { return port::Original<int(int)>{"xmen", 0x775dc6, port::Convention::Cdecl}(c); }
inline int c_vsprintf(char* to, const char* format, addr values) { return port::Original<int(char*, const char*, addr)>{"xmen", 0x775dae, port::Convention::Cdecl}(to, format, values); }
// ---- sound banks and streams ----
inline constexpr addr kReadFile = 0x7aa044;            // pointer to the function of Windows
struct SoundBankPlace { uint32_t flags; port::Ptr<LoadedBank> bank; uint8_t unknown_08[0x48 - 8]; };
inline SoundBankPlace* sound_banks() { return guest::ptr<SoundBankPlace>(0x4a9b968); } // 16
inline uint32_t& bytes_of_loaded_banks() { return guest::ref<uint32_t>(0x4aaf594); }
inline uint32_t& bytes_of_stream_banks() { return guest::ref<uint32_t>(0x4aaf598); }
inline uint16_t take_bank_number(uint32_t has_data) { return uint16_t(port::OriginalAt<uint32_t(uint32_t), port::At::Eax, port::At::Ecx>{0x47dd70}(has_data)); }
inline void prepare_bank(uint32_t number) { port::Original<void(uint32_t)>{"xmen", 0x47ddb0, port::Convention::Cdecl}(number); } // offsets become places
// ---- files ----
inline constexpr addr kFilesReady = 0x4bdf420, kFinishedPool = 0x4bdf4b0, kWorkPool = 0x4bdf4b4, kWorker = 0x4bdf4ac, kLater = 0x85cbe0, kRunFileWork = 0x405d20, kFileSource = 0x7f90fc;
inline constexpr addr kFileLogPath = 0x4bdf4c0, kMemoryNodes = 0x4aaf66c, kMemoryFiles = 0x8a6bf0, kCloseFile = 0x406310, kOpenedFiles = 0x4aaf2d8;
inline constexpr addr kEmptyText = 0x7f7c8a;
// ---- texts ----
inline constexpr addr kTexts = 0x4aaf2e4, kMissingText = 0x4aaf2e0, kPlatform = 0x8e0340, kPlatformTexts = 0x8e03f4;
inline constexpr addr kSaveDamaged = 0x7f916c, kUnableToSave = 0x7f915c, kNoSpace = 0x7f9148, kAlkaliObjective = 0x7f9134;
inline constexpr addr kNextFormatted = 0x4ab6b08, kFormatted = 0x4abf498, kJoined = 0x49b4e70, kXmlError = 0x4aaf2f0;
inline const char* platform_text(addr texts, addr name) { return port::Original<const char*(addr, addr)>{"xmen", 0x62cf70, port::Convention::Cdecl}(texts, name); }
// ---- bodies ----
inline constexpr addr kNamedEntries = 0x49cdf04, kNamesReady = 0x49cdefc, kBodyObjectType = 0x85d008, kZoneBoxes = 0x4a912ac, kZones = 0x4a91eac, kFirstZone = 0x4a912a8;
// ---- lights, things tied to a bone ----
inline constexpr addr kLightFlags = 0x4a48040, kFirstLight = 0x4a48044, kLastLight = 0x4a48048, kLightCount = 0x4a4804c, kLightPool = 0x4a48050, kLightCall = 0x4a48054, kUnknownLight = 0x4a48058;
inline constexpr addr kLightNumbers = 0x4a48060, kLightSearch = 0x4a48074, kLightObjectType = 0x85cfd4, kAttachedType = 0x85d1a8, kLevelNumber = 0x49cdea8, kMayAttach = 0x4aaf4ec;
inline constexpr addr kReadInnerChunk = 0x4b6ae0, kReadLight = 0x4617e0, kForgetFoundLights = 0x475780, kFindLight = 0x461e90, kFindLightsIn = 0x461fa0;
inline GraphicObject* find_graphic_object(uint32_t name, uint32_t index, uint32_t type) { return port::OriginalAt<GraphicObject*(uint32_t, uint32_t, uint32_t), port::At::Eax, port::At::Ecx, port::At::Edx, port::At::Stack>{0x443330}(name, index, type); }
// ---- what is thrown away: it lives for two more frames ----
inline constexpr addr kThrownAway = 0x49c5698, kThrownAwayNow = 0x49c56a0;
// ---- render lists, device ----
inline constexpr addr kRenderItems = 0x4aaf6d4, kRenderExtraBytes = 0x4aaf6d8, kRenderListTable = 0x7fe090, kRenderBucketTable = 0x7fe0ac, kDeviceStates = 0x4aa00a0;
inline constexpr addr kDrawnCamera = 0x49c5300, kPictureFlags = 0x49c5378, kDrawBloom = 0x4744b0, kPictureTuning = 0x85d208;
inline constexpr addr kPictureNeeds = 0x49c5379, kRenderLists = 0x49c5268, kPicturesCopied = 0x4ab6ba0;
// Shadows: 0x8e02cc is the profile's anti-aliasing mode, 0x8bcc64 the colour the counted places are painted with.
inline constexpr addr kAntiAliasing = 0x8e02cc, kEarlyRadeon = 0x4aaf4be, kShadowPaint = 0x8bcc64, kShadowBlurPoints = 0x8bcc34;
inline long double power(long double base, long double by) { // the C library has other last digits
    port::detail::push_x87(base);
    return port::OriginalAt<long double(long double), port::At::St0, port::At::St0>{0x775e38}(by);
}
inline long double arc_cosine(long double v) { return port::OriginalAt<long double(long double), port::At::St0, port::At::St0>{0x775a10}(v); } // the C library has other last digits
// ---- turns ----
inline constexpr addr kTurnRoom = 0x49b51b0, kFirstTurn = 0x49b51c0, kZAxis = 0x85cd00, kYAxis = 0x85cd10;
// ---- start of the renderer ----
inline constexpr addr kRendererState = 0x49c55e0, kScreenState = 0x85cd90, kDesktopWidth = 0x49cf1c8, kDesktopHeight = 0x49cf1cc, kScreenNumbers = 0x85cdb8, kClearColour = 0x49c52c8, kWantedClearColour = 0x4aaf3e0;
inline constexpr addr kPicture = 0x85cdd8, kPictureOfLevel = 0x85cde4, kPassesOn = 0x85cdd4, kNamesFlag = 0x49ce0dc, kDebugTextOn = 0x4a91290, kDrawing = 0x85cd98, kFrameNumber = 0x85cda4;
inline constexpr addr kStartParts[] = {0x480270, 0x46c210, 0x45aa10, 0x461a40, 0x44b490, 0x440640, 0x442550}; // shaders, meshes, models, lights, draw lists, materials, scene
inline int end_meshes() { return port::Original<int()>{"xmen", 0x46c2f0, port::Convention::Cdecl}(); }
inline int end_shaders() { return port::Original<int()>{"xmen", 0x4802d0, port::Convention::Cdecl}(); }
// ---- effects over the picture ----
inline constexpr addr kEffectsOn = 0x4aaf3e4, kEffectsUpdated = 0x4aaf3e8, kEffectsRemoved = 0x4aaf3ec, kEffectKinds = 0x4aaf3f0, kEffectPool = 0x4aaf3fc, kEffectCalls = 0x4aaf400, kEffectSource = 0x7fa4a4;
inline constexpr addr kUpdateEffects = 0x422fb0, kDrawEffects = 0x4230b0, kDeleteEffectKind = 0x422f70;
inline constexpr addr kLensFlare[] = {0x4b2710, 0, 0x4b2780, 0x4b3190, 0x4b2760}, kSunGlare[] = {0x4b3010, 0, 0, 0x4b3190, 0x4b30f0}, kSea[] = {0x4b3220, 0x4b3550, 0, 0x4b3690, 0x564780}; // create, update, draw, remove, change
inline void start_screen_effects() { port::Original<int()>{"xmen", 0x4b1be0, port::Convention::Cdecl}(); }
// ---- animation scripts ----
inline constexpr addr kAnimationScripts = 0x49c5794, kScriptsReady = 0x4aaf408, kScriptHook = 0x4aaf40c, kReadCommands = 0x4aaf414, kScriptCount = 0x4aaf418, kScriptCameraName = 0x4aaf41c, kScriptObject = 0x4aaf420;
inline constexpr addr kScriptAnimationBytes = 0x4aaf424, kScriptAnimations = 0x4aaf428, kStoredCount = 0x4aaf42c, kStartedCount = 0x4aaf430, kLevelStarts = 0x4aaf438, kStoredAnimations = 0x4bdf180, kStarted = 0x4bdf360;
inline constexpr addr kReadScript = 0x4234a0, kStartScriptFile = 0x4234c0;
// ---- lists of things to draw ----
inline constexpr addr kDrawHeap = 0x49cd860, kDrawHeapMemory = 0x49cd858, kDrawHeapBytes = 0x85cdf0, kDrawHeapName = 0x7fa538, kDrawLists = 0x49cd854, kDrawListsReady = 0x49cd850, kNoTexture = 0x4aaf628, kDrawState = 0x4aaf620, kShaderText = 0x4aa0858, kShaderInstructions = 0x4aaf624, kShaderPieces = 0x4aaf618, kShaderMode = 0x8e03ec, kVertexFormats = 0x85e170, kDeclarations = 0x4aa07f8, kNoShader = 0x4aa8860, kStoredShaders = 0x4ab12e4, kNoMovement = 0x49cf340, kBlack = 0x8ba96c, kScreenSize = 0x85cd9c, kQuadRoom = 0x49c5858;
// Shaders and pieces of them that are part of the program: for a pass with its own lights, for the replaced one, for a pass with one shader for all.
inline constexpr addr kLitShader = 0x4ab6d20, kLitStart = 0x839268, kLitLights[] = {0x83a0a0, 0x83a4b0, 0x83a8b8}, kLitDiffuse = 0x83ad00, kLitNoLight = 0x83acc0, kLitAmbient = 0x83add0, kLitVertexColour = 0x83ad50;
inline constexpr addr kLitTexture = 0x83ae48, kLitReflection = 0x83ae70, kLitSphere = 0x83b140, kLitEnd = 0x83b194, kReplacementShader = 0x85e8f0, kWholeShader = 0x838608, kBlendText = 0x7fe100, kBlendShader = 0x4aaf6dc;
// ---- materials ----
namespace piece {                                          // where the pointer to the ShaderPiece with this name is, without "ShaderFragment_"
inline constexpr addr pre_0 = 0x8a83d4, postlight_copy = 0x8a8514, postlight_diffuse = 0x8a8568, postlight_particle = 0x8a85a4, mtl_UVXForm = 0x8ab6d8;
inline constexpr addr mtl_UVXForm2 = 0x8ab890, mtl_UVCopy2 = 0x8ab8f0, mtl_0 = 0x8ab9f4, mtl_3DTxr = 0x8abb18, mtl_3DTxrIndirect = 0x8abb94, post_0 = 0x8ad1b0;
inline constexpr addr normal_meshd = 0x8ad3e0, color_alphaatten = 0x8ad4ec, color_modulateMatColor = 0x8ad53c, vertex_rippleMeshD = 0x8ad618, post_rippleMeshD = 0x8ae460;
inline constexpr addr normalflip = 0x8ae4c8, vertex_0 = 0x8ae5d4, calcLOD = 0x8ae700, vertex_waveInit = 0x8ae768, vertex_waveGetDirec = 0x8ae978;
inline constexpr addr vertex_waveGetCenter = 0x8aea68, vertex_gerstnerWave = 0x8af818, vertex_waveEnd = 0x8af880, vertex_billboard = 0x8af9c0, vertex_2 = 0x8afec0;
inline constexpr addr normal_waveInit = 0x8b0b60, normal_wave = 0x8b0ca4, normal_waveEnd = 0x8b0cec, normalize_normal = 0x8b0d7c, normal_0 = 0x8b0df8;
inline constexpr addr mtl_ReflectVector = 0x8b220c, mtl_ReflectVector_SphereT1 = 0x8b2398, Particle = 0x8b2fa0, Particle_Billboard = 0x8b3088;
inline constexpr addr Particle_Billboard_Rot_Main = 0x8b3720, Particle_Billboard_Rot_Z = 0x8b3940, Particle_Billboard_Rot_X = 0x8b3a68, Particle_Billboard_Rot_Y = 0x8b3b90;
inline constexpr addr Particle_Proj = 0x8b3bec, AlphaCull = 0x8b90d8, ChromeWithRefl = 0x8b942c, ChromeSubWithRefl = 0x8b9490, ChromeAddWithRefl = 0x8b9534;
inline constexpr addr Chrome = 0x8b95c4, ChromeSub = 0x8b9654, ChromeAdd = 0x8b9720, ChromeAddInv = 0x8b97f8, DecalSingleLayer = 0x8b9864, DecalMerge = 0x8b99d8;
inline constexpr addr DecalSub = 0x8b9b10, DecalAdd = 0x8b9c48, pre_1 = 0x8ad084, vertex_3 = 0x8affd4, pre_1_globalAlpha = 0x8ad0f4, Vertex_ScreenSpace_XF = 0x8b0288;
} // namespace piece
namespace kinds {                                          // where the pointer to the MaterialKinds is, by the class of the first part
inline constexpr addr Alpha = 0x8a67bc, AlphaBright = 0x8ba778, NormalMap = 0x8ba784, Standard = 0x8a6f64, AlphaAtten = 0x8a67c0, AlphaCull = 0x8a67c4;
inline constexpr addr MaterialAlpha = 0x8ba794, DecalBright = 0x8ba780, Decal = 0x8ba798, Grass = 0x8ba79c, StencilMask = 0x8a6f68, Particle = 0x8a67c8, Chrome = 0x8ba7a0;
inline constexpr addr NormalMapIced = 0x8ba790, Iced = 0x8ba7b0, NormalMapChrome = 0x8ba788, ChromeBright = 0x8ba77c, Wave = 0x8ba7b4, MeshDistortion = 0x8ba7b8;
inline constexpr addr ParticleMeshDistortion = 0x8ba7c0, RippleMeshDistortion = 0x8ba7bc, Chrome2 = 0x8ba7a8, IceMan = 0x8ba7a4, Mirror = 0x8ba7ac, Overlay = 0x8a67cc;
inline constexpr addr Water = 0x8ba7c4;
} // namespace kinds
inline constexpr addr kStandardKinds = kinds::Standard;
inline constexpr addr kLastKind = 0x4aa886c, kLastMaterial = 0x4aa8870, kLastOrder = 0x4aa8874, kLastMirrored = 0x4aa8878, kBlendForced = 0x4aa887c, kForcedBlend = 0x4aa8880; // kBlendForced: kForcedBlend decides
inline constexpr addr kBoundTextures = 0x4a9ced4, kAlwaysSet = 0x8e0400, kWantedTextures = 0x4aaac34, kDistorts = 0x4aaf520, kNextOrder = 0x4aaf62c, kTargets = 0x4aa9988, kTime = 0x49cf1fc;
inline constexpr addr kStandardFilter = 0x85db10, kStandardMipFilter = 0x85db0c, kFullAlpha = 0x85ebe0;
struct PieceTables { addr prelight[2], light1[4], light2[4], light3[4], light4[4], wave[4]; }; // of ShaderPiece*, filled when the program starts
inline constexpr addr kPieceTables = 0x4ab6a18;
inline void set_shiny_diffuse(addr state, const uint8_t* rgba, float shine) { port::OriginalAt<void(addr, const uint8_t*, float), port::At::None, port::At::Esi, port::At::Eax>{0x489b10}(state, rgba, shine); } // no mission does it
inline void set_specular(const uint8_t* rgba, addr state, float power) { port::OriginalAt<void(const uint8_t*, addr, float), port::At::None, port::At::Eax>{0x489a50}(rgba, state, power); }
inline Texture* texture_of_programs() { port::Original<void()>{"xmen", 0x4a83f0, port::Convention::Cdecl}(); return guest::ptr<Texture>(guest::ref<addr>(0x4aaf6c4)); } // makes it first; no mission does it
inline void find_tangents(Drawable* d, const Mesh* m) { port::Original<void(Drawable*, const Mesh*)>{"xmen", 0x454040, port::Convention::Stdcall}(d, m); }
inline void light_at(Emitter* e, Vector* colour) { port::OriginalAt<void(Emitter*, Vector*), port::At::None, port::At::Stack, port::At::Edi>{0x441820}(e, colour); }
inline void draw_flat_shadow(GraphicObject* o) { port::OriginalAt<void(GraphicObject*), port::At::None, port::At::Eax>{0x4ab7e0}(o); }
inline constexpr addr kMaterialSteps = 0x7f8238;
inline uint32_t picture_of_power(float power) { return port::Original<uint32_t(float)>{"xmen", 0x4a7ea0, port::Convention::Cdecl}(power); }
inline bool read_material_step(int32_t step, addr record, Material* m) { // those that no mission needs; false: no such step
    using port::At;
    switch (step) {
    case 10: port::OriginalAt<void(addr, Material*), At::None, At::Edx, At::Eax>{0x4c99d0}(record, m); return true;
    case 16: port::OriginalAt<void(addr, Material*), At::None, At::Esi>{0x4c96a0}(record, m); return true;
    case 18: port::OriginalAt<void(Material*, addr), At::None, At::Ebx>{0x4c94c0}(m, record); return true;
    case 19: port::OriginalAt<void(addr, Material*), At::None, At::Ecx, At::Eax>{0x4ca5b0}(record, m); return true;
    case 23: port::OriginalAt<void(Material*, addr), At::None, At::Eax>{0x4ca720}(m, record); return true;
    case 24: port::OriginalAt<void(Material*, addr), At::None, At::Eax>{0x4c9570}(m, record); return true;
    case 26: port::OriginalAt<void(addr, Material*), At::None, At::Ebx>{0x4ca0a0}(record, m); return true;
    default: return false;
    }
}
// ---- start and end of the engine ----
inline constexpr addr kEngineOn = 0x49c5828, kFirstFrame = 0x49c582c, kSceneFile = 0x49c5830, kUpdateGame = 0x49c5834, kSceneFileText = 0x49c57a8, kSecond = 0x49c5840, kFrameRate = 0x49c5844, kFrameTime = 0x49c5848, kFramesOfSecond = 0x49c584c;
inline constexpr addr kEngineFlags = 0x49c5854, kFramesRun = 0x4bdf17c, kWantedFrameTime = 0x4aaf4b0, kGameEnds = 0x85cd94, kTexturesAllocate = 0x4a9f498, kTexturesReady = 0x4aaf614, kLevelsReady = 0x4aaacd8, kGameUpdate = 0x4d8090;
inline constexpr addr kAllocateTexture = 0x485dc0, kObjectNew = 0x424a40, kReadNewObject = 0x425c10, kReadSpline = 0x425fe0, kDesignReaders = 0x49cd8e0;
inline void loading_picture(port::Ptr<const char>* file, uint32_t* width, uint32_t* height, uint32_t* bits) { port::Original<void(void*, uint32_t*, uint32_t*, uint32_t*)>{"xmen", 0x4d7e10, port::Convention::Cdecl}(file, width, height, bits); }
inline int start_menus() { return port::Original<int()>{"xmen", 0x41f760, port::Convention::Cdecl}(); }
inline int end_menus() { return port::Original<int()>{"xmen", 0x41f7a0, port::Convention::Cdecl}(); }
inline int start_levels() { return port::Original<int()>{"xmen", 0x4b3750, port::Convention::Cdecl}(); }
inline int end_scene_objects() { return port::Original<int()>{"xmen", 0x40cb10, port::Convention::Cdecl}(); }
inline void forget_named() { port::Original<void()>{"xmen", 0x462b40, port::Convention::Cdecl}(); }
// ---- space of the level ----
inline constexpr addr kLevelMade = 0x49cf0c4, kSectorSize = 0x49cf0d0, kSectorSizeWanted = 0x49cf0e0, kSortBiasScale = 0x49cdd48, kNotesObjects = 0x49cf0c8, kNotedObjects = 0x49cf0cc;
inline constexpr addr kVisitObject = 0x42e790, kCountObject = 0x443300, kTaskPool = 0x4aaf4b4, kTaskLists = 0x4aaf4b8;
// ---- shapes drawn from memory (shapes.cpp): DrawVertex[] that are collected, and the triangles that quads become
inline constexpr addr kShapeCorners = 0x4a3d3e0, kShapeTriangles = 0x49cf3c8;
// ---- the part that the PC never starts (renderer.cpp) ----
inline constexpr addr kDormantFlags = 0x4a477f0, kDormantUpdate = 0x4a477f8, kDormantDraw = 0x4a477fc, kDormantPool = 0x4a48030;
inline constexpr addr kDormantBlocks[] = {0x4a48014, 0x4a48018}, kDormantMaterials[] = {0x4a4801c, 0x4a48028};
inline int end_dormant_font() { return port::Original<int()>{"xmen", 0x4b9380, port::Convention::Cdecl}(); } // releases a BitmapFont; 0: there is none
// ---- the level ----
inline constexpr addr kLevelColour = 0x4a91294, kLevelMode = 0x4a91298; // that the camera of the game gives for the level
inline constexpr addr kLevelGrid = 0x4bdf170, kLook = 0x4bdf168, kZonePool = 0x4a912a4;
inline constexpr addr kEverywhere = 0x4aa9a24, kWithoutEverywhere = 0x85cdd0;   // PointerArray of objects in no sector; set while they are not to be drawn
inline constexpr addr kChooseDetailMesh = 0x42f0c0;
// Of one object for the picture: its mesh and materials for this level of detail. 0: it has no mesh there.
inline int choose_detail_mesh(GraphicObject* o, uint32_t level) { return port::Original<int(GraphicObject*, uint32_t)>{"xmen", kChooseDetailMesh, port::Convention::Cdecl}(o, level); }
// The third kind of thing in a sector, which no mission puts there.
inline void set_third_kind_seen(PointerArray* a, uint32_t seen) { port::OriginalAt<void(uint32_t, PointerArray*), port::At::None, port::At::Stack, port::At::Edi>{0x4b7660}(seen, a); }
inline void draw_third_kind(PointerArray* a) { port::OriginalAt<void(PointerArray*), port::At::None, port::At::Ebx>{0x4b76d0}(a); }
// ---- components ----
inline constexpr addr kNothing = 0x594ff0, kFirstWord = 0x41a480, kByFirstWord = 0x43a190, kVisitEntry = 0x43a1b0, kVisitClass = 0x43a1e0, kSortClass = 0x43a210;
inline constexpr addr kSearchEntry = 0x43a240, kSearchNumber = 0x43a270, kSearchClass = 0x43a2b0, kDeliver = 0x43a2e0, kMakeForObject = 0x41dba0, kEndComponent = 0x41dbe0;
inline constexpr addr kEmitters = 0x49cf084, kLightsWithExtra = 0x4a48044, kLoadedNames = 0x49ce038;
inline void put_third_kind_into_sectors(void* o, uint32_t add) { port::Original<void(void*, uint32_t)>{"xmen", 0x476730, port::Convention::Cdecl}(o, add); }
// 32 entries that the chunk "SDRD" of a level fills. What they are is not known yet.
inline int visit_graphic_objects(addr visit, void* context) { return port::Original<int(addr, void*)>{"xmen", 0x4430d0, port::Convention::Cdecl}(visit, context); }
// ---- scene points, chunks "SDPT" and "SDTD" (properties.cpp) ----
inline constexpr addr kScenePointHeap = 0x49ce0e0, kScenePointHeapMemory = 0x4aaf4a0, kScenePointCall = 0x49ce160, kScenePointUnknown = 0x49ce164;
inline constexpr addr kScenePointPool = 0x49ce168, kSceneDataPool = 0x49ce16c, kScenePointItemPool = 0x49ce170;
inline constexpr addr kScenePointCallback = 0x49ce174;  // asked about every point that is read, with the word behind it as its context
inline constexpr addr kReadScenePoint = 0x434af0, kReadSceneData = 0x434ca0, kReadSceneFile = 0x446850; // readers of chunks
// ---- libraries (libraries.cpp) ----
inline constexpr addr kLibrariesStarted = 0x49cdea0, kPictureSet = 0x49cdea4, kOpenPictureSets = 0x49cdf00, kLoadedObjectPool = 0x49cdf04, kLibraryEntryPool = 0x49cdf08;
inline constexpr addr kLibraryEntries = 0x49cdf0c, kCommonEntry = 0x49cdf10, kDataFolder = 0x49cdfb8, kFullPath = 0x49cde20, kLastSceneNames = 0x49ce0d8, kLoaders = 0x85ce44;
inline constexpr addr kDestroyLibraryEntry = 0x431560, kSceneCommonWord = 0x7fa7c8, kReadSceneTexts = 0x433050, kNotFirstFile = 0x49cf0c4, kReadingLoadingScreen = 0x49cf0c8, kShowLoadingScreen = 0x4b7880, kPicturesReady = 0x49c582c, kAttachIfThere = 0x4660d0;
inline int cdecl_int(addr f) { return port::Original<int()>{"xmen", f, port::Convention::Cdecl}(); }
inline void forget_clumps() { cdecl_int(0x4b6ec0); }
inline void finish_level_grid() { cdecl_int(0x442e70); }
inline void forget_level_grid(uint32_t grid) { port::OriginalAt<void(uint32_t), port::At::None, port::At::Eax>{0x442b70}(grid); }
inline void drop_empty_pool_chunks() { cdecl_int(0x462b40); }
inline void show_loading_screen() { cdecl_int(0x4c0ac0); }
// ---- the loading picture (loading_picture.cpp) ----
inline constexpr addr kPictureThread = 0x49cdd4c, kPictureThreadRuns = 0x49cdd50, kPictureUnknown = 0x49cdd68, kPictureSeconds = 0x49cdd6c, kPictureTexture = 0x49cdd70, kPictureGone = 0x49cf1ac;
inline constexpr addr kDeviceSemaphore = 0x4aaf464, kTexturesLost = 0x8e0400, kPictureStreamSet = 0x4ab6b14, kPictureStreamOwner = 0x8a6f64, kBackWidth = 0x838578, kBackHeight = 0x83857c;
inline constexpr addr kPictureFolder = 0x49cf2a4, kTexturesMade = 0x4aaf60c, kTextureFailedText = 0x7fe2c4, kPictureThreadStart = 0x42fc60;
// functions of Windows, by the places of their addresses
inline constexpr addr kReleaseSemaphore = 0x7aa108, kWaitForObject = 0x7aa10c, kSleepImport = 0x7aa130, kCloseHandle = 0x7aa114, kDebugOutput = 0x7aa12c;
inline constexpr addr kCreateThread = 0x7aa0f0, kCreateSemaphore = 0x7aa0f4, kCurrentProcess = 0x7aa0fc, kDuplicateHandle = 0x7aa100, kCurrentThread = 0x7aa104;
// ---- the navigation graph (navigation_graph.cpp) ----
inline constexpr addr kNavPointPool = 0x49ce184, kNavPoints = 0x49ce188, kNavLinks = 0x49ce18c, kNavSecondLinks = 0x49ce190, kNavLinkCount = 0x49ce198, kNavSecondLinkCount = 0x49ce19a;
inline constexpr addr kNavigationStarted = 0x49ce180, kNavUnused = 0x49ce194;       // the latter is only set to 0
inline constexpr addr kSearchStamp = 0x49ce1a0, kWaitingSearches = 0x49ce1a4, kPausedSearch = 0x49ce1b4, kNavMapPool = 0x49ce1b8, kNavMaps = 0x49ce1bc;
inline constexpr addr kOpenPoints = 0x49ce1c0, kSearchCosts = 0x49ce1d0, kSearchSources = 0x49ce1d4, kLinkQueue = 0x49ce1d8, kLinkDepths = 0x49ce1e8;
inline constexpr addr kLoadNavigationGraph = 0x436470, kLoadNavMaps = 0x438540;     // readers of chunks
// ---- paths (paths.cpp) ----
inline constexpr addr kPathTree = 0x49ce210, kPathSlots = 0x49ce220, kPathPlace = 0x49ce200, kPathDirection = 0x49ce1f0;
inline constexpr addr kLoadPath = 0x439b60, kDeletePath = 0x43a100;                 // reader of the chunk, visitor of the tree
// the length of a Bezier curve, halved until each half is nearly straight (effects::curve_length, not in this branch)
inline x87 curve_length(const Vector* four, float precision) { return port::Original<x87(const Vector*, float)>{"xmen", 0x44c0f0, port::Convention::Cdecl}(four, precision); }
// ---- cloth (cloth*.cpp) ----
inline constexpr addr kClothPool = 0x49cd8f8, kClothDescription = 0x4aaf44c, kClothReadersRegistered = 0x4aaf450; // kClothDescription: the one that is read
inline constexpr addr kClothInStep = 0x49cd8f4, kClothSeconds = 0x49cd8f0, kClothPasses = 0x85ce04; // of the step; kClothPasses: 4
inline constexpr addr kReadClothDescription = 0x42bdd0, kReadClothHeader = 0x42b180, kReadClothPoint = 0x42b240, kReadClothBone = 0x42b5d0, kReadClothConstraint = 0x42b720;
inline constexpr addr kReadClothHull = 0x42b9d0, kReadClothBlock = 0x42bd60, kReadClothExemptions = 0x42bc70, kDeleteClothDescription = 0x427390;
// ---- fast paths (fast_paths.cpp) ----
inline constexpr addr kFastPathsRead = 0x49cd8fc, kFastPathPointsRead = 0x49cd900, kFastPathRoom = 0x49cd904, kFastPaths = 0x49cd908, kFastPathPoints = 0x49cd90c;
inline constexpr addr kReadFastPathHeader = 0x42cba0, kReadFastPath = 0x42cd00, kReadFastPathValues = 0x42cfb0;
// ---- effect orders and holders ----
inline constexpr addr kEffectOrderTable = 0x7bb1a4, kObjectHolderTable = 0x7bb16c, kHolderPool = 0x4ab12b4;
inline void construct_holder(void* holder, addr object, addr moved, void* context) { port::Original<void*(void*, addr, addr, void*)>{"xmen", 0x46b830, port::Convention::Thiscall}(holder, object, moved, context); }
inline void destroy_holder(void* holder) { port::Original<void(void*)>{"xmen", 0x46b8d0, port::Convention::Thiscall}(holder); }
// ---- directors ----
inline constexpr addr kActiveDirectors = 0x49b503c, kWaitingDirectors = 0x49b5030, kWatches = 0x49cf02c, kTrackers = 0x49cf020, kWatchPool = 0x4ab0e8c, kDirectorCount = 0x4aaf4a8, kDirectorTree = 0x4aa92c8;
inline constexpr addr kScriptLibraries = 0x49b5060, kActionClasses = 0x49b5054, kConditionClasses = 0x49b5048, kLibraryCount = 0x4aaf538, kActionsFrom = 0x4ab6b3c, kActionsTo = 0x4ab6b38;
inline constexpr addr kScriptPool = 0x4ab0838, kLibraryPool = 0x4ab0eb0, kScriptObjectPool = 0x4ab0ed4, kTriggerPool = 0x4ab1060, kScopePool = 0x4ab0814, kEffectObjectPool = 0x4ab114c;
inline constexpr addr kDirectorTable = 0x7fa8e4, kScriptObjectTable = 0x7fe590, kEffectObjectTable = 0x7cd700, kPartContainerTable = 0x7fb18c, kScriptScopeTable = 0x7f93e4, kScopeLoaderTable = 0x7ab6a0;
inline constexpr addr kScopeLoaders = 0x4aaf3c8, kScriptScope = 0x4aaf2fc, kWideScreen = 0x85cdb0;
inline constexpr addr kObjectEnds = 0x43b370, kDropFromDirector = 0x43b3c0, kUndoAction = 0x43b3e0, kRunAction = 0x43b7a0, kFindScriptObject = 0x43b7e0, kSpawnScriptObject = 0x43be30, kPlaceScriptObject = 0x43d3b0;
inline constexpr addr kSpawnDelayed = 0x43d3f0, kCallScript = 0x43d490, kContainerMoved = 0x43c790, kTimeLess = 0x4312a0, kEventLess = 0x4312f0;
inline constexpr addr kDeleteScriptObject = 0x4314f0, kDeleteAction = 0x431510, kLeaveScript = 0x479070, kDeleteTrigger = 0x4790a0, kSearchLibrary = 0x40bcb0, kLinkScriptObject = 0x409db0, kLinkAction = 0x409cc0;
inline constexpr addr kActionType = 0x8baf90, kActionWithObject = 0x8baf64, kActionWithSecondObject = 0x8baf38, kMakeSaturationStep = 0x5e9d00, kMakeCallStep = 0x5e66e0; // type descriptors
inline void* dynamic_cast_to(void* p, addr from, addr to) { return port::Original<void*(void*, int32_t, addr, addr, int32_t)>{"xmen", 0x7759f8, port::Convention::Cdecl}(p, 0, from, to, 0); }
inline void* take_container() { return port::Original<void*(uint32_t)>{"xmen", 0x44ddf0, port::Convention::Cdecl}(40); }
inline void* take_part_container() { return port::Original<void*()>{"xmen", 0x44de20, port::Convention::Cdecl}(); }
inline void effect_moved(void* e) { port::OriginalAt<void(void*), port::At::None, port::At::Eax>{0x44e3a0}(e); }
inline void end_effect(void* e) { port::Original<void(void*)>{"xmen", 0x44e950, port::Convention::Thiscall}(e); }
// ---- calls in every frame ----
inline constexpr addr kFrameCallPool = 0x49c5694, kFrameLists = 0x49c55e4;
// ---- cameras ----
inline constexpr addr kCameraPool = 0x49b50fc, kCamerasReady = 0x49b50f8, kMainCamera = 0x49b5104, kCurrentCamera = 0x49b5100, kDrawingCamera = 0x4bdf408, kLookIndex = 0x4bdf404;
inline constexpr addr kWorldCameras = 0x4bdf400, kScreenWidth = 0x85cd9c, kScreenHeight = 0x85cda0, kLensNumbers = 0x85cda8, kOldClip = 0x49b50e8;
inline constexpr addr kCameraType = 0x85cc84, kFirstEye = 0x85ccc0, kFirstView = 0x4aaf310, kDestroyCamera = 0x40ed70;
// ---- what a picture needs of its camera ----
inline constexpr addr kPictureCamera = 0x49c5304, kDrawnNear = 0x49c5308, kDrawnFar = 0x49c530c; // copies of the camera that is being drawn
inline constexpr addr kViewProjection = 0x49c5320, kInScene = 0x49c5360, kZeroedEachPicture = 0x4a474ac, kPictureStates = 0x49c537a; // kPictureStates: bit 0: with fog
inline constexpr addr kHasLastArea = 0x8bbac0, kLastArea = 0x4ab6b60;          // the part of the screen of the picture before
inline constexpr addr kPictureStretch = 0x49cf1bc;                             // computed with the size of the screen; what a camera starts with at +4a4
inline constexpr addr kScreenPictureWidth = 0x4ab6ba8, kPictureWidth = 0x838578, kPictureHeight = 0x83857c; // of the screen; the width for which the camera's pictures were made
inline void look_at(Matrix* to, const Vector* from, const Vector* at, uint32_t roll) { port::Original<void(Matrix*, const Vector*, const Vector*, uint32_t)>{"xmen", 0x44c830, port::Convention::Cdecl}(to, from, at, roll); }
// ---- the device and one whole picture ----
inline constexpr addr kScreenSizeFloats = 0x49c52c0, kDesktopCopy = 0x49cf1d0, kBitsPerPixel = 0x49cf1d8, kUsualNumbers = 0x49c52cc; // of the last: 0.1, 200, 512; what reads them was not found
inline constexpr addr kKeepsDevice = 0x8bb283, kVideoModes = 0x85cd38, kVideoMode = 0x49cf1b8, kScreenRate = 0x85cdb4, kListsAreDrawn = 0x49c537b;
inline constexpr addr kAlertEvent = 0x49c52a4;                                 // never signalled: waiting on it lets finished reads of files arrive
inline constexpr addr kChangingMaterials = 0x49cf03c;                          // zge::Pool of zge::MaterialChanges
inline constexpr addr kDropsSorted = 0x4aaf330, kSortedCount = 0x4aaf528, kSortedKindsCount = 0x4aaf52c, kShadowsWanted = 0x8e02d1, kDrawsAlways = 0x4aaf6e0, kNoBloom = 0x4aaf4bd;
inline constexpr addr kDepthTables = 0x4aa9a10, kDrawByDepth = 0x4707a0, kFrameTimers = 0x4ab1330;
inline constexpr addr kCameraOfMirrors = 0x49c52a0, kPassedMirrors = 0x85cdd0, kDrawMirror = 0x4213f0, kDrawPassedMirror = 0x421830;
inline constexpr addr kMirrorModels = 0x49c5388, kMirrorModelCount = 0x49c5488, kMirrorModelShown = 0x49c548c;
inline constexpr addr kViewsAreOutdated = 0x8e0305, kOldWidth = 0x8e02bc, kOldHeight = 0x8e02c0; // the screen changed its size
inline constexpr addr kPointerWindow = 0x4aaf3c0, kPointerOfMenus = 0x8dfefc, kKeyPage = 0x8dfe2c, kKeyPageOpen = 0x8e0308, kMenuHasPointer = 0x8e02d6, kInputDevices = 0x8e0470;
// The draw functions of what the sections of a camera collect.
inline constexpr addr kDrawSolidSection = 0x4add80, kDrawSection550 = 0x4ae7f0, kDrawSection58c = 0x4af5d0, kDrawSaturation = 0x4736c0;
// How the buckets of the render lists are drawn.
inline constexpr addr kDrawBucket = 0x411bf0, kDrawBucketAhead = 0x411c70, kDrawShadowedBucket = 0x411060, kDrawSingleBucket = 0x411630, kDrawFlatBucket = 0x4110d0;
inline constexpr addr kQueryCounter = 0x7aa13c, kWaitForObjectAlertable = 0x7aa110; // of the imports
inline void reset_depth_sort() { port::Original<void()>{"xmen", 0x4a9e90, port::Convention::Cdecl}(); }
inline void step_unseen_emitters() { port::Original<void()>{"xmen", 0x4a9ef0, port::Convention::Cdecl}(); }
inline void draw_effect_after_cameras() { port::Original<void()>{"xmen", 0x4b04d0, port::Convention::Cdecl}(); } // no mission does it
inline void save_screenshot() { port::Original<void()>{"xmen", 0x4aa970, port::Convention::Cdecl}(); }
// The menus lie above the engine: it calls them where the original has them.
inline void destruct_pointer_window(addr window) { port::Original<void(addr)>{"xmen", 0x625c10, port::Convention::Thiscall}(window); }
inline void show_pointer_window(addr window) { port::Original<void(addr)>{"xmen", 0x6279d0, port::Convention::Thiscall}(window); }
inline void show_key_page() { port::Original<void(addr)>{"xmen", 0x61e730, port::Convention::Thiscall}(kKeyPage); }
inline uint32_t key_is_down(addr devices, uint32_t key) { return port::Original<uint32_t(addr, uint32_t)>{"xmen", 0x62a570, port::Convention::Thiscall}(devices, key) & 0xff; }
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
inline constexpr addr kLoadedTuningTable = 0x7fa690;
// ---- start ----
inline constexpr addr kHavokMemory = 0x9b1660, kSingleBase = 0x563ac0, kSingleBaseEnd = 0x563a50;
inline void create_shader_part(const char* source, const char* name, void* object) { port::OriginalAt<void(const char*, const char*, void*), port::At::None, port::At::Eax, port::At::Ecx, port::At::Edx>{0x4ca9d0}(source, name, object); }
// ---- scene ----
using port::At;
using port::Convention;
template <class R, class... A> R cdecl_call(addr at, A... args) { return port::Original<R(A...)>{"xmen", at, Convention::Cdecl}(args...); }
inline void forget_shadow(SceneObject* o) { cdecl_call<void>(0x46bc80, o); }
inline void mix_overlay(Pose* pose, const Animation* a, SceneObject* o, float time, float weight, addr done, AnimationListener* l) {
    port::OriginalAt<void(Pose*, const Animation*, SceneObject*, float, float, addr, AnimationListener*), At::None, At::Edi, At::Eax, At::Stack, At::Stack, At::Stack, At::Stack, At::Stack>{0x419170}(pose, a, o, time, weight, done, l);
}
// ---- textures and pictures in memory (textures.h, images.h) ----
inline constexpr addr kImagesStarted = 0x4a9ce80, kImagePool = 0x4a9ce88, kImageFormats = 0x4a9ce8c, kImageChunksStarted = 0x4aaeda0, kTgaChunksStarted = 0x4aaeda4;
inline constexpr addr kBmpFormat = 0x8ba750, kZmpFormat = 0x8ba758, kTgaFormat = 0x8ba760, kReadBmpChunk = 0x4ba990, kReadZmpChunk = 0x4ba9b0, kReadTgaChunk = 0x4baba0, kReleaseImage = 0x47feb0;
inline constexpr addr kTexturesStarted = 0x4a9cea0, kTexturePool = 0x4a9cea4, kTextureHook = 0x4a9cea8, kTexturesRead = 0x4a9ceb4, kTextureFilesStarted = 0x4a9ced0;
inline constexpr addr kProceduralTextures = 0x4aaf5fc, kXboxProceduralTextures = 0x4ab6b78, kLastPalette = 0x4abfac8, kCubeFailedText = 0x7fe2a4, kDebugBreakImport = 0x7aa05c;
inline constexpr addr kTextureStores = 0x4aaf6a0, kRendererPictures = 0x4aaf6ac, kProgramPictures = 0x4aaf6c4;
inline constexpr addr kDropTexture = 0x480350, kReadTextureChunk = 0x4800d0, kReadTextureHeader = 0x480170, kReadDdsTexture = 0x481280, kReadXboxTexture = 0x4813e0;
inline void print_for_debugger(addr text) { port::Original<void(addr)>::call(guest::ref<addr>(kDebugOutput), port::Convention::Stdcall, text); }
inline void break_into_debugger() { port::Original<void()>::call(guest::ref<addr>(kDebugBreakImport), port::Convention::Stdcall); }
// Two functions of the runtime library that stand for the Xbox's memory for pictures.
inline constexpr port::Original<addr(uint32_t bytes, uint32_t, uint32_t, uint32_t)> allocate_for_library{"xmen", 0x62e950, port::Convention::Cdecl};
inline constexpr port::Original<void(addr)> free_for_library{"xmen", 0x62e960, port::Convention::Cdecl};
// D3DXCreateTextureFromFileInMemoryEx and D3DXCreateCubeTextureFromFileInMemory.

// ---- the drives of Windows and "rd00:" (windows_files.h) ----
inline constexpr addr kDriveTables = 0x8a67d0, kDrives = 0x4aa8888, kDrivesReady = 0x4aaf630;
inline constexpr addr kReadEvent = 0x4aaf654, kIdleEvent = 0x4aaf658, kOtherEvent = 0x4aaf64c;
inline constexpr addr kOverlapped = 0x4aaf638, kReadingFile = 0x4aaf65c, kReadingUnused = 0x4aaf660, kReadingDone = 0x4aaf664, kReadingBytes = 0x4aaf668;
inline constexpr addr kReadCount = 0x4abfac0, kReadCountSet = 0x4abfac4, kWindowsReadDone = 0x48edc0, kMemoryName = 0x7f90f4, kMemoryDescription = 0x4aa9248;
inline constexpr addr kCreateFile = 0x7aa034, kSetFilePointer = 0x7aa038, kGetFileAttributes = 0x7aa060, kGetOverlappedResult = 0x7aa068, kSetEvent = 0x7aa06c, kReadFileEx = 0x7aa074, kCreateEvent = 0x7aa118, kLastError = 0x7aa120;

} // namespace xmn::zge::original
