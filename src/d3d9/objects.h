#pragma once
// Host side of the guest's Direct3D 9 objects. Everything here is protected by g_lock.
#include "core/log.h"
#include "d3d9/formats.h"
#include "d3d9/frame.h"
#include "d3d9/types.h"
#include <bitset>
#include <map>
#include <memory>
#include <mutex>
#include <vector>

namespace xmn::d3d9 {
using guest::ComObject;
using log::Cat;
extern std::recursive_mutex g_lock;
// Every host function that a guest calls holds this. It first assigns what the guest-side setters left behind (fast.cpp), so
// host code always sees the state as if every call had come to the host.
void take_changes();
struct Lock {
    explicit Lock(std::recursive_mutex& m) : guard(m) { take_changes(); }
    std::lock_guard<std::recursive_mutex> guard;
};
extern FrameSink* g_sink;
extern FrontEndOptions g_options;

enum class Kind : uint8_t { Texture, Surface, Volume, VertexBuffer, IndexBuffer, Declaration, VertexShader, PixelShader, StateBlock, Query, SwapChain, Count };

// A guest object lives while the game holds references (ComObject::refs) or the device uses it (private_refs).
struct Object {
    explicit Object(Kind);
    virtual ~Object();
    ComObject* com;
    Kind kind;
    uint32_t private_refs = 0;
    std::map<std::array<uint32_t, 4>, std::vector<uint8_t>> private_data;
    uint32_t priority = 0;
    addr guest() const { return guest::to_guest(com); }
};
void hold(Object*);                          // private reference; null is fine
void drop(Object*);
template <class T> void assign(T*& slot, T* value) { hold(value); drop(slot); slot = value; }
template <class T> T* object(ComObject* o) { return o ? static_cast<T*>(reinterpret_cast<Object*>(o->host)) : nullptr; }

struct Surface;
struct SubResource {                         // one level of one face; for volumes one level with all slices
    uint32_t width = 0, height = 0, depth = 1;
    Layout layout;
    addr memory = 0;                         // guest copy, made at the first lock
    bool locked = false, lock_writes = false;
    bool gpu_newer = false;                  // StretchRect or ColorFill changed it; the next lock has to read it back
    Box dirty{};                             // of the current lock
    Object* view = nullptr;                  // Surface or Volume handed out for it
};
struct Texture final : Object {
    Texture(uint32_t type, const FormatInfo&, uint32_t w, uint32_t h, uint32_t d, uint32_t levels, uint32_t usage, uint32_t pool, uint32_t samples = 1, bool standalone = false);
    ~Texture() override;
    uint32_t type;                           // RTYPE_*
    const FormatInfo& format;
    uint32_t width, height, depth, levels, layers, usage, pool, samples;
    bool standalone;                         // hidden owner of a plain surface
    uint32_t lod = 0;
    std::vector<SubResource> subs;           // layer * levels + level
    TextureResource* resource = nullptr;     // null for system memory
    SubResource& sub(uint32_t level, uint32_t layer) { return subs[layer * levels + level]; }
    addr memory(SubResource&);
};
struct Surface final : Object {
    Surface(Texture* t, uint32_t level, uint32_t layer);
    ~Surface() override;
    Texture* texture;                        // held only when it is the hidden owner of a plain surface
    uint32_t level, layer;
    SubResource& sub() { return texture->sub(level, layer); }
};
struct Volume final : Object {
    Volume(Texture* t, uint32_t level) : Object(Kind::Volume), texture(t), level(level) {}
    Texture* texture;
    uint32_t level;
};
struct Buffer final : Object {
    Buffer(bool index, uint32_t size, uint32_t usage, uint32_t format, uint32_t pool);
    ~Buffer() override;
    void create_resource();
    bool index;
    uint32_t size, usage, format, pool;      // format: FVF or D3DFMT_INDEX16/32
    addr memory;
    uint32_t locks = 0, dirty_low = ~0u, dirty_high = 0;
    bool dynamic;
    BufferResource* resource = nullptr;
    uint32_t version = 1;
    // Draws copy what they need of a dynamic buffer from guest memory. But the game declares nearly all buffers dynamic and
    // writes most of them once, so one that stays unchanged for some pictures gets a resource, which counts while the
    // versions agree. Every time that turns out wrong, the buffer has to prove itself for longer.
    uint32_t resource_version = 0;
    uint64_t written = 0;                    // Device::frame_number of the last write
    uint32_t patience = 3;                   // in pictures
    struct Cached { uint64_t frame = 0; uint32_t version = 0, low = 0, high = 0, data = 0; } cached;
};
struct Declaration final : Object {
    explicit Declaration(std::vector<VertexElement> e);
    std::vector<VertexElement> elements;     // without the end marker
    uint32_t id;
    uint32_t fvf = 0;
};
struct Shader final : Object {
    Shader(Kind k, const uint32_t* code, uint32_t dwords, shader::Info info);
    ~Shader() override;
    ShaderResource* resource;                // kept for the life of the process: pipelines refer to it
};
struct Query final : Object {
    explicit Query(uint32_t t);
    ~Query() override;
    uint32_t type;
    enum { Idle, Building, Issued } state = Idle;
    uint64_t end_frame = 0;
    QueryResource* resource = nullptr;
};
struct SwapChain final : Object { SwapChain() : Object(Kind::SwapChain) {} };

struct Stream { Buffer* buffer = nullptr; uint32_t offset = 0, stride = 0, frequency = 1; };
constexpr uint32_t kSamplers = 20;           // 16 pixel + 4 vertex
std::array<Matrix, 512> identities();
struct State {
    std::array<uint32_t, RS_COUNT> rs{};
    std::array<std::array<uint32_t, TSS_COUNT>, 8> tss{};
    std::array<std::array<uint32_t, SS_COUNT>, kSamplers> samplers{};
    std::array<Texture*, kSamplers> textures{};
    std::array<Stream, 16> streams{};
    Buffer* indices = nullptr;
    Declaration* declaration = nullptr;
    uint32_t fvf = 0;
    Shader* vs = nullptr;
    Shader* ps = nullptr;
    std::array<std::array<float, 4>, 256> vs_float{};
    std::array<std::array<int32_t, 4>, 16> vs_int{};
    uint32_t vs_bool = 0;
    std::array<std::array<float, 4>, 224> ps_float{};
    std::array<std::array<int32_t, 4>, 16> ps_int{};
    uint32_t ps_bool = 0;
    std::array<Matrix, 512> transforms = identities();
    Material material{};
    std::map<uint32_t, Light> lights;
    std::map<uint32_t, bool> light_enabled;
    std::array<std::array<float, 4>, 6> clip_planes{};
    Viewport viewport{};
    Rect scissor{};
};
enum Dirty : uint32_t { DirtyPipeline = 1, DirtyVsFloat = 2, DirtyPsFloat = 4, DirtyVsInt = 8, DirtyPsInt = 16, DirtyParams = 32, DirtyFixedVertex = 64, DirtyTextures = 128, DirtyAll = 255 };

// Which parts of the state a state block covers.
struct StateMask {
    std::bitset<RS_COUNT> rs;
    std::array<std::bitset<TSS_COUNT>, 8> tss;
    std::array<std::bitset<SS_COUNT>, kSamplers> samplers;
    std::bitset<kSamplers> textures;
    std::bitset<16> streams, frequencies;
    std::bitset<256> vs_float;
    std::bitset<224> ps_float;
    uint16_t vs_int = 0, ps_int = 0, vs_bool = 0, ps_bool = 0;
    std::bitset<512> transforms;
    std::map<uint32_t, bool> lights, light_enabled;
    uint8_t clip_planes = 0;
    bool indices = false, declaration = false, vs = false, ps = false, material = false, viewport = false, scissor = false;
};
struct StateBlock final : Object {
    StateBlock(uint32_t type);               // D3DSBT_*; 0 = recorded
    ~StateBlock() override;
    StateMask mask;
    State state;
    void capture(const State& from);
    void apply();
private:
    void take(State& to, const State& from);
};

struct Device { // lies in guest memory, where the guest-side setters write into `state`
    addr com = 0;
    PresentParameters present{};
    uint32_t create_flags = 0;
    State state;
    uint32_t dirty = DirtyAll;
    std::array<Surface*, 4> targets{};
    Surface* depth = nullptr;
    Surface* back_buffer = nullptr;
    Surface* auto_depth = nullptr;
    SwapChain* swap_chain = nullptr;
    bool in_scene = false;
    StateBlock* recording = nullptr;         // between BeginStateBlock and EndStateBlock
    std::map<uint32_t, Declaration*> fvf_declarations;
    std::unique_ptr<Frame> frame;
    uint64_t frame_number = 0;
    uint64_t frame_serial = 0;               // counts partial lists too: a recycled Frame can have the same address and number
    uint32_t targets_index = kNone;          // in the frame, for the current targets
    Draw draw;                               // the last draw: parts that did not change are reused
    std::array<uint32_t, 256> palette{};
    std::array<uint16_t, 768> gamma{};
    bool has_gamma = false;
};
extern Device* g_device;

// ---- frame building (draw.cpp) ----------------------------------------------------------------------------------
void reset_state(State&);
void release_state(State&);
void new_frame();
void submit(bool presents);                  // hands the frame over and starts another one
Command& add(CommandType);
uint32_t put(const void* data, size_t bytes, size_t align = 256); // into Frame::data
void render_target_done(Texture&);           // the game stops drawing into it
uint32_t current_targets();
bool on_gpu(Buffer&);                        // the resource has the current content; may create it
uint32_t draw_primitive(uint32_t type, uint32_t start, uint32_t count);
uint32_t draw_indexed(uint32_t type, int32_t base, uint32_t min, uint32_t vertices, uint32_t start, uint32_t count);
uint32_t draw_up(uint32_t type, uint32_t count, const void* vertices, uint32_t stride);
uint32_t draw_indexed_up(uint32_t type, uint32_t min, uint32_t vertices, uint32_t count, const void* indices, uint32_t index_format, const void* data, uint32_t stride);
uint32_t clear(uint32_t count, const Rect* rects, uint32_t flags, uint32_t color, float z, uint32_t stencil);
Declaration* declaration_for_fvf(uint32_t fvf);
uint32_t fvf_size(uint32_t fvf);

// ---- setters shared by the host calls and take_changes() (device.cpp), guest-side calls (fast.cpp) ----------------------
void bind_texture(uint32_t slot, Texture*);
void bind_stream(uint32_t stream, Buffer*, uint32_t offset, uint32_t stride);
void bind_indices(Buffer*);
void bind_declaration(Declaration*);
void bind_vertex_shader(Shader*);
void bind_pixel_shader(Shader*);
// Takes the thunks of SetRenderState, SetTextureStageState, SetSamplerState, SetTransform, Set{Vertex,Pixel}ShaderConstantF,
// SetTexture, SetStreamSource, SetIndices, SetVertexDeclaration, SetVertexShader, SetPixelShader and returns what replaces them.
std::array<addr, 12> make_fast_calls(const std::array<addr, 12>& thunks);
void connect_fast_calls(State&, uint32_t (*render_state_dirty)(uint32_t), uint32_t (*stage_state_dirty)(uint32_t));
void allow_fast_calls(bool);                 // off while a state block is recorded

// ---- resources (resources.cpp) -------------------------------------------------------------------------------------
void upload(Texture&, uint32_t level, uint32_t layer, const Box&, addr memory, const Layout&, const FormatInfo& from);
bool read_back(Texture& from, uint32_t level, uint32_t layer, Texture& to, uint32_t to_level, uint32_t to_layer);
addr make_texture(uint32_t type, uint32_t w, uint32_t h, uint32_t d, uint32_t levels, uint32_t usage, uint32_t format, uint32_t pool, uint32_t& result);
Surface* make_surface(uint32_t w, uint32_t h, uint32_t format, uint32_t usage, uint32_t pool, uint32_t samples, bool back_buffer = false);
void register_resource_vtables();
void register_device_vtables();
addr vtable_of(Kind, uint32_t type = 0);
void set_vtable(Kind, addr, uint32_t type = 0);
uint32_t query_interface(ComObject*, const uint32_t* iid, addr* out);
uint32_t obj_add_ref(ComObject*);
uint32_t obj_release(ComObject*);
uint32_t get_device(ComObject*, addr* out);
uint32_t device_add_ref(ComObject*);
addr create_device(const PresentParameters&, uint32_t flags);
void fill_caps(uint32_t* caps);
extern Counters g_counters;
} // namespace xmn::d3d9
