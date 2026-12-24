#pragma once
// Calls the Direct3D 9 objects as the game does: on a guest thread, through their vtables, with arguments in guest memory.
#include "d3d9/frame.h"
#include "d3d9/types.h"
#include "runtime/guest.h"
#include <cstring>
#include <functional>
#include <initializer_list>
#include <memory>
#include <span>
#include <vector>

namespace xmn::d3d9::test {
using namespace xmn::guest;

void on_guest(std::function<void()> body);                         // runs it on a new guest thread and waits
uint32_t start_guest(std::function<void()> body);                  // the same without waiting; returns a handle
void join_guest(uint32_t handle);

// Values in guest memory; freed by the destructor.
template <class T> struct Mem {
    addr at;
    explicit Mem(size_t n = 1) : at(alloc(sizeof(T) * n)) {}
    explicit Mem(std::initializer_list<T> v) : Mem(v.size()) { std::copy(v.begin(), v.end(), ptr<T>(at)); }
    explicit Mem(const std::vector<T>& v) : Mem(v.size()) { std::copy(v.begin(), v.end(), ptr<T>(at)); }
    Mem(const Mem&) = delete;
    Mem& operator=(const Mem&) = delete;
    ~Mem() { guest::free(at); }
    T* operator->() const { return ptr<T>(at); }
    T& operator*() const { return *ptr<T>(at); }
    T& operator[](size_t i) const { return ptr<T>(at)[i]; }
    operator uint32_t() const { return at; }
};

struct Com {
    addr o = 0;
    uint32_t operator()(int method, std::initializer_list<uint32_t> args = {}) const;
    operator uint32_t() const { return o; }
    uint32_t add_ref() const { return (*this)(1); }
    uint32_t release() const { return (*this)(2); }
};

enum DeviceMethod {
    QueryInterface, AddRef, Release, TestCooperativeLevel, GetAvailableTextureMem, EvictManagedResources, GetDirect3D, GetDeviceCaps, GetDisplayMode, GetCreationParameters,
    SetCursorProperties, SetCursorPosition, ShowCursor, CreateAdditionalSwapChain, GetSwapChain, GetNumberOfSwapChains, Reset, Present, GetBackBuffer, GetRasterStatus,
    SetDialogBoxMode, SetGammaRamp, GetGammaRamp, CreateTexture, CreateVolumeTexture, CreateCubeTexture, CreateVertexBuffer, CreateIndexBuffer, CreateRenderTarget, CreateDepthStencilSurface,
    UpdateSurface, UpdateTexture, GetRenderTargetData, GetFrontBufferData, StretchRect, ColorFill, CreateOffscreenPlainSurface, SetRenderTarget, GetRenderTarget, SetDepthStencilSurface,
    GetDepthStencilSurface, BeginScene, EndScene, Clear, SetTransform, GetTransform, MultiplyTransform, SetViewport, GetViewport, SetMaterial,
    GetMaterial, SetLight, GetLight, LightEnable, GetLightEnable, SetClipPlane, GetClipPlane, SetRenderState, GetRenderState, CreateStateBlock,
    BeginStateBlock, EndStateBlock, SetClipStatus, GetClipStatus, GetTexture, SetTexture, GetTextureStageState, SetTextureStageState, GetSamplerState, SetSamplerState,
    ValidateDevice, SetPaletteEntries, GetPaletteEntries, SetCurrentTexturePalette, GetCurrentTexturePalette, SetScissorRect, GetScissorRect, SetSoftwareVertexProcessing, GetSoftwareVertexProcessing, SetNPatchMode,
    GetNPatchMode, DrawPrimitive, DrawIndexedPrimitive, DrawPrimitiveUP, DrawIndexedPrimitiveUP, ProcessVertices, CreateVertexDeclaration, SetVertexDeclaration, GetVertexDeclaration, SetFVF,
    GetFVF, CreateVertexShader, SetVertexShader, GetVertexShader, SetVertexShaderConstantF, GetVertexShaderConstantF, SetVertexShaderConstantI, GetVertexShaderConstantI, SetVertexShaderConstantB, GetVertexShaderConstantB,
    SetStreamSource, GetStreamSource, SetStreamSourceFreq, GetStreamSourceFreq, SetIndices, GetIndices, CreatePixelShader, SetPixelShader, GetPixelShader, SetPixelShaderConstantF,
    GetPixelShaderConstantF, SetPixelShaderConstantI, GetPixelShaderConstantI, SetPixelShaderConstantB, GetPixelShaderConstantB, DrawRectPatch, DrawTriPatch, DeletePatch, CreateQuery,
};
static_assert(CreateQuery == 118);
enum { TextureGetLevelCount = 13, TextureGetLevelDesc = 17, TextureGetSurfaceLevel, TextureLockRect, TextureUnlockRect };
enum { SurfaceGetContainer = 11, SurfaceGetDesc, SurfaceLockRect, SurfaceUnlockRect };
enum { BufferLock = 11, BufferUnlock };
enum { BlockCapture = 4, BlockApply };
enum { QueryIssue = 6, QueryGetData };
enum PrimitiveType : uint32_t { PointList = 1, LineList, LineStrip, TriangleList, TriangleStrip, TriangleFan };

// Takes the frames in the place of the render thread. Resources that a frame destroys stay readable until the next clear().
class Recorder final : public FrameSink {
public:
    ~Recorder() override { clear(); }
    void submit(std::unique_ptr<Frame>) override;
    std::unique_ptr<Frame> recycle() override;
    gpu::DeviceInfo device_info() const override { gpu::DeviceInfo i; i.max_samples = 4; return i; }
    void video_mode(uint32_t w, uint32_t h, bool f) override { width = w; height = h; fullscreen = f; }
    void clear();

