#include "zge/device.h"
#include "zge/math.h"
#include "zge/memory.h"
#include "zge/original.h"
#include "zge/scene.h"

namespace xmn::zge::device {
using guest::ref;
namespace {
enum Method : uint32_t { Present = 17, EndScene = 42, Clear = 43, SetTransform = 44, SetViewport = 47, GetViewport = 48, SetRenderState = 57, DrawPrimitiveUp = 83, CreateVertexDeclaration = 86, SetVertexDeclaration = 87, CreateVertexShader = 91, SetVertexShader = 92, SetVertexShaderConstantF = 94, CreatePixelShader = 106, SetPixelShader = 107 }; // places in IDirect3DDevice9
constexpr uint32_t kRememberedStates = 0x1d6;
template <class... A> int call(Method m, A... args) {
    const addr device = ref<addr>(original::kDevice);
    return port::Original<int(addr, A...)>::call(ref<addr>(ref<addr>(device) + m * 4), port::Convention::Stdcall, device, args...);
}
uint32_t& remembered(uint32_t s) { return ref<uint32_t>(original::kDeviceStates + s * 4); }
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
} // namespace xmn::zge::device
