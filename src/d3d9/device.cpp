// IDirect3D9 and IDirect3DDevice9.
#include "d3d9/objects.h"
#include "win32/internal.h"
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstring>

namespace xmn::d3d9 {
namespace {
addr g_d3d_vtable = 0, g_device_vtable = 0;
Device& dev() { return *g_device; }
uint32_t bits(float v) { return std::bit_cast<uint32_t>(v); }

// ---- defaults -----------------------------------------------------------------------------------------------------------
void default_render_states(std::array<uint32_t, RS_COUNT>& rs, bool has_depth) {
    rs.fill(0);
    const std::pair<uint32_t, uint32_t> v[] = {
        {RS_ZENABLE, has_depth}, {RS_FILLMODE, 3}, {RS_SHADEMODE, 2}, {RS_ZWRITEENABLE, 1}, {16, 1}, {RS_SRCBLEND, 2}, {RS_DESTBLEND, 1}, {RS_CULLMODE, 3}, {RS_ZFUNC, 4}, {RS_ALPHAFUNC, 8},
        {RS_FOGEND, bits(1)}, {RS_FOGDENSITY, bits(1)}, {RS_STENCILFAIL, 1}, {RS_STENCILZFAIL, 1}, {RS_STENCILPASS, 1}, {RS_STENCILFUNC, 8}, {RS_STENCILMASK, ~0u}, {RS_STENCILWRITEMASK, ~0u}, {RS_TEXTUREFACTOR, ~0u},
        {RS_CLIPPING, 1}, {RS_LIGHTING, 1}, {RS_COLORVERTEX, 1}, {RS_LOCALVIEWER, 1}, {RS_DIFFUSEMATERIALSOURCE, 1}, {RS_SPECULARMATERIALSOURCE, 2}, {RS_POINTSIZE, bits(1)}, {RS_POINTSIZE_MIN, bits(1)}, {RS_POINTSCALE_A, bits(1)},
        {RS_MULTISAMPLEANTIALIAS, 1}, {RS_MULTISAMPLEMASK, ~0u}, {RS_POINTSIZE_MAX, bits(256)}, {RS_COLORWRITEENABLE, 15}, {RS_BLENDOP, 1}, {172, 3}, {173, 1}, {178, bits(1)}, {179, bits(1)}, {183, bits(1)},
        {RS_CCW_STENCILFAIL, 1}, {RS_CCW_STENCILZFAIL, 1}, {RS_CCW_STENCILPASS, 1}, {RS_CCW_STENCILFUNC, 8}, {RS_COLORWRITEENABLE1, 15}, {RS_COLORWRITEENABLE2, 15}, {RS_COLORWRITEENABLE3, 15}, {RS_BLENDFACTOR, ~0u},
        {RS_SRCBLENDALPHA, 2}, {RS_DESTBLENDALPHA, 1}, {RS_BLENDOPALPHA, 1}};
    for (auto [i, x] : v) rs[i] = x;
}
} // namespace

Light default_light() { Light d{}; d.type = 3; d.diffuse[0] = d.diffuse[1] = d.diffuse[2] = 1; d.direction[2] = 1; return d; }

void release_state(State& s) {
    for (auto& t : s.textures) assign(t, static_cast<Texture*>(nullptr));
    for (auto& t : s.streams) assign(t.buffer, static_cast<Buffer*>(nullptr));
    assign(s.indices, static_cast<Buffer*>(nullptr));
    assign(s.declaration, static_cast<Declaration*>(nullptr));
    assign(s.vs, static_cast<Shader*>(nullptr));
    assign(s.ps, static_cast<Shader*>(nullptr));
}
void reset_state(State& s) {
    release_state(s);
    std::destroy_at(&s);                             // in place: it is too large for a temporary
    std::construct_at(&s);
    default_render_states(s.rs, g_device->auto_depth != nullptr);
    for (uint32_t i = 0; i < 8; ++i) {
        auto& t = s.tss[i];
        t.fill(0);
        t[TSS_COLOROP] = i ? 1 : 4; t[TSS_COLORARG1] = 2; t[TSS_COLORARG2] = 1; t[TSS_ALPHAOP] = i ? 1 : 2; t[TSS_ALPHAARG1] = 2; t[TSS_ALPHAARG2] = 1;
        t[TSS_TEXCOORDINDEX] = i; t[TSS_COLORARG0] = 1; t[TSS_ALPHAARG0] = 1; t[TSS_RESULTARG] = 1;
    }
    for (auto& t : s.samplers) { t.fill(0); t[SS_ADDRESSU] = t[SS_ADDRESSV] = t[SS_ADDRESSW] = 1; t[SS_MAGFILTER] = t[SS_MINFILTER] = 1; t[SS_MAXANISOTROPY] = 1; }
    s.viewport = {0, 0, g_device->present.width, g_device->present.height, 0, 1};
    s.scissor = {0, 0, int32_t(g_device->present.width), int32_t(g_device->present.height)};
}

namespace {
// ---- swap chain and life of the device --------------------------------------------------------------------------------------
void make_back_buffers() {
    Device& d = dev();
    const uint32_t samples = std::max<uint32_t>(d.present.multisample > 1 ? d.present.multisample : 1, uint32_t(std::max(g_options.multisample, 1)));
    Surface* color = make_surface(d.present.width, d.present.height, d.present.format, USAGE_RENDERTARGET, POOL_DEFAULT, samples, true);
    color->com->refs = 0;
    assign(d.back_buffer, color);
    Surface* depth = nullptr;
    if (d.present.auto_depth) {
        depth = make_surface(d.present.width, d.present.height, d.present.depth_format, USAGE_DEPTHSTENCIL, POOL_DEFAULT, samples);
        if (depth) depth->com->refs = 0;
    }
    assign(d.auto_depth, depth);
    for (auto& t : d.targets) assign(t, static_cast<Surface*>(nullptr));
    assign(d.targets[0], d.back_buffer);
    assign(d.depth, d.auto_depth);
    d.targets_index = kNone;
}
uint32_t fix_present(PresentParameters& p) {
    int w, h;
    win32::guest_screen(w, h);
    if (!p.width) p.width = uint32_t(w);
    if (!p.height) p.height = uint32_t(h);
    if (!p.format) p.format = F_X8R8G8B8;
    if (!p.count) p.count = 1;
    if (!format_info(p.format) || (p.auto_depth && !format_info(p.depth_format))) return D3DERR_INVALIDCALL;
    log::info(Cat::Direct3D, "back buffer {}x{} format {}, depth format {}, samples {}, {}, interval {:#x}", p.width, p.height, p.format, p.auto_depth ? p.depth_format : 0, p.multisample, p.windowed ? "windowed" : "full screen", p.interval);
    return D3D_OK;
}
void set_single_precision() { if (!(dev().create_flags & 2)) guest::set_x87_control(0x7f); } // D3DCREATE_FPU_PRESERVE

void stop_recording() { delete std::exchange(dev().recording, nullptr); allow_fast_calls(true); }

uint32_t d_Release(ComObject* c) {
    Lock l(g_lock);
    const uint32_t n = c->refs ? --c->refs : 0;
    if (!n) { log::info(Cat::Direct3D, "the game released the device"); stop_recording(); release_state(dev().state); submit(false); }
    return n;                                        // the host object stays: late releases of resources still need it
}
uint32_t d_QueryInterface(ComObject* c, const uint32_t* iid, addr* out) {
    if (iid[0] != 0 && iid[0] != 0xd0223b96) { *out = 0; return E_NOINTERFACE; }
    *out = guest::to_guest(c); device_add_ref(c);
    return D3D_OK;
}
uint32_t TestCooperativeLevel(ComObject*) { return D3D_OK; }
uint32_t GetAvailableTextureMem(ComObject*) { return 512u << 20; }
uint32_t EvictManagedResources(ComObject*) { return D3D_OK; }
uint32_t GetDirect3D(ComObject*, addr* out);
uint32_t GetDeviceCaps(ComObject*, uint32_t* caps) { fill_caps(caps); return D3D_OK; }
uint32_t GetDisplayMode(ComObject*, uint32_t, DisplayMode* m) { *m = {dev().present.width, dev().present.height, uint32_t(win32::g_options.refresh_rate), F_X8R8G8B8}; return D3D_OK; }
uint32_t GetCreationParameters(ComObject*, uint32_t* p) { p[0] = 0; p[1] = 1; p[2] = dev().present.window; p[3] = dev().create_flags; return D3D_OK; }
uint32_t SetCursorProperties(ComObject*, uint32_t, uint32_t, ComObject*) { return D3D_OK; }
void SetCursorPosition(ComObject*, int32_t x, int32_t y, uint32_t) { win32::g_host->warp_mouse(x, y); }
uint32_t ShowCursor(ComObject*, uint32_t show) { static uint32_t shown = 0; return std::exchange(shown, show); }
uint32_t CreateAdditionalSwapChain(ComObject*, PresentParameters*, addr* out) { *out = 0; return D3DERR_INVALIDCALL; }
uint32_t GetSwapChain(ComObject*, uint32_t i, addr* out) {
    Lock l(g_lock);
    *out = 0;
    if (i) return D3DERR_INVALIDCALL;
    ++dev().swap_chain->com->refs;
    *out = dev().swap_chain->guest();
    return D3D_OK;
}
uint32_t GetNumberOfSwapChains(ComObject*) { return 1; }
uint32_t Reset(ComObject*, PresentParameters* p) {
    Lock l(g_lock);
    if (const uint32_t hr = fix_present(*p)) return hr;
    Device& d = dev();
    d.present = *p;
    stop_recording();
    make_back_buffers();
    reset_state(d.state);
    d.dirty = DirtyAll;
    d.in_scene = false;
    submit(false);
    set_single_precision();
    if (g_sink) g_sink->video_mode(p->width, p->height, !p->windowed);
    win32::set_guest_window(int(p->width), int(p->height));
    return D3D_OK;
}
uint32_t Present(ComObject*, const Rect*, const Rect*, uint32_t, uint32_t) { Lock l(g_lock); submit(true); return D3D_OK; }
uint32_t back_buffer(addr* out) { ++dev().back_buffer->com->refs; *out = dev().back_buffer->guest(); return D3D_OK; }
uint32_t GetBackBuffer(ComObject*, uint32_t chain, uint32_t i, uint32_t, addr* out) { Lock l(g_lock); *out = 0; return chain || i >= std::max(dev().present.count, 1u) ? D3DERR_INVALIDCALL : back_buffer(out); }
uint32_t GetRasterStatus(ComObject*, uint32_t, uint32_t* s) { s[0] = 1; s[1] = 0; return D3D_OK; }
uint32_t SetDialogBoxMode(ComObject*, uint32_t) { return D3D_OK; }
void identity_ramp(uint16_t* r) { for (int c = 0; c < 3; ++c) for (int i = 0; i < 256; ++i) r[c * 256 + i] = uint16_t(i * 257); }
void SetGammaRamp(ComObject*, uint32_t, uint32_t, const uint16_t* r) {
    Lock l(g_lock);
    std::array<uint16_t, 768> same;
    identity_ramp(same.data());
    std::copy_n(r, 768, dev().gamma.begin());
    // Programs also write 8-bit values shifted up, which is the identity as well.
    dev().has_gamma = !std::ranges::equal(dev().gamma, same, [](uint16_t a, uint16_t b) { return a >> 8 == b >> 8; });
}
void GetGammaRamp(ComObject*, uint32_t, uint16_t* r) { Lock l(g_lock); if (dev().has_gamma) std::ranges::copy(dev().gamma, r); else identity_ramp(r); }

// ---- creation --------------------------------------------------------------------------------------------------------------------
uint32_t made(addr object, addr* out) { *out = object; return object ? D3D_OK : D3DERR_INVALIDCALL; }
uint32_t CreateTexture(ComObject*, uint32_t w, uint32_t h, uint32_t levels, uint32_t usage, uint32_t format, uint32_t pool, addr* out, uint32_t) { Lock l(g_lock); uint32_t hr; *out = make_texture(RTYPE_TEXTURE, w, h, 1, levels, usage, format, pool, hr); return hr; }
uint32_t CreateVolumeTexture(ComObject*, uint32_t w, uint32_t h, uint32_t d, uint32_t levels, uint32_t usage, uint32_t format, uint32_t pool, addr* out, uint32_t) { Lock l(g_lock); uint32_t hr; *out = make_texture(RTYPE_VOLUMETEXTURE, w, h, d, levels, usage, format, pool, hr); return hr; }
uint32_t CreateCubeTexture(ComObject*, uint32_t n, uint32_t levels, uint32_t usage, uint32_t format, uint32_t pool, addr* out, uint32_t) { Lock l(g_lock); uint32_t hr; *out = make_texture(RTYPE_CUBETEXTURE, n, n, 1, levels, usage, format, pool, hr); return hr; }
uint32_t CreateVertexBuffer(ComObject*, uint32_t n, uint32_t usage, uint32_t fvf, uint32_t pool, addr* out, uint32_t) { Lock l(g_lock); *out = 0; if (!n) return D3DERR_INVALIDCALL; auto* b = new Buffer(false, n, usage, fvf, pool); return made(b->guest(), out); }
uint32_t CreateIndexBuffer(ComObject*, uint32_t n, uint32_t usage, uint32_t format, uint32_t pool, addr* out, uint32_t) {
    Lock l(g_lock);
    *out = 0;
    if (!n || (format != F_INDEX16 && format != F_INDEX32)) return D3DERR_INVALIDCALL;
    return made((new Buffer(true, n, usage, format, pool))->guest(), out);
}
uint32_t sample_count(uint32_t w, uint32_t h, uint32_t asked) { // surfaces that go together with the back buffer follow a forced sample count
    const Device& d = dev();
    return w == d.present.width && h == d.present.height && g_options.multisample > 1 ? uint32_t(g_options.multisample) : std::max(asked, 1u);
}
uint32_t new_surface(uint32_t w, uint32_t h, uint32_t format, uint32_t usage, uint32_t pool, uint32_t samples, addr* out) { Surface* s = make_surface(w, h, format, usage, pool, samples); return made(s ? s->guest() : 0, out); }
uint32_t CreateRenderTarget(ComObject*, uint32_t w, uint32_t h, uint32_t format, uint32_t samples, uint32_t, uint32_t, addr* out, uint32_t) {
    Lock l(g_lock);
    const FormatInfo* f = format_info(format);
    if (!f || !f->renderable) { *out = 0; return D3DERR_INVALIDCALL; }
    return new_surface(w, h, format, USAGE_RENDERTARGET, POOL_DEFAULT, sample_count(w, h, samples), out);
}
uint32_t CreateDepthStencilSurface(ComObject*, uint32_t w, uint32_t h, uint32_t format, uint32_t samples, uint32_t, uint32_t, addr* out, uint32_t) {
    Lock l(g_lock);
    const FormatInfo* f = format_info(format);
    if (!f || !f->depth) { *out = 0; return D3DERR_INVALIDCALL; }
    return new_surface(w, h, format, USAGE_DEPTHSTENCIL, POOL_DEFAULT, sample_count(w, h, samples), out);
}
uint32_t CreateOffscreenPlainSurface(ComObject*, uint32_t w, uint32_t h, uint32_t format, uint32_t pool, addr* out, uint32_t) { Lock l(g_lock); return new_surface(w, h, format, 0, pool, 1, out); }

// ---- copies ----------------------------------------------------------------------------------------------------------------------------
bool inside(const Rect& r, const SubResource& s, uint32_t block = 1) { // whole blocks may stick out of small levels
    return r.left >= 0 && r.top >= 0 && r.left < r.right && r.top < r.bottom && uint32_t(r.right) <= (s.width + block - 1) / block * block && uint32_t(r.bottom) <= (s.height + block - 1) / block * block;
}
uint32_t UpdateSurface(ComObject*, ComObject* from, const Rect* r, ComObject* to, const Point* p) {
    Lock l(g_lock);
    auto *a = object<Surface>(from), *b = object<Surface>(to);
    if (!a || !b || a->texture->format.d3d != b->texture->format.d3d || a->texture->pool != POOL_SYSTEMMEM || b->texture->pool != POOL_DEFAULT) return D3DERR_INVALIDCALL;
    SubResource &s = a->sub(), &t = b->sub();
    const Rect src = r ? *r : Rect{0, 0, int32_t(s.width), int32_t(s.height)};
    const Point at = p ? *p : Point{0, 0};
    const FormatInfo& f = a->texture->format;
    if (!inside(src, s, f.compressed ? 4 : 1) || at.x < 0 || at.y < 0 || uint32_t(at.x) >= t.width || uint32_t(at.y) >= t.height) return D3DERR_INVALIDCALL;
    if (f.compressed && ((src.left | src.top | at.x | at.y) & 3)) return D3DERR_INVALIDCALL;
    // Shift the source so that both rectangles have the same origin, which is what upload() expects.
    const uint32_t bx = f.compressed ? uint32_t(src.left) / 4 * f.bytes : uint32_t(src.left) * f.bytes, by = f.compressed ? uint32_t(src.top) / 4 : uint32_t(src.top);
    const uint32_t tx = f.compressed ? uint32_t(at.x) / 4 * f.bytes : uint32_t(at.x) * f.bytes, ty = f.compressed ? uint32_t(at.y) / 4 : uint32_t(at.y);
    const addr memory = a->texture->memory(s) + by * s.layout.pitch + bx - ty * s.layout.pitch - tx;
    const Box box{uint32_t(at.x), uint32_t(at.y), std::min(uint32_t(at.x + src.right - src.left), t.width), std::min(uint32_t(at.y + src.bottom - src.top), t.height), 0, 1};
    upload(*b->texture, b->level, b->layer, box, memory, s.layout, f);
    return D3D_OK;
}
uint32_t UpdateTexture(ComObject*, ComObject* from, ComObject* to) {
    Lock l(g_lock);
    auto *a = object<Texture>(from), *b = object<Texture>(to);
    if (!a || !b || a->type != b->type || a->format.d3d != b->format.d3d || a->pool != POOL_SYSTEMMEM || b->pool != POOL_DEFAULT) return D3DERR_INVALIDCALL;
    uint32_t skip = 0;                                        // the source may have more detailed levels than the target
    while (skip + 1 < a->levels && (a->sub(skip, 0).width > b->width || a->sub(skip, 0).height > b->height)) ++skip;
    for (uint32_t f = 0; f < b->layers; ++f) for (uint32_t i = 0; i < b->levels && i + skip < a->levels; ++i) {
        SubResource& s = a->sub(i + skip, f);
        if (s.memory) upload(*b, i, f, {0, 0, s.width, s.height, 0, s.depth}, s.memory, s.layout, a->format);
    }
    return D3D_OK;
}
uint32_t GetRenderTargetData(ComObject*, ComObject* from, ComObject* to) {
    Lock l(g_lock);
    auto *a = object<Surface>(from), *b = object<Surface>(to);
    if (!a || !b || b->texture->pool != POOL_SYSTEMMEM) return D3DERR_INVALIDCALL;
    return read_back(*a->texture, a->level, a->layer, *b->texture, b->level, b->layer) ? D3D_OK : D3DERR_INVALIDCALL;
}
uint32_t GetFrontBufferData(ComObject*, uint32_t, ComObject* to) {
    Lock l(g_lock);
    auto* b = object<Surface>(to);
    return b && read_back(*dev().back_buffer->texture, 0, 0, *b->texture, b->level, b->layer) ? D3D_OK : D3DERR_INVALIDCALL;
}
void changed_by_gpu(Surface& s) {
    s.sub().gpu_newer = true;
    render_target_done(*s.texture);
}
uint32_t StretchRect(ComObject*, ComObject* from, const Rect* r, ComObject* to, const Rect* q, uint32_t filter) {
    Lock l(g_lock);
    auto *a = object<Surface>(from), *b = object<Surface>(to);
    if (!a || !b || !a->texture->resource || !b->texture->resource) return D3DERR_INVALIDCALL;
    const auto region = [](Surface& s, const Rect* v) {
        const SubResource& u = s.sub();
        const Rect x = v ? *v : Rect{0, 0, int32_t(u.width), int32_t(u.height)};
        return inside(x, u) ? gpu::Region{s.level, s.layer, uint32_t(x.left), uint32_t(x.top), 0, uint32_t(x.right - x.left), uint32_t(x.bottom - x.top), 1} : gpu::Region{};
    };
    const gpu::Region source = region(*a, r), destination = region(*b, q);
    if (!source.width || !destination.width || a == b) return D3DERR_INVALIDCALL;
    Command& c = add(CommandType::StretchRect);
    c.source = a->texture->resource; c.texture = b->texture->resource;
    c.source_region = source; c.region = destination;
    c.flags = filter >= 2;
    changed_by_gpu(*b);
    return D3D_OK;
}
uint32_t ColorFill(ComObject*, ComObject* to, const Rect* r, uint32_t argb) {
    Lock l(g_lock);
    auto* s = object<Surface>(to);
    if (!s || !s->texture->resource) return D3DERR_INVALIDCALL;
    const Rect x = r ? *r : Rect{0, 0, int32_t(s->sub().width), int32_t(s->sub().height)};
    if (!inside(x, s->sub())) return D3DERR_INVALIDCALL;
    Command& c = add(CommandType::ColorFill);
    c.texture = s->texture->resource;
    c.region = {s->level, s->layer, uint32_t(x.left), uint32_t(x.top), 0, uint32_t(x.right - x.left), uint32_t(x.bottom - x.top), 1};
    c.color = {float(argb >> 16 & 255) / 255, float(argb >> 8 & 255) / 255, float(argb & 255) / 255, float(argb >> 24) / 255};
    changed_by_gpu(*s);
    return D3D_OK;
}

// ---- targets and scenes ------------------------------------------------------------------------------------------------------------------
uint32_t SetRenderTarget(ComObject*, uint32_t i, ComObject* c) {
    Lock l(g_lock);
    Device& d = dev();
    auto* s = object<Surface>(c);
    if (i >= 4 || (!i && !s) || (s && !(s->texture->usage & USAGE_RENDERTARGET))) return D3DERR_INVALIDCALL;
    if (d.targets[i] != s) {
        if (d.targets[i]) render_target_done(*d.targets[i]->texture);
        assign(d.targets[i], s);
        d.targets_index = kNone;
        d.dirty |= DirtyPipeline;
    }
    if (!i) { // resets viewport and scissor to the whole target
        d.state.viewport = {0, 0, s->sub().width, s->sub().height, 0, 1};
        d.state.scissor = {0, 0, int32_t(s->sub().width), int32_t(s->sub().height)};
        d.dirty |= DirtyParams;
    }
    return D3D_OK;
}
uint32_t GetRenderTarget(ComObject*, uint32_t i, addr* out) {
    Lock l(g_lock);
    *out = 0;
    if (i >= 4) return D3DERR_INVALIDCALL;
    Surface* s = dev().targets[i];
    if (!s) return D3DERR_NOTFOUND;
    obj_add_ref(s->com); *out = s->guest();
    return D3D_OK;
}
uint32_t SetDepthStencilSurface(ComObject*, ComObject* c) {
    Lock l(g_lock);
    Device& d = dev();
    auto* s = object<Surface>(c);
    if (s && !(s->texture->usage & USAGE_DEPTHSTENCIL)) return D3DERR_INVALIDCALL;
    if (d.depth != s) { assign(d.depth, s); d.targets_index = kNone; d.dirty |= DirtyPipeline; }
    return D3D_OK;
}
uint32_t GetDepthStencilSurface(ComObject*, addr* out) {
    Lock l(g_lock);
    Surface* s = dev().depth;
    *out = 0;
    if (!s) return D3DERR_NOTFOUND;
    obj_add_ref(s->com); *out = s->guest();
    return D3D_OK;
}
uint32_t BeginScene(ComObject*) { Lock l(g_lock); if (dev().in_scene) return D3DERR_INVALIDCALL; dev().in_scene = true; return D3D_OK; }
uint32_t EndScene(ComObject*) { Lock l(g_lock); if (!dev().in_scene) return D3DERR_INVALIDCALL; dev().in_scene = false; return D3D_OK; }
uint32_t Clear(ComObject*, uint32_t n, const Rect* rects, uint32_t flags, uint32_t color, float z, uint32_t stencil) { Lock l(g_lock); return clear(rects ? n : 0, rects, flags, color, z, stencil); }

// ---- state setters. While a state block is recorded they go there and not to the device. ----------------------------------------------------
State& target() { return dev().recording ? dev().recording->state : dev().state; }
StateMask* recorded() { return dev().recording ? &dev().recording->mask : nullptr; }
void touch(uint32_t what) { if (!dev().recording) dev().dirty |= what; }

uint32_t dirty_of(uint32_t rs) {
    switch (rs) {
    case RS_ALPHAREF: case RS_FOGCOLOR: case RS_FOGSTART: case RS_FOGEND: case RS_FOGDENSITY: case RS_TEXTUREFACTOR: return DirtyParams | (rs >= RS_FOGSTART && rs <= RS_FOGDENSITY ? uint32_t(DirtyFixedVertex) : 0u);
    case RS_ALPHATESTENABLE: case RS_ALPHAFUNC: case RS_FOGENABLE: case RS_FOGTABLEMODE: case RS_CLIPPLANEENABLE: case RS_FOGVERTEXMODE: return DirtyParams | DirtyPipeline;
    case RS_POINTSIZE: return DirtyParams | DirtyFixedVertex;
    case RS_AMBIENT: case RS_POINTSIZE_MIN: case RS_POINTSIZE_MAX: case RS_POINTSCALE_A: case RS_POINTSCALE_B: case RS_POINTSCALE_C: case RS_POINTSCALEENABLE: return DirtyFixedVertex;
    case RS_LIGHTING: return DirtyFixedVertex | DirtyPipeline;
    case RS_STENCILREF: case RS_BLENDFACTOR: case RS_DEPTHBIAS: case RS_SLOPESCALEDEPTHBIAS: case RS_SCISSORTESTENABLE: return 0; // copied into every draw
    default: return DirtyPipeline;
    }
}
uint32_t SetRenderState(ComObject*, uint32_t i, uint32_t v) {
    Lock l(g_lock);
    if (i >= RS_COUNT) return D3DERR_INVALIDCALL;
    if (auto* m = recorded()) m->rs.set(i);
    uint32_t& s = target().rs[i];
    if (s != v) { s = v; touch(dirty_of(i)); }
    return D3D_OK;
}
uint32_t GetRenderState(ComObject*, uint32_t i, uint32_t* v) { Lock l(g_lock); if (i >= RS_COUNT) return D3DERR_INVALIDCALL; *v = dev().state.rs[i]; return D3D_OK; }
uint32_t dirty_of_stage(uint32_t i) { return (i >= TSS_BUMPENVMAT00 && i <= TSS_BUMPENVMAT11) || i == TSS_BUMPENVLSCALE || i == TSS_BUMPENVLOFFSET || i == TSS_CONSTANT ? DirtyParams : DirtyPipeline; }
uint32_t SetTextureStageState(ComObject*, uint32_t stage, uint32_t i, uint32_t v) {
    Lock l(g_lock);
    if (stage >= 8 || i >= TSS_COUNT) return D3DERR_INVALIDCALL;
    if (auto* m = recorded()) m->tss[stage].set(i);
    uint32_t& s = target().tss[stage][i];
    if (s != v) { s = v; touch(dirty_of_stage(i)); }
    return D3D_OK;
}
uint32_t GetTextureStageState(ComObject*, uint32_t stage, uint32_t i, uint32_t* v) { Lock l(g_lock); if (stage >= 8 || i >= TSS_COUNT) return D3DERR_INVALIDCALL; *v = dev().state.tss[stage][i]; return D3D_OK; }
int sampler_slot(uint32_t s) { return s < 16 ? int(s) : s >= 257 && s < 261 ? int(s - 257 + 16) : -1; }  // D3DVERTEXTEXTURESAMPLER0 = 257
uint32_t SetSamplerState(ComObject*, uint32_t sampler, uint32_t i, uint32_t v) {
    Lock l(g_lock);
    const int n = sampler_slot(sampler);
    if (n < 0 || i >= SS_COUNT) return D3DERR_INVALIDCALL;
    if (auto* m = recorded()) m->samplers[size_t(n)].set(i);
    uint32_t& s = target().samplers[size_t(n)][i];
    if (s != v) { s = v; touch(DirtyTextures); }
    return D3D_OK;
}
uint32_t GetSamplerState(ComObject*, uint32_t sampler, uint32_t i, uint32_t* v) { Lock l(g_lock); const int n = sampler_slot(sampler); if (n < 0 || i >= SS_COUNT) return D3DERR_INVALIDCALL; *v = dev().state.samplers[size_t(n)][i]; return D3D_OK; }
uint32_t SetTexture(ComObject*, uint32_t sampler, ComObject* c) {
    Lock l(g_lock);
    const int n = sampler_slot(sampler);
    if (n < 0) return D3DERR_INVALIDCALL;
    bind_texture(uint32_t(n), object<Texture>(c));
    return D3D_OK;
}
uint32_t GetTexture(ComObject*, uint32_t sampler, addr* out) {
    Lock l(g_lock);
    const int n = sampler_slot(sampler);
    *out = 0;
    if (n < 0) return D3DERR_INVALIDCALL;
    if (Texture* t = dev().state.textures[size_t(n)]) { obj_add_ref(t->com); *out = t->guest(); }
    return D3D_OK;
}
void put_transform(uint32_t which, const Matrix& m) {
    if (auto* r = recorded()) r->transforms.set(which);
    target().transforms[which] = m;
    touch(DirtyFixedVertex | (which == TS_PROJECTION || which == TS_VIEW ? uint32_t(DirtyParams) : 0u));
}
uint32_t SetTransform(ComObject*, uint32_t which, const Matrix* m) { Lock l(g_lock); if (which >= 512) return D3DERR_INVALIDCALL; put_transform(which, *m); return D3D_OK; }
uint32_t GetTransform(ComObject*, uint32_t which, Matrix* m) {
    Lock l(g_lock);
    if (which >= 512) return D3DERR_INVALIDCALL;
    *m = dev().state.transforms[which];
    return D3D_OK;
}
uint32_t MultiplyTransform(ComObject* c, uint32_t which, const Matrix* m) {
    Lock l(g_lock);
    Matrix have, r;
    if (const uint32_t hr = GetTransform(c, which, &have)) return hr;
    for (int i = 0; i < 4; ++i) for (int j = 0; j < 4; ++j) { r.m[i][j] = 0; for (int k = 0; k < 4; ++k) r.m[i][j] += m->m[i][k] * have.m[k][j]; }
    put_transform(which, r);
    return D3D_OK;
}
uint32_t SetViewport(ComObject*, const Viewport* v) {
    Lock l(g_lock);
    if (auto* m = recorded()) m->viewport = true;
    if (std::memcmp(&target().viewport, v, sizeof *v) != 0) { target().viewport = *v; touch(DirtyParams); }
    return D3D_OK;
}
uint32_t GetViewport(ComObject*, Viewport* v) { Lock l(g_lock); *v = dev().state.viewport; return D3D_OK; }
uint32_t SetScissorRect(ComObject*, const Rect* r) { Lock l(g_lock); if (auto* m = recorded()) m->scissor = true; target().scissor = *r; return D3D_OK; }
uint32_t GetScissorRect(ComObject*, Rect* r) { Lock l(g_lock); *r = dev().state.scissor; return D3D_OK; }
uint32_t SetMaterial(ComObject*, const Material* m) { Lock l(g_lock); if (auto* r = recorded()) r->material = true; target().material = *m; touch(DirtyFixedVertex); return D3D_OK; }
uint32_t GetMaterial(ComObject*, Material* m) { Lock l(g_lock); *m = dev().state.material; return D3D_OK; }
uint32_t SetLight(ComObject*, uint32_t i, const Light* v) { Lock l(g_lock); if (auto* r = recorded()) r->lights[i] = true; target().lights[i] = *v; touch(DirtyFixedVertex | DirtyPipeline); return D3D_OK; }
uint32_t GetLight(ComObject*, uint32_t i, Light* v) { Lock l(g_lock); const auto it = dev().state.lights.find(i); if (it == dev().state.lights.end()) return D3DERR_INVALIDCALL; *v = it->second; return D3D_OK; }
uint32_t LightEnable(ComObject*, uint32_t i, uint32_t on) {
    Lock l(g_lock);
    if (auto* r = recorded()) r->light_enabled[i] = true;
    State& s = target();
    if (on) s.lights.try_emplace(i, default_light());
    s.light_enabled[i] = on != 0;
    touch(DirtyFixedVertex | DirtyPipeline);
    return D3D_OK;
}
uint32_t GetLightEnable(ComObject*, uint32_t i, uint32_t* on) { Lock l(g_lock); const auto it = dev().state.light_enabled.find(i); if (it == dev().state.light_enabled.end()) return D3DERR_INVALIDCALL; *on = it->second ? 128 : 0; return D3D_OK; }
uint32_t SetClipPlane(ComObject*, uint32_t i, const float* p) { Lock l(g_lock); if (i >= 6) return D3DERR_INVALIDCALL; if (auto* m = recorded()) m->clip_planes |= uint8_t(1u << i); std::memcpy(target().clip_planes[i].data(), p, 16); touch(DirtyParams); return D3D_OK; }
uint32_t GetClipPlane(ComObject*, uint32_t i, float* p) { Lock l(g_lock); if (i >= 6) return D3DERR_INVALIDCALL; std::memcpy(p, dev().state.clip_planes[i].data(), 16); return D3D_OK; }
uint32_t SetClipStatus(ComObject*, const Clip*) { return D3D_OK; }
uint32_t GetClipStatus(ComObject*, Clip* c) { *c = {}; return D3D_OK; }
uint32_t ValidateDevice(ComObject*, uint32_t* passes) { *passes = 1; return D3D_OK; }
uint32_t SetPaletteEntries(ComObject*, uint32_t, const uint32_t* p) { std::copy_n(p, 256, dev().palette.begin()); return D3D_OK; }
uint32_t GetPaletteEntries(ComObject*, uint32_t, uint32_t* p) { std::ranges::copy(dev().palette, p); return D3D_OK; }
uint32_t SetCurrentTexturePalette(ComObject*, uint32_t) { return D3D_OK; }
uint32_t GetCurrentTexturePalette(ComObject*, uint32_t* p) { *p = 0; return D3D_OK; }
uint32_t SetSoftwareVertexProcessing(ComObject*, uint32_t) { return D3D_OK; }
uint32_t GetSoftwareVertexProcessing(ComObject*) { return 0; }
uint32_t SetNPatchMode(ComObject*, float) { return D3D_OK; }
void GetNPatchMode(guest::Call& c) { log::warn(Cat::Direct3D, "GetNPatchMode is not supported"); c.r.eax = 0; } // would have to return its float on the x87 stack

// ---- drawing -------------------------------------------------------------------------------------------------------------------------------
uint32_t DrawPrimitive(ComObject*, uint32_t type, uint32_t start, uint32_t n) { Lock l(g_lock); return draw_primitive(type, start, n); }
uint32_t DrawIndexedPrimitive(ComObject*, uint32_t type, int32_t base, uint32_t min, uint32_t vertices, uint32_t start, uint32_t n) { Lock l(g_lock); return draw_indexed(type, base, min, vertices, start, n); }
uint32_t DrawPrimitiveUP(ComObject*, uint32_t type, uint32_t n, const void* data, uint32_t stride) { Lock l(g_lock); return draw_up(type, n, data, stride); }
uint32_t DrawIndexedPrimitiveUP(ComObject*, uint32_t type, uint32_t min, uint32_t vertices, uint32_t n, const void* indices, uint32_t format, const void* data, uint32_t stride) { Lock l(g_lock); return draw_indexed_up(type, min, vertices, n, indices, format, data, stride); }
uint32_t ProcessVertices(ComObject*, uint32_t, uint32_t, uint32_t, ComObject*, ComObject*, uint32_t) { log::warn(Cat::Direct3D, "ProcessVertices is not supported"); return D3DERR_INVALIDCALL; }

uint32_t CreateVertexDeclaration(ComObject*, const VertexElement* e, addr* out) {
    Lock l(g_lock);
    std::vector<VertexElement> v;
    for (; e->stream != 0xff && v.size() < 64; ++e) v.push_back(*e);
    return made((new Declaration(std::move(v)))->guest(), out);
}
void put_declaration(Declaration* d, uint32_t fvf) {
    if (auto* m = recorded()) m->declaration = true;
    State& s = target();
    s.fvf = fvf;
    if (s.declaration != d) { assign(s.declaration, d); touch(DirtyPipeline); }
}
uint32_t SetVertexDeclaration(ComObject*, ComObject* c) { Lock l(g_lock); bind_declaration(object<Declaration>(c)); return D3D_OK; }
uint32_t GetVertexDeclaration(ComObject*, addr* out) { Lock l(g_lock); Declaration* d = dev().state.declaration; *out = 0; if (d) { obj_add_ref(d->com); *out = d->guest(); } return D3D_OK; }
uint32_t SetFVF(ComObject*, uint32_t fvf) { Lock l(g_lock); if (fvf) put_declaration(declaration_for_fvf(fvf), fvf); return D3D_OK; }
uint32_t GetFVF(ComObject*, uint32_t* fvf) { Lock l(g_lock); *fvf = dev().state.fvf; return D3D_OK; }

template <Kind K> uint32_t create_shader(const uint32_t* code, addr* out) {
    Lock l(g_lock);
    *out = 0;
    shader::Info info;
    std::string error;
    const uint32_t n = code ? shader::length(code, 1 << 16) : 0;
    if (!n || !shader::inspect({code, n}, info, error) || info.vertex != (K == Kind::VertexShader)) { log::error(Cat::Direct3D, "shader refused: {}", error); return D3DERR_INVALIDCALL; }
    return made((new Shader(K, code, n, std::move(info)))->guest(), out);
}
uint32_t CreateVertexShader(ComObject*, const uint32_t* code, addr* out) { return create_shader<Kind::VertexShader>(code, out); }
uint32_t CreatePixelShader(ComObject*, const uint32_t* code, addr* out) { return create_shader<Kind::PixelShader>(code, out); }
uint32_t SetVertexShader(ComObject*, ComObject* c) { Lock l(g_lock); bind_vertex_shader(object<Shader>(c)); return D3D_OK; }
uint32_t SetPixelShader(ComObject*, ComObject* c) { Lock l(g_lock); bind_pixel_shader(object<Shader>(c)); return D3D_OK; }
uint32_t give(Shader* s, addr* out) { *out = 0; if (s) { obj_add_ref(s->com); *out = s->guest(); } return D3D_OK; }
uint32_t GetVertexShader(ComObject*, addr* out) { Lock l(g_lock); return give(dev().state.vs, out); }
uint32_t GetPixelShader(ComObject*, addr* out) { Lock l(g_lock); return give(dev().state.ps, out); }

template <class T, size_t N> uint32_t set_constants(std::array<std::array<T, 4>, N>& all, std::bitset<N>* mask, uint32_t first, const T* v, uint32_t n, uint32_t dirty) {
    if (first >= N || n > N - first) return D3DERR_INVALIDCALL;
    if (mask) for (uint32_t i = 0; i < n; ++i) mask->set(first + i);
    if (std::memcmp(all[first].data(), v, size_t(n) * 16) != 0) { std::memcpy(all[first].data(), v, size_t(n) * 16); touch(dirty); }
    return D3D_OK;
}
uint32_t SetVertexShaderConstantF(ComObject*, uint32_t first, const float* v, uint32_t n) { Lock l(g_lock); auto* m = recorded(); return set_constants(target().vs_float, m ? &m->vs_float : nullptr, first, v, n, DirtyVsFloat); }
uint32_t SetPixelShaderConstantF(ComObject*, uint32_t first, const float* v, uint32_t n) { Lock l(g_lock); auto* m = recorded(); return set_constants(target().ps_float, m ? &m->ps_float : nullptr, first, v, n, DirtyPsFloat); }
uint32_t set_ints(std::array<std::array<int32_t, 4>, 16>& all, uint16_t* mask, uint32_t first, const int32_t* v, uint32_t n, uint32_t dirty) {
    if (first >= 16 || n > 16 - first) return D3DERR_INVALIDCALL;
    std::memcpy(all[first].data(), v, size_t(n) * 16);
    if (mask) *mask = uint16_t(*mask | ((1u << n) - 1) << first);
    touch(dirty);
    return D3D_OK;
}
uint32_t set_bools(uint32_t& all, uint16_t* mask, uint32_t first, const uint32_t* v, uint32_t n, uint32_t dirty) {
    if (first >= 16 || n > 16 - first) return D3DERR_INVALIDCALL;
    for (uint32_t i = 0; i < n; ++i) all = v[i] ? all | 1u << (first + i) : all & ~(1u << (first + i));
    if (mask) *mask = uint16_t(*mask | ((1u << n) - 1) << first);
    touch(dirty);
    return D3D_OK;
}
uint32_t SetVertexShaderConstantI(ComObject*, uint32_t f, const int32_t* v, uint32_t n) { Lock l(g_lock); auto* m = recorded(); return set_ints(target().vs_int, m ? &m->vs_int : nullptr, f, v, n, DirtyVsInt); }
uint32_t SetPixelShaderConstantI(ComObject*, uint32_t f, const int32_t* v, uint32_t n) { Lock l(g_lock); auto* m = recorded(); return set_ints(target().ps_int, m ? &m->ps_int : nullptr, f, v, n, DirtyPsInt); }
uint32_t SetVertexShaderConstantB(ComObject*, uint32_t f, const uint32_t* v, uint32_t n) { Lock l(g_lock); auto* m = recorded(); return set_bools(target().vs_bool, m ? &m->vs_bool : nullptr, f, v, n, DirtyVsInt); }
uint32_t SetPixelShaderConstantB(ComObject*, uint32_t f, const uint32_t* v, uint32_t n) { Lock l(g_lock); auto* m = recorded(); return set_bools(target().ps_bool, m ? &m->ps_bool : nullptr, f, v, n, DirtyPsInt); }
template <class A> uint32_t get_constants(const A& all, uint32_t f, void* v, uint32_t n) { if (f >= all.size() || n > all.size() - f) return D3DERR_INVALIDCALL; std::memcpy(v, all[f].data(), size_t(n) * 16); return D3D_OK; }
uint32_t get_bools(uint32_t all, uint32_t f, uint32_t* v, uint32_t n) { for (uint32_t i = 0; i < n && f + i < 16; ++i) v[i] = all >> (f + i) & 1; return D3D_OK; }
uint32_t GetVertexShaderConstantF(ComObject*, uint32_t f, void* v, uint32_t n) { Lock l(g_lock); return get_constants(dev().state.vs_float, f, v, n); }
uint32_t GetPixelShaderConstantF(ComObject*, uint32_t f, void* v, uint32_t n) { Lock l(g_lock); return get_constants(dev().state.ps_float, f, v, n); }
uint32_t GetVertexShaderConstantI(ComObject*, uint32_t f, void* v, uint32_t n) { Lock l(g_lock); return get_constants(dev().state.vs_int, f, v, n); }
uint32_t GetPixelShaderConstantI(ComObject*, uint32_t f, void* v, uint32_t n) { Lock l(g_lock); return get_constants(dev().state.ps_int, f, v, n); }
uint32_t GetVertexShaderConstantB(ComObject*, uint32_t f, uint32_t* v, uint32_t n) { Lock l(g_lock); return get_bools(dev().state.vs_bool, f, v, n); }
uint32_t GetPixelShaderConstantB(ComObject*, uint32_t f, uint32_t* v, uint32_t n) { Lock l(g_lock); return get_bools(dev().state.ps_bool, f, v, n); }

uint32_t SetStreamSource(ComObject*, uint32_t i, ComObject* c, uint32_t offset, uint32_t stride) {
    Lock l(g_lock);
    if (i >= 16) return D3DERR_INVALIDCALL;
    bind_stream(i, object<Buffer>(c), offset, stride);
    return D3D_OK;
}
uint32_t GetStreamSource(ComObject*, uint32_t i, addr* out, uint32_t* offset, uint32_t* stride) {
    Lock l(g_lock);
    if (i >= 16) return D3DERR_INVALIDCALL;
    const Stream& s = dev().state.streams[i];
    *out = 0;
    if (s.buffer) { obj_add_ref(s.buffer->com); *out = s.buffer->guest(); }
    if (offset) *offset = s.offset;
    if (stride) *stride = s.stride;
    return D3D_OK;
}
uint32_t SetStreamSourceFreq(ComObject*, uint32_t i, uint32_t v) { Lock l(g_lock); if (i >= 16) return D3DERR_INVALIDCALL; if (auto* m = recorded()) m->frequencies.set(i); Stream& s = target().streams[i]; if (s.frequency != v) { s.frequency = v; touch(DirtyPipeline); } return D3D_OK; }
uint32_t GetStreamSourceFreq(ComObject*, uint32_t i, uint32_t* v) { Lock l(g_lock); if (i >= 16) return D3DERR_INVALIDCALL; *v = dev().state.streams[i].frequency; return D3D_OK; }
uint32_t SetIndices(ComObject*, ComObject* c) { Lock l(g_lock); bind_indices(object<Buffer>(c)); return D3D_OK; }
uint32_t GetIndices(ComObject*, addr* out) { Lock l(g_lock); Buffer* b = dev().state.indices; *out = 0; if (b) { obj_add_ref(b->com); *out = b->guest(); } return D3D_OK; }
uint32_t DrawRectPatch(ComObject*, uint32_t, const float*, const void*) { return D3DERR_INVALIDCALL; }
uint32_t DrawTriPatch(ComObject*, uint32_t, const float*, const void*) { return D3DERR_INVALIDCALL; }
uint32_t DeletePatch(ComObject*, uint32_t) { return D3DERR_INVALIDCALL; }
uint32_t CreateQuery(ComObject*, uint32_t type, addr* out) {
    Lock l(g_lock);
    if (type < 8 || type > 12) { if (out) *out = 0; return D3DERR_NOTAVAILABLE; } // event, occlusion, timestamps
    return out ? made((new Query(type))->guest(), out) : D3D_OK;
}
uint32_t CreateStateBlock(ComObject*, uint32_t type, addr* out) {
    Lock l(g_lock);
    if (dev().recording || type < 1 || type > 3) { *out = 0; return D3DERR_INVALIDCALL; }
    auto* b = new StateBlock(type);
    b->capture(dev().state);
    return made(b->guest(), out);
}
uint32_t BeginStateBlock(ComObject*) { Lock l(g_lock); if (dev().recording) return D3DERR_INVALIDCALL; dev().recording = new StateBlock(0); allow_fast_calls(false); return D3D_OK; }
uint32_t EndStateBlock(ComObject*, addr* out) { Lock l(g_lock); *out = 0; if (!dev().recording) return D3DERR_INVALIDCALL; allow_fast_calls(true); return made(std::exchange(dev().recording, nullptr)->guest(), out); }

// ---- swap chain object ----------------------------------------------------------------------------------------------------------------------
uint32_t sc_Present(ComObject*, const Rect* a, const Rect* b, uint32_t w, uint32_t, uint32_t) { return Present(nullptr, a, b, w, 0); }
uint32_t sc_GetFrontBufferData(ComObject*, ComObject* to) { return GetFrontBufferData(nullptr, 0, to); }
uint32_t sc_GetBackBuffer(ComObject*, uint32_t i, uint32_t t, addr* out) { return GetBackBuffer(nullptr, 0, i, t, out); }
uint32_t sc_GetRasterStatus(ComObject*, uint32_t* s) { return GetRasterStatus(nullptr, 0, s); }
uint32_t sc_GetDisplayMode(ComObject*, DisplayMode* m) { return GetDisplayMode(nullptr, 0, m); }
uint32_t sc_GetPresentParameters(ComObject*, PresentParameters* p) { *p = dev().present; return D3D_OK; }

// ---- IDirect3D9 -------------------------------------------------------------------------------------------------------------------------------
uint32_t o_QueryInterface(ComObject* c, const uint32_t* iid, addr* out) { if (iid[0] != 0 && iid[0] != 0x81bdcbca) { *out = 0; return E_NOINTERFACE; } win32::com_add_ref(c); *out = guest::to_guest(c); return D3D_OK; }
uint32_t o_AddRef(ComObject* c) { return win32::com_add_ref(c); }
uint32_t o_Release(ComObject* c) { const uint32_t n = win32::com_drop_ref(c); if (!n) guest::free(guest::to_guest(c)); return n; }
uint32_t RegisterSoftwareDevice(ComObject*, uint32_t) { return D3D_OK; }
uint32_t GetAdapterCount(ComObject*) { return 1; }
// The adapter is presented as a card of the game's time, so that vendor-specific paths are the tested ones.
uint32_t GetAdapterIdentifier(ComObject*, uint32_t adapter, uint32_t, uint8_t* p) {
    if (adapter) return D3DERR_INVALIDCALL;
    std::memset(p, 0, 1100);
    std::strcpy(reinterpret_cast<char*>(p), "nv4_disp.dll");
    std::strcpy(reinterpret_cast<char*>(p + 512), "NVIDIA GeForce 7800 GTX");
    std::strcpy(reinterpret_cast<char*>(p + 1024), "\\\\.\\DISPLAY1");
    const uint32_t v[] = {0x000a226a, 0x0006000e, 0x10de, 0x0091, 0, 0xa1, 0xd7b71e3e, 0x4a9811cf, 0x1b006d82, 0x7cf1ddc9, 1}; // driver 6.14.10.8810, ids, GUID, WHQL
    std::memcpy(p + 1056, v, sizeof v);
    return D3D_OK;
}
std::vector<std::pair<int, int>> modes() {
    std::vector<std::pair<int, int>> m = win32::g_options.modes;
    if (m.empty()) m = {{640, 480}, {800, 600}, {1024, 768}, {1280, 720}, {1280, 800}, {1280, 1024}, {1600, 900}, {1600, 1200}, {1920, 1080}, {1920, 1200}, {2560, 1080}, {2560, 1440}, {3440, 1440}, {3840, 2160}};
    int w, h;
    win32::guest_screen(w, h);
    m.emplace_back(w, h);
    std::ranges::sort(m);
    m.erase(std::unique(m.begin(), m.end()), m.end());
    return m;
}
uint32_t GetAdapterModeCount(ComObject*, uint32_t, uint32_t format) { return format == F_X8R8G8B8 ? uint32_t(modes().size()) : 0; }
uint32_t EnumAdapterModes(ComObject*, uint32_t, uint32_t format, uint32_t i, DisplayMode* out) {
    const auto m = modes();
    if (format != F_X8R8G8B8 || i >= m.size()) return D3DERR_INVALIDCALL;
    *out = {uint32_t(m[i].first), uint32_t(m[i].second), 60, F_X8R8G8B8};
    return D3D_OK;
}
uint32_t GetAdapterDisplayMode(ComObject*, uint32_t, DisplayMode* m) { int w, h; win32::guest_screen(w, h); *m = {uint32_t(w), uint32_t(h), uint32_t(win32::g_options.refresh_rate), F_X8R8G8B8}; return D3D_OK; }
uint32_t CheckDeviceType(ComObject*, uint32_t, uint32_t, uint32_t display, uint32_t back, uint32_t) { const FormatInfo* f = format_info(back); return display == F_X8R8G8B8 && (back == F_X8R8G8B8 || back == F_A8R8G8B8) && f ? D3D_OK : D3DERR_NOTAVAILABLE; }
uint32_t CheckDeviceFormat(ComObject*, uint32_t, uint32_t, uint32_t, uint32_t usage, uint32_t type, uint32_t format) {
    const FormatInfo* f = format_info(format);
    bool ok = f != nullptr;
    if (ok && usage & USAGE_RENDERTARGET) ok = f->renderable;
    if (ok && usage & USAGE_DEPTHSTENCIL) ok = f->depth;
    if (ok && f->depth && !(usage & USAGE_DEPTHSTENCIL)) ok = false;
    if (ok && f->depth && type != RTYPE_SURFACE && type != RTYPE_TEXTURE) ok = false;
    if (format == F_R8G8B8 && type != RTYPE_SURFACE) ok = false;  // no hardware ever had 24-bit textures
    if (ok && usage & 0x100000) ok = false;                      // vertex textures: no such card had them for these formats
    if (ok && usage & 0x40000) ok = false;                       // sRGB writes: targets are never written with a conversion
    log::debug(Cat::Direct3D, "format {} type {} usage {:#x}: {}", format, type, usage, ok);
    return ok ? D3D_OK : D3DERR_NOTAVAILABLE;
}
uint32_t CheckDeviceMultiSampleType(ComObject*, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t type, uint32_t* quality) {
    if (quality) *quality = 1;
    const uint32_t most = g_sink ? g_sink->device_info().max_samples : 8;
    return type <= 1 || ((type == 2 || type == 4 || type == 8) && type <= most) ? D3D_OK : D3DERR_NOTAVAILABLE;
}
uint32_t CheckDepthStencilMatch(ComObject*, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t depth) { const FormatInfo* f = format_info(depth); return f && f->depth ? D3D_OK : D3DERR_NOTAVAILABLE; }
uint32_t CheckDeviceFormatConversion(ComObject*, uint32_t, uint32_t, uint32_t, uint32_t) { return D3D_OK; }
uint32_t o_GetDeviceCaps(ComObject*, uint32_t, uint32_t, uint32_t* caps) { fill_caps(caps); return D3D_OK; }
uint32_t GetAdapterMonitor(ComObject*, uint32_t) { return 0x10001; }
uint32_t CreateDevice(ComObject*, uint32_t, uint32_t, uint32_t window, uint32_t flags, PresentParameters* p, addr* out) {
    Lock l(g_lock);
    *out = 0;
    if (!p->window) p->window = window;
    if (const uint32_t hr = fix_present(*p)) return hr;
    *out = create_device(*p, flags);
    if (!*out) return D3DERR_INVALIDCALL;
    set_single_precision();
    return D3D_OK;
}
addr make_d3d() { return guest::make_com_object(g_d3d_vtable, nullptr); }
uint32_t GetDirect3D(ComObject*, addr* out) { *out = make_d3d(); return D3D_OK; }
addr Direct3DCreate9(uint32_t version) { log::info(Cat::Direct3D, "Direct3DCreate9({:#x})", version); return make_d3d(); }
void DebugSetMute() {}
} // namespace

std::array<Matrix, 512> identities() {
    static const auto all = [] { std::array<Matrix, 512> a{}; for (Matrix& m : a) for (int i = 0; i < 4; ++i) m.m[i][i] = 1; return a; }();
    return all;
}

void bind_texture(uint32_t slot, Texture* t) {
    if (auto* m = recorded()) m->textures.set(slot);
    Texture*& s = target().textures[slot];
    if (s == t) return;
    // Only the kind of texture and whether there is one change the pixel stage.
    const bool same_kind = s && t && s->type == t->type && s->format.depth == t->format.depth;
    assign(s, t);
    touch(same_kind ? uint32_t(DirtyTextures) : uint32_t(DirtyTextures | DirtyPipeline));
}
void bind_stream(uint32_t i, Buffer* b, uint32_t offset, uint32_t stride) {
    if (auto* m = recorded()) m->streams.set(i);
    Stream& s = target().streams[i];
    if (!s.buffer != !b) touch(DirtyPipeline);       // inputs from streams without a buffer read a default value
    assign(s.buffer, b);
    s.offset = offset;
    if (b && s.stride != stride) { s.stride = stride; touch(DirtyPipeline); }
}
void bind_indices(Buffer* b) { if (auto* m = recorded()) m->indices = true; assign(target().indices, b); }
void bind_declaration(Declaration* d) { put_declaration(d, d ? d->fvf : 0); }
void bind_vertex_shader(Shader* s) { if (auto* m = recorded()) m->vs = true; if (target().vs != s) { assign(target().vs, s); touch(DirtyPipeline | DirtyVsFloat | DirtyVsInt | DirtyParams); } }
void bind_pixel_shader(Shader* s) { if (auto* m = recorded()) m->ps = true; if (target().ps != s) { assign(target().ps, s); touch(DirtyPipeline | DirtyPsFloat | DirtyPsInt); } }

uint32_t device_add_ref(ComObject* c) { Lock l(g_lock); return ++c->refs; }
addr create_device(const PresentParameters& p, uint32_t flags) {
    if (!g_device) { g_device = new (guest::ptr(guest::alloc(sizeof(Device)))) Device; new_frame(); }
    Device& d = *g_device;
    d.present = p;
    d.create_flags = flags;
    if (!d.com) d.com = guest::make_com_object(g_device_vtable, nullptr); else guest::ref<ComObject>(d.com).refs = 1;
    if (!d.swap_chain) { d.swap_chain = new SwapChain; d.swap_chain->com->refs = 0; hold(d.swap_chain); }
    make_back_buffers();
    reset_state(d.state);
    connect_fast_calls(d.state, dirty_of, dirty_of_stage);
    d.dirty = DirtyAll;
    if (g_sink) g_sink->video_mode(p.width, p.height, !p.windowed);
    win32::set_guest_window(int(p.width), int(p.height));
    return d.com;
}

void fill_caps(uint32_t* c) {
    std::memset(c, 0, 304);
    c[0] = 1;
    c[2] = 0x20000; c[3] = 0xe0020000; c[4] = 0x320; c[5] = 0x80000001; c[6] = 1;
    c[7] = 0x001bbef0; c[8] = 0x000fcef2; // misc: no sRGB conversion after blending
    c[9] = 0x07732191;                                // raster: dither, z test, fog, mip bias, aniso, w fog, z fog, scissor, slope bias, depth bias, multisample toggle
    c[10] = 0xff; c[11] = 0x3fff; c[12] = 0x3fff; c[13] = 0xff; c[14] = 0x00084208; // z compare, blends, alpha compare, shade
    c[15] = 0x0001ec45;                               // texture: perspective, alpha, projected, cube, volume, mips; no power-of-two limit
    c[16] = 0x07030700; c[17] = 0x07030700; c[18] = 0x03030300; c[19] = 0x3f; c[20] = 0x3f; c[21] = 0x1f;
    c[22] = 4096; c[23] = 4096; c[24] = 512; c[25] = 8192; c[26] = 4096; c[27] = 16;
    c[28] = bits(1e10f); c[29] = bits(-1e8f); c[30] = bits(-1e8f); c[31] = bits(1e8f); c[32] = bits(1e8f); c[33] = 0;
    c[34] = 0x1ff; c[35] = 0x00180008; c[36] = 0x03feffff; c[37] = 8; c[38] = 8;  // stencil, FVF, texture ops, stages, textures
    c[39] = 0x17b; c[40] = 8; c[41] = 6; c[42] = 4; c[43] = 0;                      // vertex processing, lights, planes, blend matrices
    c[44] = bits(8192.f); c[45] = 0xfffff; c[46] = 0xfffff; c[47] = 16; c[48] = 255; // point size, primitives, indices, streams, stride
    c[49] = 0xfffe0300; c[50] = 256; c[51] = 0xffff0300; c[52] = bits(65504.f);       // vs 3.0, constants, ps 3.0, value range
    c[53] = 1;                                                                          // device caps 2: stream offset
    c[58] = 1; c[59] = 0x3ff; c[60] = 4; c[61] = 0x03000300;                            // adapters in group, declaration types, targets, stretch filters
    c[62] = 1; c[63] = 24; c[64] = 32; c[65] = 4;                                       // vs 2.x
    c[66] = 0x1f; c[67] = 24; c[68] = 32; c[69] = 4; c[70] = 512;                       // ps 2.x
    c[71] = 0; c[72] = 65535; c[73] = 65535; c[74] = 512; c[75] = 512;
}

// ---- state blocks --------------------------------------------------------------------------------------------------------------------------------
StateBlock::StateBlock(uint32_t type) : Object(Kind::StateBlock) {
    default_render_states(state.rs, true);
    if (!type) return;
    const bool all = type == 1, pixel = all || type == 2, vertex = all || type == 3;
    static constexpr uint8_t pixel_rs[] = {7, 8, 9, 14, 15, 16, 19, 20, 23, 24, 25, 26, 27, 36, 37, 38, 52, 53, 54, 55, 56, 57, 58, 59, 60, 128, 129, 130, 131, 132, 133, 134, 135, 168, 171, 174, 175, 176, 185, 186, 187, 188, 189, 190, 191, 192, 193, 194, 195, 198, 199, 200, 201, 202, 203, 204, 205, 206, 207, 208, 209};
    static constexpr uint8_t vertex_rs[] = {9, 22, 28, 29, 34, 35, 36, 37, 38, 48, 136, 137, 139, 140, 141, 142, 143, 145, 146, 147, 148, 151, 152, 154, 155, 156, 157, 158, 159, 160, 161, 162, 163, 166, 167, 170, 172, 173, 178, 179, 180, 181, 182, 183, 184};
    if (pixel) for (uint8_t i : pixel_rs) mask.rs.set(i);
    if (vertex) for (uint8_t i : vertex_rs) mask.rs.set(i);
    if (pixel) {
        for (auto& t : mask.tss) t.set();
        for (size_t i = 0; i < 16; ++i) mask.samplers[i].set();
        mask.ps = true; mask.ps_float.set(); mask.ps_int = mask.ps_bool = 0xffff;
    }
    if (vertex) {
        for (auto& t : mask.tss) { t.set(TSS_TEXCOORDINDEX); t.set(TSS_TEXTURETRANSFORMFLAGS); }
        for (size_t i = 16; i < kSamplers; ++i) mask.samplers[i].set();
        mask.vs = mask.declaration = true; mask.vs_float.set(); mask.vs_int = mask.vs_bool = 0xffff; mask.frequencies.set();
        for (const auto& [i, v] : g_device->state.lights) mask.lights[i] = true;
        for (const auto& [i, v] : g_device->state.light_enabled) mask.light_enabled[i] = true;
    }
    if (all) {
        mask.textures.set(); mask.streams.set(); mask.indices = mask.material = mask.viewport = mask.scissor = true; mask.clip_planes = 0x3f;
        for (uint32_t i : {uint32_t(TS_VIEW), uint32_t(TS_PROJECTION)}) mask.transforms.set(i);
        for (uint32_t i = 0; i < 8; ++i) mask.transforms.set(TS_TEXTURE0 + i);
        for (uint32_t i = 0; i < 4; ++i) mask.transforms.set(TS_WORLD + i);
    }
}
StateBlock::~StateBlock() { release_state(state); }
void StateBlock::take(State& to, const State& from) {
    for (size_t i = 0; i < RS_COUNT; ++i) if (mask.rs[i]) to.rs[i] = from.rs[i];
    for (size_t s = 0; s < 8; ++s) if (mask.tss[s].any()) for (size_t i = 0; i < TSS_COUNT; ++i) if (mask.tss[s][i]) to.tss[s][i] = from.tss[s][i];
    for (size_t s = 0; s < kSamplers; ++s) if (mask.samplers[s].any()) for (size_t i = 0; i < SS_COUNT; ++i) if (mask.samplers[s][i]) to.samplers[s][i] = from.samplers[s][i];
    for (size_t i = 0; i < kSamplers; ++i) if (mask.textures[i]) assign(to.textures[i], from.textures[i]);
    for (size_t i = 0; i < 16; ++i) {
        if (mask.streams[i]) { assign(to.streams[i].buffer, from.streams[i].buffer); to.streams[i].offset = from.streams[i].offset; to.streams[i].stride = from.streams[i].stride; }
        if (mask.frequencies[i]) to.streams[i].frequency = from.streams[i].frequency;
    }
    if (mask.vs_float.all()) to.vs_float = from.vs_float; else if (mask.vs_float.any()) for (size_t i = 0; i < 256; ++i) if (mask.vs_float[i]) to.vs_float[i] = from.vs_float[i];
    if (mask.ps_float.all()) to.ps_float = from.ps_float; else if (mask.ps_float.any()) for (size_t i = 0; i < 224; ++i) if (mask.ps_float[i]) to.ps_float[i] = from.ps_float[i];
    for (size_t i = 0; i < 16; ++i) {
        if (mask.vs_int >> i & 1) to.vs_int[i] = from.vs_int[i];
        if (mask.ps_int >> i & 1) to.ps_int[i] = from.ps_int[i];
    }
    to.vs_bool = (to.vs_bool & ~uint32_t(mask.vs_bool)) | (from.vs_bool & mask.vs_bool);
    to.ps_bool = (to.ps_bool & ~uint32_t(mask.ps_bool)) | (from.ps_bool & mask.ps_bool);
    if (mask.transforms.any()) for (uint32_t i = 0; i < 512; ++i) if (mask.transforms[i]) to.transforms[i] = from.transforms[i];
    for (const auto& [i, v] : mask.lights) if (const auto it = from.lights.find(i); it != from.lights.end()) to.lights[i] = it->second;
    for (const auto& [i, v] : mask.light_enabled) if (const auto it = from.light_enabled.find(i); it != from.light_enabled.end()) to.light_enabled[i] = it->second;
    for (size_t i = 0; i < 6; ++i) if (mask.clip_planes >> i & 1) to.clip_planes[i] = from.clip_planes[i];
    if (mask.indices) assign(to.indices, from.indices);
    if (mask.declaration) { assign(to.declaration, from.declaration); to.fvf = from.fvf; }
    if (mask.vs) assign(to.vs, from.vs);
    if (mask.ps) assign(to.ps, from.ps);
    if (mask.material) to.material = from.material;
    if (mask.viewport) to.viewport = from.viewport;
    if (mask.scissor) to.scissor = from.scissor;
}
void StateBlock::capture(const State& from) { take(state, from); }
void StateBlock::apply() {
    State& s = g_device->state;
    take(s, state);
    for (const auto& [i, on] : mask.light_enabled) if (s.light_enabled.contains(i)) s.lights.try_emplace(i, default_light());
    g_device->dirty = DirtyAll;
}

void register_d3d9() {
    using guest::make_vtable;
#define M(fn) guest::stdcall_thunk<fn>(#fn)
    register_resource_vtables();
    set_vtable(Kind::SwapChain, make_vtable(std::array{M(query_interface), M(obj_add_ref), M(obj_release), M(sc_Present), M(sc_GetFrontBufferData), M(sc_GetBackBuffer), M(sc_GetRasterStatus), M(sc_GetDisplayMode), M(get_device), M(sc_GetPresentParameters)}));
    g_d3d_vtable = make_vtable(std::array{M(o_QueryInterface), M(o_AddRef), M(o_Release), M(RegisterSoftwareDevice), M(GetAdapterCount), M(GetAdapterIdentifier), M(GetAdapterModeCount), M(EnumAdapterModes), M(GetAdapterDisplayMode),
        M(CheckDeviceType), M(CheckDeviceFormat), M(CheckDeviceMultiSampleType), M(CheckDepthStencilMatch), M(CheckDeviceFormatConversion), M(o_GetDeviceCaps), M(GetAdapterMonitor), M(CreateDevice)});
    const std::array<addr, 12> fast = make_fast_calls({M(SetRenderState), M(SetTextureStageState), M(SetSamplerState), M(SetTransform), M(SetVertexShaderConstantF), M(SetPixelShaderConstantF), M(SetTexture), M(SetStreamSource),
        M(SetIndices), M(SetVertexDeclaration), M(SetVertexShader), M(SetPixelShader)});
    g_device_vtable = make_vtable(std::array{
        M(d_QueryInterface), M(device_add_ref), M(d_Release), M(TestCooperativeLevel), M(GetAvailableTextureMem), M(EvictManagedResources), M(GetDirect3D), M(GetDeviceCaps), M(GetDisplayMode), M(GetCreationParameters),
        M(SetCursorProperties), M(SetCursorPosition), M(ShowCursor), M(CreateAdditionalSwapChain), M(GetSwapChain), M(GetNumberOfSwapChains), M(Reset), M(Present), M(GetBackBuffer), M(GetRasterStatus),
        M(SetDialogBoxMode), M(SetGammaRamp), M(GetGammaRamp), M(CreateTexture), M(CreateVolumeTexture), M(CreateCubeTexture), M(CreateVertexBuffer), M(CreateIndexBuffer), M(CreateRenderTarget), M(CreateDepthStencilSurface),
        M(UpdateSurface), M(UpdateTexture), M(GetRenderTargetData), M(GetFrontBufferData), M(StretchRect), M(ColorFill), M(CreateOffscreenPlainSurface), M(SetRenderTarget), M(GetRenderTarget), M(SetDepthStencilSurface),
        M(GetDepthStencilSurface), M(BeginScene), M(EndScene), M(Clear), fast[3], M(GetTransform), M(MultiplyTransform), M(SetViewport), M(GetViewport), M(SetMaterial),
        M(GetMaterial), M(SetLight), M(GetLight), M(LightEnable), M(GetLightEnable), M(SetClipPlane), M(GetClipPlane), fast[0], M(GetRenderState), M(CreateStateBlock),
        M(BeginStateBlock), M(EndStateBlock), M(SetClipStatus), M(GetClipStatus), M(GetTexture), fast[6], M(GetTextureStageState), fast[1], M(GetSamplerState), fast[2],
        M(ValidateDevice), M(SetPaletteEntries), M(GetPaletteEntries), M(SetCurrentTexturePalette), M(GetCurrentTexturePalette), M(SetScissorRect), M(GetScissorRect), M(SetSoftwareVertexProcessing), M(GetSoftwareVertexProcessing), M(SetNPatchMode),
        guest::make_thunk("GetNPatchMode", &GetNPatchMode, 4), M(DrawPrimitive), M(DrawIndexedPrimitive), M(DrawPrimitiveUP), M(DrawIndexedPrimitiveUP), M(ProcessVertices), M(CreateVertexDeclaration), fast[9], M(GetVertexDeclaration), M(SetFVF),
        M(GetFVF), M(CreateVertexShader), fast[10], M(GetVertexShader), fast[4], M(GetVertexShaderConstantF), M(SetVertexShaderConstantI), M(GetVertexShaderConstantI), M(SetVertexShaderConstantB), M(GetVertexShaderConstantB),
        fast[7], M(GetStreamSource), M(SetStreamSourceFreq), M(GetStreamSourceFreq), fast[8], M(GetIndices), M(CreatePixelShader), fast[11], M(GetPixelShader), fast[5],
        M(GetPixelShaderConstantF), M(SetPixelShaderConstantI), M(GetPixelShaderConstantI), M(SetPixelShaderConstantB), M(GetPixelShaderConstantB), M(DrawRectPatch), M(DrawTriPatch), M(DeletePatch), M(CreateQuery)});
    guest::export_symbol("d3d9", "Direct3DCreate9", M(Direct3DCreate9));
    guest::export_symbol("d3d9", "DebugSetMute", M(DebugSetMute));
#undef M
}
} // namespace xmn::d3d9
