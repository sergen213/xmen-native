#include "zge/device.h"
#include "zge/math.h"
#include "zge/memory.h"
#include "zge/original.h"
#include "zge/scene.h"

namespace xmn::zge::device {
using guest::ref;
namespace {
enum Method : uint32_t { Present = 17, CreateVertexBuffer = 26, BeginScene = 41, EndScene = 42, Clear = 43, SetTransform = 44, SetViewport = 47, GetViewport = 48, SetRenderState = 57, SetTexture = 65, SetTextureStageState = 67, SetSamplerState = 69, DrawPrimitive = 81, DrawPrimitiveUp = 83, CreateVertexDeclaration = 86, SetVertexDeclaration = 87, SetFvf = 89, CreateVertexShader = 91, SetVertexShader = 92, SetVertexShaderConstantF = 94, SetStreamSource = 100, CreatePixelShader = 106, SetPixelShader = 107 }; // places in IDirect3DDevice9
constexpr uint32_t kRememberedStates = 0x1d6;
template <class... A> int call(Method m, A... args) {
    const addr device = ref<addr>(original::kDevice);
    return port::Original<int(addr, A...)>::call(ref<addr>(ref<addr>(device) + m * 4), port::Convention::Stdcall, device, args...);
}
uint32_t& remembered(uint32_t s) { return ref<uint32_t>(original::kDeviceStates + s * 4); }
constexpr uint32_t kFirstStage = 0xd6, kFirstSampler = 0x156, kStates = 32; // places in the same table
enum ObjectMethod : uint32_t { Release = 2, Lock = 11, Unlock = 12 };
template <class... A> int call_object(addr object, ObjectMethod m, A... args) {
    return port::Original<int(addr, A...)>::call(ref<addr>(ref<addr>(object) + m * 4), port::Convention::Stdcall, object, args...);
}
void set_place(uint32_t place, Method m, uint32_t which, uint32_t what, uint32_t value) {
    if (remembered(place) == value) return;
    remembered(place) = value;
    call(m, which, what, value);
}
} // namespace

void set_state(uint32_t s, uint32_t value) {
    if (remembered(s) == value) return;
    remembered(s) = value;
    call(SetRenderState, s, value);
}
uint32_t state(uint32_t s) { return remembered(s); }
void forget_states() { fill_bytes(guest::ptr(original::kDeviceStates), 0xff, kRememberedStates * 4); }
bool clear(uint32_t targets, uint32_t colour) { return call(Clear, 0u, 0u, targets, colour, 1.0f, 0u) >= 0; }
bool show() { return call(Present, 0u, 0u, 0u, 0u) >= 0; }
void end_scene() { call(EndScene); }
void set_viewport(const Viewport& v) {
    const port::Temporary<Viewport> room;
    *room = v;
    call(SetViewport, &*room);
}
Viewport viewport() {
    const port::Temporary<Viewport> room;
    call(GetViewport, &*room);
    return *room;
}
void set_transform(uint32_t type, const Matrix* m) { call(SetTransform, type, m); }
bool create_vertex_shader(guest::addr code, guest::addr* shader) { return call(CreateVertexShader, code, shader) >= 0; }
bool create_pixel_shader(guest::addr code, guest::addr* shader) { return call(CreatePixelShader, code, shader) >= 0; }
bool create_vertex_declaration(guest::addr elements, guest::addr* declaration) { return call(CreateVertexDeclaration, elements, declaration) >= 0; }
void set_vertex_shader(guest::addr s) { call(SetVertexShader, s); }
void set_pixel_shader(guest::addr s) { call(SetPixelShader, s); }
void set_vertex_declaration(guest::addr d) { call(SetVertexDeclaration, d); }
void set_vertex_constants(uint32_t first, const Vector* v, uint32_t count) {
    const TemporaryMatrix room;                         // `v` may lie on our own stack
    const Vector* from = v;
    if (count <= 4) {
        for (uint32_t i = 0; i < count; ++i) (*room).row[i] = v[i];
        from = (*room).row;
    }
    call(SetVertexShaderConstantF, first, from, count);
}
void draw(uint32_t primitive, uint32_t count, const void* vertices, uint32_t stride) { call(DrawPrimitiveUp, primitive, count, vertices, stride); }
bool begin_scene() { return call(BeginScene) >= 0; }
void set_texture(uint32_t stage, guest::addr t) { call(SetTexture, stage, t); }
void set_stage(uint32_t stage, uint32_t what, uint32_t value) { set_place(kFirstStage + stage * kStates + what, SetTextureStageState, stage, what, value); }
void set_sampler(uint32_t sampler, uint32_t what, uint32_t value) { set_place(kFirstSampler + sampler * kStates + what, SetSamplerState, sampler, what, value); }
void set_vertex_format(uint32_t f) { call(SetFvf, f); }
void create_vertex_buffer(uint32_t bytes, uint32_t format, guest::addr* buffer) {
    constexpr uint32_t kManaged = 1;
    call(CreateVertexBuffer, bytes, 0u, format, kManaged, buffer, 0u);
}
void* lock(guest::addr buffer, uint32_t bytes) {
    const port::Temporary<guest::addr> memory;
    call_object(buffer, Lock, 0u, bytes, &*memory, 0u);
    return guest::ptr(*memory);
}
void unlock(guest::addr buffer) { call_object(buffer, Unlock); }
void release(guest::addr object) { call_object(object, Release); }
void set_vertices(guest::addr buffer, uint32_t stride) { call(SetStreamSource, 0u, buffer, 0u, stride); }
void draw_buffer(uint32_t primitive, uint32_t count) { call(DrawPrimitive, primitive, 0u, count); }
} // namespace xmn::zge::device
