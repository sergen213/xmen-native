// The guest-side setters of fast32.S and the part of them that runs on the host.
#include "d3d9/objects.h"
#include "runtime/internal.h"
#include <atomic>
#include <cstddef>
#include <cstdlib>
#include <cstring>

extern "C" {
#define X(name) extern const uint8_t xmn_fast32_##name[];
X(begin) X(end) X(render_state) X(stage_state) X(sampler_state) X(transform) X(vs_float) X(ps_float) X(texture) X(stream) X(indices) X(declaration) X(vertex_shader) X(pixel_shader)
#undef X
}

namespace xmn::d3d9 {
namespace {
struct Fast { // in guest memory; fast32.S knows the offsets
    uint32_t slow;                           // not 0: every call goes to the host
    std::atomic<uint32_t> dirty;             // Dirty bits, moved into Device::dirty by take_changes()
    std::atomic<uint32_t> any;               // some bit below is set
    std::atomic<uint32_t> texture_bits, stream_bits, object_bits;
    addr render_states, stage_states, sampler_states, transforms, vs_float, ps_float, render_state_dirty, stage_state_dirty;
    std::array<addr, 12> thunks;
    std::array<addr, 16> textures;
    struct { addr buffer; uint32_t offset, stride; } streams[16];
    addr indices, declaration, vs, ps;
};
static_assert(offsetof(Fast, any) == 8 && offsetof(Fast, render_states) == 24 && offsetof(Fast, thunks) == 56 && offsetof(Fast, textures) == 104 && offsetof(Fast, streams) == 168 && offsetof(Fast, indices) == 360);
static_assert(SS_COUNT == 14 && TSS_COUNT == 33 && RS_COUNT == 256);
static_assert(DirtyVsFloat == 2 && DirtyPsFloat == 4 && DirtyParams == 32 && DirtyFixedVertex == 64 && DirtyTextures == 128);
Fast* g_fast = nullptr;
bool g_always_slow = false;

template <class T> T* object_at(addr a) { return object<T>(guest::ptr<ComObject>(a)); }
} // namespace

std::array<addr, 12> make_fast_calls(const std::array<addr, 12>& thunks) {
    const size_t size = size_t(xmn_fast32_end - xmn_fast32_begin); // NOLINT(clang-analyzer-security.PointerSub): both labels stand in one block of fast32.S
    g_fast = new (guest::ptr(guest::alloc(sizeof(Fast)))) Fast{};
    g_fast->thunks = thunks;
    g_always_slow = std::getenv("XMN_TRACE") != nullptr;   // the trace is made of host calls
    g_fast->slow = 1;                                      // until there is a device
    if (guest::direct_mode() != guest::Direct::Off) return thunks; // calls of our code need no shortcut around the segment
    const addr code = guest::alloc_code(size);
    std::memcpy(guest::ptr(code), xmn_fast32_begin, size);
    const uint8_t* const functions[] = {xmn_fast32_render_state, xmn_fast32_stage_state, xmn_fast32_sampler_state, xmn_fast32_transform, xmn_fast32_vs_float, xmn_fast32_ps_float,
        xmn_fast32_texture, xmn_fast32_stream, xmn_fast32_indices, xmn_fast32_declaration, xmn_fast32_vertex_shader, xmn_fast32_pixel_shader};
    std::array<addr, 12> entries{};
    const addr data = guest::to_guest(g_fast);
    for (size_t i = 0; i < entries.size(); ++i) {
        entries[i] = code + addr(functions[i] - xmn_fast32_begin);
        std::memcpy(guest::ptr<uint8_t>(entries[i]) + 1, &data, 4); // the operand of mov $..., %edx
    }
    return entries;
}

void connect_fast_calls(State& s, uint32_t (*render_state_dirty)(uint32_t), uint32_t (*stage_state_dirty)(uint32_t)) {
    Fast& f = *g_fast;
    const auto address = [](const void* p) { return guest::to_guest(p); };
    f.render_states = address(s.rs.data());
    f.stage_states = address(s.tss.data());
    f.sampler_states = address(s.samplers.data());
    f.transforms = address(s.transforms.data());
    f.vs_float = address(s.vs_float.data());
    f.ps_float = address(s.ps_float.data());
    if (!f.render_state_dirty) {
        f.render_state_dirty = guest::alloc(RS_COUNT);
        f.stage_state_dirty = guest::alloc(TSS_COUNT);
        for (uint32_t i = 0; i < RS_COUNT; ++i) guest::ptr<uint8_t>(f.render_state_dirty)[i] = uint8_t(render_state_dirty(i));
        for (uint32_t i = 0; i < TSS_COUNT; ++i) guest::ptr<uint8_t>(f.stage_state_dirty)[i] = uint8_t(stage_state_dirty(i));
    }
    allow_fast_calls(true);
}
void allow_fast_calls(bool on) { g_fast->slow = !on || g_always_slow; }

void take_changes() {
    if (!g_fast) return;
    Fast& f = *g_fast;
    if (f.dirty.load(std::memory_order_relaxed)) g_device->dirty |= f.dirty.exchange(0);
    if (!f.any.load(std::memory_order_relaxed)) return;
    f.any.exchange(0);
    for (uint32_t left = f.texture_bits.exchange(0); left; left &= left - 1) {
        const uint32_t n = uint32_t(std::countr_zero(left));
        bind_texture(n, object_at<Texture>(f.textures[n]));
    }
    for (uint32_t left = f.stream_bits.exchange(0); left; left &= left - 1) {
        const uint32_t n = uint32_t(std::countr_zero(left));
        bind_stream(n, object_at<Buffer>(f.streams[n].buffer), f.streams[n].offset, f.streams[n].stride);
    }
    const uint32_t objects = f.object_bits.exchange(0);
    if (objects & 1) bind_indices(object_at<Buffer>(f.indices));
    if (objects & 2) bind_declaration(object_at<Declaration>(f.declaration));
    if (objects & 4) bind_vertex_shader(object_at<Shader>(f.vs));
    if (objects & 8) bind_pixel_shader(object_at<Shader>(f.ps));
}
} // namespace xmn::d3d9