    std::vector<std::unique_ptr<Frame>> frames;
    std::function<std::vector<std::byte>(const Command&)> read;    // answers ReadTexture; zeros when empty
    bool reuse = false;                                            // hand out the last frame again, as a fast renderer does
    bool answer_queries = true;
    uint32_t width = 0, height = 0;
    bool fullscreen = false;
};

// The device with its recorder. Create it on a guest thread.
struct Game {
    Com d3d, device;
    explicit Game(FrameSink& sink, uint32_t width = 64, uint32_t height = 48, uint32_t depth_format = F_D24S8);
    ~Game();
    uint32_t operator()(int method, std::initializer_list<uint32_t> args = {}) const { return device(method, args); }

    Com make(int method, std::initializer_list<uint32_t> args) const;     // Create...(args, out, 0); fails the test when it does not work
    Com texture(uint32_t w, uint32_t h, uint32_t levels = 1, uint32_t usage = 0, uint32_t format = F_A8R8G8B8, uint32_t pool = POOL_MANAGED) const { return make(CreateTexture, {w, h, levels, usage, format, pool}); }
    Com surface_of(Com texture, uint32_t level = 0) const;
    Com vertices(uint32_t bytes, uint32_t usage = USAGE_WRITEONLY, uint32_t pool = POOL_MANAGED) const { return make(CreateVertexBuffer, {bytes, usage, 0, pool}); }
    Com indices(uint32_t bytes, uint32_t usage = USAGE_WRITEONLY, uint32_t pool = POOL_MANAGED, uint32_t format = F_INDEX16) const { return make(CreateIndexBuffer, {bytes, usage, format, pool}); }
    void present() const { EXPECT_OK((*this)(Present, {0, 0, 0, 0})); }
    static void EXPECT_OK(uint32_t);
};
void write(Com buffer, uint32_t offset, std::span<const std::byte> data, uint32_t flags = 0);
template <class T> void write(Com buffer, uint32_t offset, const std::vector<T>& v, uint32_t flags = 0) { write(buffer, offset, std::as_bytes(std::span(v)), flags); }
uint32_t bits(float);

// The vertices a recorded draw reads from stream slot 0, resolved through its indices and offsets as a renderer does.
// Works for streams in Frame::data; `T` is the vertex.
template <class T> std::vector<T> fetched(const Frame& f, const Draw& d, uint32_t stride = sizeof(T)) {
    std::vector<T> out;
    for (uint32_t i = 0; i < d.count; ++i) {
        int64_t n = d.first + i;
        if (d.indexed) {
            const std::byte* at = f.data.data() + d.indices.offset + (d.first + i) * (d.index32 ? 4 : 2);
            uint32_t v = 0;
            std::memcpy(&v, at, d.index32 ? 4 : 2);
            n = int64_t(v) + d.base_vertex;
        }
        const int64_t at = int64_t(d.streams[0].offset) + n * stride;
        T v{};
        if (at >= 0 && size_t(at) + sizeof(T) <= f.data.size()) std::memcpy(&v, f.data.data() + at, sizeof(T));
        out.push_back(v);
    }
    return out;
}
} // namespace xmn::d3d9::test
