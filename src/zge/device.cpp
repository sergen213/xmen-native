#include "zge/device.h"
#include "zge/math.h"
#include "zge/memory.h"
#include "zge/original.h"
#include "zge/scene.h"
#include <array>
#include <cstring>

namespace xmn::zge::device {
using guest::ref;
namespace {
enum Method : uint32_t { Reset = 16, Present = 17, GetBackBuffer = 18, SetGammaRamp = 21, BeginScene = 41, EndScene = 42, Clear = 43, SetRenderTarget = 37, GetRenderTarget = 38, SetDepthStencilSurface = 39, GetDepthStencilSurface = 40, SetTransform = 44, SetScissorRect = 75, SetViewport = 47, GetViewport = 48, SetRenderState = 57, StretchRect = 34, SetTexture = 65, DrawPrimitive = 81, DrawIndexedPrimitive = 82, DrawIndexedPrimitiveUp = 84, SetFvf = 89, SetStreamSource = 100, SetIndices = 104, SetTextureStageState = 67, SetSamplerState = 69, DrawPrimitiveUp = 83, CreateVertexDeclaration = 86, SetVertexDeclaration = 87, CreateVertexShader = 91, SetVertexShader = 92, SetVertexShaderConstantF = 94, CreatePixelShader = 106, SetPixelShader = 107, SetPixelShaderConstantF = 109 }; // places in IDirect3DDevice9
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
// Behind the render states: the textures, then 32 states for each texture, then as many of its sampler.
constexpr uint32_t kTextures = 210, kStages = 214, kSamplers = 342;
void set_stage(uint32_t n, uint32_t s, uint32_t value) {
    if (remembered(kStages + n * 32 + s) == value) return;
    remembered(kStages + n * 32 + s) = value;
    call(SetTextureStageState, n, s, value);
}
void set_sampler(uint32_t n, uint32_t s, uint32_t value) {
    if (remembered(kSamplers + n * 32 + s) == value) return;
    remembered(kSamplers + n * 32 + s) = value;
    call(SetSamplerState, n, s, value);
}
guest::addr texture(uint32_t n) { return remembered(kTextures + n); }
bool set_texture(uint32_t n, guest::addr t) {
    remembered(kTextures + n) = t;
    return call(SetTexture, n, t) >= 0;
}
void forget_states() { fill_bytes(guest::ptr(original::kDeviceStates), 0xff, kRememberedStates * 4); }
bool clear(uint32_t targets, uint32_t colour) { return call(Clear, 0u, 0u, targets, colour, 1.0f, 0u) >= 0; }
bool show() { return call(Present, 0u, 0u, 0u, 0u) >= 0; }
void end_scene() { call(EndScene); }
void set_brightness(const uint16_t (&curves)[3][256]) {
    const port::Temporary<std::array<uint16_t, 3 * 256>> room;
    std::memcpy(&*room, curves, sizeof curves);
    call(SetGammaRamp, 0u, 1u, &*room);
}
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
namespace {
void set_constants(Method method, uint32_t first, const Vector* v, uint32_t count) {
    const TemporaryMatrix room;                         // `v` may lie on our own stack
    const Vector* from = v;
    if (count <= 4) {
        for (uint32_t i = 0; i < count; ++i) (*room).row[i] = v[i];
        from = (*room).row;
    }
    call(method, first, from, count);
}
} // namespace
void set_vertex_constants(uint32_t first, const Vector* v, uint32_t count) { set_constants(SetVertexShaderConstantF, first, v, count); }
void set_pixel_constants(uint32_t first, const Vector* v, uint32_t count) { set_constants(SetPixelShaderConstantF, first, v, count); }
bool draw(uint32_t primitive, uint32_t count, const void* vertices, uint32_t stride) { return call(DrawPrimitiveUp, primitive, count, vertices, stride) >= 0; }
bool begin_scene() { return call(BeginScene) >= 0; }
void put_texture(uint32_t stage, guest::addr t) { call(SetTexture, stage, t); }
void draw_vertices(uint32_t primitive, uint32_t first, uint32_t count) { call(DrawPrimitive, primitive, first, count); }
void draw_indexed(uint32_t primitive, uint32_t first_vertex, uint32_t vertices, uint32_t first_index, uint32_t count) { call(DrawIndexedPrimitive, primitive, 0u, first_vertex, vertices, first_index, count); }
void draw_indexed_from(uint32_t primitive, uint32_t vertices, uint32_t count, const uint16_t* indices, const void* data, uint32_t stride) {
    constexpr uint32_t kIndex16 = 101;
    call(DrawIndexedPrimitiveUp, primitive, 0u, vertices, count, indices, kIndex16, data, stride);
}
void set_vertex_format(uint32_t format) { call(SetFvf, format); }
void use_vertices(guest::addr buffer, uint32_t stride) { call(SetStreamSource, 0u, buffer, 0u, stride); }
void use_indices(guest::addr buffer) { call(SetIndices, buffer); }

// ---- buffers and pictures: these belong to a pointer of their own to the same device -----------------------------------------------------
namespace {
constexpr guest::addr kOwnDevice = 0x8e0378;
template <class... A> auto call_object(guest::addr object, uint32_t method, A... args) { return port::Original<int32_t(guest::addr, A...)>::call(ref<guest::addr>(ref<guest::addr>(object) + method * 4), port::Convention::Stdcall, object, args...); }
enum ObjectMethod : uint32_t { AddRef = 1, Release = 2, LevelCount = 13, LevelDescription = 17, SurfaceOfLevel = 18, SurfaceDescription = 12, LockRows = 13, UnlockRows = 14, CloneMesh = 11, Lock = 11, Unlock = 12, LockLevel = 19, UnlockLevel = 20, CreateTexture = 23, CreateVertexBuffer = 26, CreateIndexBuffer = 27, CreateDepthStencilSurface = 29 };
} // namespace
int32_t create_vertices(uint32_t bytes, uint32_t usage, uint32_t format, uint32_t pool, guest::addr* buffer) { return call_object(ref<guest::addr>(kOwnDevice), CreateVertexBuffer, bytes, usage, format, pool, buffer, 0u); }
int32_t create_indices(uint32_t bytes, uint32_t usage, uint32_t format, uint32_t pool, guest::addr* buffer) { return call_object(ref<guest::addr>(kOwnDevice), CreateIndexBuffer, bytes, usage, format, pool, buffer, 0u); }
int32_t create_texture(uint32_t width, uint32_t height, uint32_t levels, uint32_t usage, uint32_t format, uint32_t pool, guest::addr* texture) {
    return create_texture_on(ref<guest::addr>(kOwnDevice), width, height, levels, usage, format, pool, texture);
}
int32_t create_texture_on(guest::addr device, uint32_t width, uint32_t height, uint32_t levels, uint32_t usage, uint32_t format, uint32_t pool, guest::addr* texture) {
    return call_object(device, CreateTexture, width, height, levels, usage, format, pool, texture, 0u);
}
int32_t create_depth(uint32_t width, uint32_t height, uint32_t format, uint32_t samples, uint32_t quality, uint32_t discard, guest::addr* surface) {
    return call_object(ref<guest::addr>(kOwnDevice), CreateDepthStencilSurface, width, height, format, samples, quality, discard, surface, 0u);
}
int32_t copy_simple_mesh(guest::addr mesh, guest::addr* to) {
    constexpr uint32_t kPlaceNormalColourTexture = 0x152; // D3DFVF
    return call_object(mesh, CloneMesh, 0u, kPlaceNormalColourTexture, ref<guest::addr>(original::kDevice), to);
}
void* lock(guest::addr buffer, uint32_t offset, uint32_t bytes, uint32_t flags) {
    const port::Temporary<guest::addr> room;
    call_object(buffer, Lock, offset, bytes, &*room, flags);
    return guest::ptr(*room);
}
void* lock(guest::addr buffer, uint32_t bytes) { return lock(buffer, 0, bytes); }
void unlock(guest::addr buffer) { call_object(buffer, Unlock); }
Rows lock_level(guest::addr t, uint32_t level) {
    const port::Temporary<Rows> rows;
    call_object(t, LockLevel, level, &*rows, 0u, 0u);
    return *rows;
}
void unlock_level(guest::addr t, uint32_t level) { call_object(t, UnlockLevel, level); }
int32_t create_picture(uint32_t width, uint32_t height, uint32_t levels, uint32_t format, guest::addr* texture) {
    constexpr uint32_t kManaged = 1;
    const port::Temporary<guest::addr> made;
    *made = *texture;
    const int32_t result = call(Method(CreateTexture), width, height, levels, 0u, format, kManaged, &*made, 0u);
    *texture = *made;
    return result;
}
int32_t create_cube_picture(uint32_t edge, uint32_t format, guest::addr* texture) {
    constexpr uint32_t kManaged = 1, kCreateCubeTexture = 25;
    const port::Temporary<guest::addr> made;
    *made = *texture;
    const int32_t result = call(Method(kCreateCubeTexture), edge, 1u, 0u, format, kManaged, &*made, 0u);
    *texture = *made;
    return result;
}
guest::addr bound_texture(uint32_t stage) {
    constexpr uint32_t kGetTexture = 64;
    const port::Temporary<guest::addr> texture;
    call(Method(kGetTexture), stage, &*texture);
    return *texture;
}
guest::addr level_surface(guest::addr texture, uint32_t level) {
    const port::Temporary<guest::addr> surface;
    return call_object(texture, SurfaceOfLevel, level, &*surface) >= 0 ? *surface : 0;
}
guest::addr face_surface(guest::addr cube, uint32_t face) {
    const port::Temporary<guest::addr> surface;
    return call_object(cube, SurfaceOfLevel, face, 0u, &*surface) >= 0 ? *surface : 0;
}
Description describe_surface(guest::addr surface) {
    const port::Temporary<Description> description;
    return call_object(surface, SurfaceDescription, &*description) >= 0 ? *description : Description{};
}
guest::addr back_buffer() {
    enum : uint32_t { GetBackBuffer = 18 };
    const port::Temporary<guest::addr> surface;
    *surface = 0;
    return call_object(ref<guest::addr>(original::kDevice), GetBackBuffer, 0u, 0u, 0u, &*surface) >= 0 ? *surface : 0;
}
guest::addr copy_of_target(guest::addr surface, const Description& d) {
    enum : uint32_t { GetRenderTargetData = 32, CreateOffscreenPlainSurface = 36, kSystemMemory = 2 };
    const guest::addr device = ref<guest::addr>(original::kDevice);
    const port::Temporary<guest::addr> copy;
    *copy = 0;
    if (call_object(device, CreateOffscreenPlainSurface, d.width, d.height, d.format, uint32_t(kSystemMemory), &*copy, 0u) < 0) return 0;
    if (call_object(device, GetRenderTargetData, surface, *copy) >= 0) return *copy;
    release(*copy);
    return 0;
}
Description describe_level(guest::addr texture, uint32_t level) {
    const port::Temporary<Description> description;
    call_object(texture, LevelDescription, level, &*description);
    return *description;
}
uint32_t level_count(guest::addr texture) { return uint32_t(call_object(texture, LevelCount)); }
bool lock_surface(guest::addr surface, Rows* rows) {
    const port::Temporary<Rows> locked;
    if (call_object(surface, LockRows, &*locked, 0u, 0u) < 0) return false;
    *rows = *locked;
    return true;
}
void unlock_surface(guest::addr surface) { call_object(surface, UnlockRows); }
uint32_t add_user(guest::addr object) { return uint32_t(call_object(object, AddRef)); }
uint32_t release(guest::addr object) { return uint32_t(call_object(object, Release)); }

// ---- what is drawn into ----
guest::addr back_buffer() {
    const port::Temporary<guest::addr> surface;
    call(GetBackBuffer, 0u, 0u, 0u, &*surface); // the first swap chain's first one, D3DBACKBUFFER_TYPE_MONO
    return *surface;
}
guest::addr target() {
    const port::Temporary<guest::addr> surface;
    call(GetRenderTarget, 0u, &*surface);
    return *surface;
}
guest::addr depth_target() {
    const port::Temporary<guest::addr> surface;
    return call(GetDepthStencilSurface, &*surface) >= 0 ? *surface : 0;
}
void set_target(guest::addr surface) { call(SetRenderTarget, 0u, surface); }
void stretch(guest::addr from, guest::addr to) {
    constexpr uint32_t kLinear = 2;                     // D3DTEXF_LINEAR
    call(StretchRect, from, 0u, to, 0u, kLinear);
}
void set_depth_target(guest::addr surface) { call(SetDepthStencilSurface, surface); }
guest::addr surface_of(guest::addr picture) {
    constexpr uint32_t kGetSurfaceLevel = 18;
    const port::Temporary<guest::addr> surface;
    call_object(picture, kGetSurfaceLevel, 0u, &*surface);
    return *surface;
}
namespace {
} // namespace
Size size_of(guest::addr picture) {
    constexpr uint32_t kGetLevelDesc = 17;
    const port::Temporary<Description> d;
    call_object(picture, kGetLevelDesc, 0u, &*d);
    return {d->width, d->height};
}
Size size_of_surface(guest::addr surface) {
    constexpr uint32_t kGetDesc = 12;                   // of IDirect3DSurface9
    const port::Temporary<Description> d;
    call_object(surface, kGetDesc, &*d);
    return {d->width, d->height};
}
void set_scissor(const Rectangle& r) {
    const port::Temporary<Rectangle> room;
    *room = r;
    call(SetScissorRect, &*room);
}
bool clear_area(const Rectangle& r, uint32_t targets, uint32_t colour) {
    const port::Temporary<Rectangle> room;
    *room = r;
    return call(Clear, 1u, &*room, targets, colour, 1.0f, 0u) >= 0;
}
bool reset(const void* parameters) { return call(Reset, parameters) >= 0; }

// ---- for the parts of the program that draw without the renderer --------------------------------------------------------------------------
void create_vertex_buffer(uint32_t bytes, uint32_t format, guest::addr* buffer) {
    constexpr uint32_t kManaged = 1;
    call_object(ref<guest::addr>(original::kDevice), CreateVertexBuffer, bytes, 0u, format, kManaged, buffer, 0u);
}
} // namespace xmn::zge::device
