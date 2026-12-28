// Textures, surfaces, volumes, buffers and the small state objects.
#include "d3d9/objects.h"
#include <algorithm>
#include <bit>
#include <cstring>

namespace xmn::d3d9 {
std::recursive_mutex g_lock;
Counters g_counters;
namespace {
std::atomic<uint32_t> g_next_id{1};
addr g_vtables[size_t(Kind::Count)][8]{};

uint64_t hash_bytes(const std::byte* p, size_t n) {
    uint64_t h = 0x9e3779b97f4a7c15ull ^ n;
    const auto mix = [&](uint64_t v) { const auto m = static_cast<unsigned __int128>(h ^ v) * 0xa0761d6478bd642full; h = uint64_t(m) ^ uint64_t(m >> 64); };
    for (; n >= 8; p += 8, n -= 8) { uint64_t v; std::memcpy(&v, p, 8); mix(v); }
    if (n) { uint64_t v = 0; std::memcpy(&v, p, n); mix(v); }
    return h ? h : 1;
}
Object* owner_of(Object* o) { // surfaces and volumes of a texture live and die with it
    if (o->kind == Kind::Surface) { auto* s = static_cast<Surface*>(o); return s->texture->standalone ? o : s->texture; }
    if (o->kind == Kind::Volume) return static_cast<Volume*>(o)->texture;
    return o;
}
void check_alive(Object* o) { if (!o->com->refs && !o->private_refs) delete o; }
} // namespace

addr vtable_of(Kind k, uint32_t type) { return g_vtables[size_t(k)][type]; }
void set_vtable(Kind k, addr v, uint32_t type) { g_vtables[size_t(k)][type] = v; }

Object::Object(Kind k) : kind(k) { com = guest::ptr<ComObject>(guest::make_com_object(vtable_of(k), this)); }
Object::~Object() { guest::free(guest()); }
void hold(Object* o) { if (o) ++owner_of(o)->private_refs; }
void drop(Object* o) { if (!o) return; o = owner_of(o); --o->private_refs; check_alive(o); }

uint32_t obj_add_ref(ComObject* c) { Lock l(g_lock); return ++owner_of(object<Object>(c))->com->refs; }
uint32_t obj_release(ComObject* c) {
    Lock l(g_lock);
    Object* o = owner_of(object<Object>(c));
    if (!o->com->refs) { log::warn(Cat::Direct3D, "Release of an object without references from {}", guest::describe(guest::caller_address())); return 0; }
    const uint32_t n = --o->com->refs;
    if (!n && (o->private_refs || guest::host_event("last release"))) check_alive(o);
    return n;
}
uint32_t query_interface(ComObject* c, const uint32_t* iid, addr* out) {
    if (!out) return D3DERR_INVALIDCALL;
    static constexpr uint32_t kOwn[] = {0, 0x0cfbaf3a, 0x24f416e6, 0xb64bb1b5, 0x7c9dd65e, 0xdd13c59c, 0xefc5557e, 0x6d3bdbdc, 0xb07c4fe5, 0xd9771460, 0x794950f2};
    Object* o = object<Object>(c);
    bool ok = iid[0] == 0 || (o->kind != Kind::Texture && iid[0] == kOwn[size_t(o->kind)]);
    if (o->kind <= Kind::IndexBuffer && o->kind != Kind::Volume) ok |= iid[0] == 0x05eec05d;
    if (o->kind == Kind::Texture) {
        const uint32_t type = static_cast<Texture*>(o)->type;
        ok |= iid[0] == 0x580ca87e || iid[0] == (type == RTYPE_TEXTURE ? 0x85c31227 : type == RTYPE_CUBETEXTURE ? 0xfff32f81 : 0x2518526c);
    }
    *out = ok ? guest::to_guest(c) : 0;
    if (!ok) return E_NOINTERFACE;
    obj_add_ref(c);
    return D3D_OK;
}
uint32_t get_device(ComObject*, addr* out) { *out = g_device->com; device_add_ref(guest::ptr<ComObject>(g_device->com)); return D3D_OK; }

// ---- textures ------------------------------------------------------------------------------------------------------
Texture::Texture(uint32_t t, const FormatInfo& f, uint32_t w, uint32_t h, uint32_t d, uint32_t n, uint32_t u, uint32_t p, uint32_t s, bool alone)
    : Object(Kind::Texture), type(t), format(f), width(w), height(h), depth(d), usage(u), pool(p), samples(s), standalone(alone) {
    com->vtable = vtable_of(Kind::Texture, t);
    const uint32_t full = uint32_t(std::bit_width(std::max({w, h, d})));
    const bool autogen = u & USAGE_AUTOGENMIPMAP;
    levels = autogen ? 1 : n ? std::min(n, full) : full;
    layers = t == RTYPE_CUBETEXTURE ? 6 : 1;
    subs.resize(size_t(levels) * layers);
    for (uint32_t l = 0; l < layers; ++l) for (uint32_t i = 0; i < levels; ++i) {
        SubResource& r = sub(i, l);
        r.width = std::max(w >> i, 1u); r.height = std::max(h >> i, 1u); r.depth = std::max(d >> i, 1u);
        r.layout = level_layout(f, r.width, r.height);
    }
    ++g_counters.textures;
    if (p == POOL_SYSTEMMEM || p == POOL_SCRATCH) return;
    resource = new TextureResource;
    resource->id = g_next_id++;
    resource->d3d_format = f.d3d;
    resource->render_target = u & USAGE_RENDERTARGET;
    resource->depth_stencil = u & USAGE_DEPTHSTENCIL;
    resource->dynamic = u & USAGE_DYNAMIC;
    gpu::TextureDesc& g = resource->desc;
    g.kind = t == RTYPE_CUBETEXTURE ? gpu::TextureKind::Cube : t == RTYPE_VOLUMETEXTURE ? gpu::TextureKind::Tex3D : gpu::TextureKind::Tex2D;
    g.format = f.gpu;
    g.width = w; g.height = h; g.depth = d; g.levels = autogen ? full : levels; g.samples = s;
    g.target = u & (USAGE_RENDERTARGET | USAGE_DEPTHSTENCIL);
    g.swizzle = f.swizzle;
    add(CommandType::CreateTexture).texture = resource;
}
Texture::~Texture() {
    for (auto& s : subs) { delete s.view; if (s.memory) guest::free(s.memory); }
    if (resource) add(CommandType::DestroyTexture).texture = resource;
    --g_counters.textures;
}
addr Texture::memory(SubResource& s) {
    if (!s.memory) s.memory = guest::alloc(size_t(s.layout.slice) * s.depth);
    return s.memory;
}
Surface::Surface(Texture* t, uint32_t lv, uint32_t la) : Object(Kind::Surface), texture(t), level(lv), layer(la) { if (t->standalone) hold(t); }
Surface::~Surface() {
    if (!texture->standalone) return;
    texture->sub(0, 0).view = nullptr;
    drop(texture);
}

void upload(Texture& to, uint32_t level, uint32_t layer, const Box& b, addr memory, const Layout& layout, const FormatInfo& from) {
    if (!to.resource || !memory || b.right <= b.left || b.bottom <= b.top) return;
    SubResource& s = to.sub(level, layer);
    Box box = b;
    box.right = std::min(box.right, from.compressed ? ~0u : s.width);
    box.bottom = std::min(box.bottom, from.compressed ? ~0u : s.height);
    if (box.right <= box.left || box.bottom <= box.top) return;
    if (from.compressed) { box.left &= ~3u; box.top &= ~3u; box.right = std::min((box.right + 3) & ~3u, s.width); box.bottom = std::min((box.bottom + 3) & ~3u, s.height); }
    const uint32_t w = box.right - box.left, h = box.bottom - box.top, d = std::max(box.back - box.front, 1u);
    const std::byte* src = guest::ptr<std::byte>(memory) + size_t(box.front) * layout.slice + (from.compressed ? size_t(box.top / 4) * layout.pitch + size_t(box.left / 4) * from.bytes : size_t(box.top) * layout.pitch + size_t(box.left) * from.bytes);
    auto& data = g_device->frame->data;
    data.resize((data.size() + 15) & ~size_t(15));
    const uint32_t at = uint32_t(data.size());
    const uint32_t pitch = convert_rows(from, src, layout.pitch, w, h, d, layout.slice, data);
    const bool whole = w == s.width && h == s.height && d == s.depth;
    if (whole) s.gpu_newer = false;
    if (whole && !level && !layer && !to.resource->dynamic) to.resource->content_hash = hash_bytes(data.data() + at, data.size() - at);
    Command& c = add(CommandType::UpdateTexture);
    c.texture = to.resource;
    c.region = {level, layer, box.left, box.top, box.front, w, h, d};
    c.data = at; c.bytes = uint32_t(data.size()) - at; c.pitch = pitch;
    if (to.usage & USAGE_AUTOGENMIPMAP && !level) add(CommandType::GenerateMips).texture = to.resource;
}
bool read_back(Texture& from, uint32_t level, uint32_t layer, Texture& to, uint32_t to_level, uint32_t to_layer) {
    SubResource& s = from.sub(level, layer);
    SubResource& t = to.sub(to_level, to_layer);
    const addr memory = to.memory(t);
    if (!from.resource || !memory) return false;
    std::promise<std::vector<std::byte>> promise;
    auto future = promise.get_future();
    Command& c = add(CommandType::ReadTexture);
    c.texture = from.resource;
    c.region = {level, layer, 0, 0, 0, s.width, s.height, 1};
    c.result = &promise;
    submit(false);
    while (future.wait_for(std::chrono::milliseconds(50)) != std::future_status::ready)
        if (guest::has_exited() && !g_sink) return false;
    const auto rows = future.get();
    const uint32_t src_bytes = gpu::block_bytes(from.format.gpu), src_pitch = s.width * src_bytes;
    if (rows.size() < size_t(src_pitch) * s.height) return false;
    std::byte* out = guest::ptr<std::byte>(memory);
    const uint32_t w = std::min(s.width, t.width), h = std::min(s.height, t.height);
    const bool same = from.format.gpu == to.format.gpu && to.format.bytes == src_bytes;
    if (!same && !(from.format.gpu == gpu::Format::BGRA8 && to.format.bytes == 2)) { log::warn(Cat::Direct3D, "no conversion from format {} to {}", from.format.d3d, to.format.d3d); return false; }
    for (uint32_t y = 0; y < h; ++y) {
        const std::byte* in = rows.data() + size_t(y) * src_pitch;
        std::byte* row = out + size_t(y) * t.layout.pitch;
        if (same) { std::memcpy(row, in, size_t(w) * src_bytes); continue; }
        auto* p16 = reinterpret_cast<uint16_t*>(row);
        const auto* p = reinterpret_cast<const uint8_t*>(in);
        for (uint32_t x = 0; x < w; ++x, p += 4)
            p16[x] = to.format.d3d == F_R5G6B5 ? uint16_t(p[2] >> 3 << 11 | p[1] >> 2 << 5 | p[0] >> 3) : uint16_t((p[3] >> 7) << 15 | p[2] >> 3 << 10 | p[1] >> 3 << 5 | p[0] >> 3);
    }
    return true;
}

addr make_texture(uint32_t type, uint32_t w, uint32_t h, uint32_t d, uint32_t levels, uint32_t usage, uint32_t format, uint32_t pool, uint32_t& result) {
    const FormatInfo* f = format_info(format);
    result = D3DERR_INVALIDCALL;
    if (!f || !w || !h || !d || w > 16384 || h > 16384) { log::warn(Cat::Direct3D, "texture {}x{} format {} usage {:#x} refused", w, h, format, usage); return 0; }
    if ((usage & USAGE_RENDERTARGET && !f->renderable) || (usage & USAGE_DEPTHSTENCIL && !f->depth)) return 0;
    auto* t = new Texture(type, *f, w, h, d, levels, usage, pool);
    result = D3D_OK;
    log::trace(Cat::Direct3D, "texture {} {}x{}x{} levels {} format {} usage {:#x} pool {}", t->resource ? t->resource->id : 0, w, h, d, t->levels, format, usage, pool);
    return t->guest();
}
Surface* make_surface(uint32_t w, uint32_t h, uint32_t format, uint32_t usage, uint32_t pool, uint32_t samples, bool back_buffer) {
    const FormatInfo* f = format_info(format);
    if (!f || !w || !h) return nullptr;
    auto* t = new Texture(RTYPE_TEXTURE, *f, w, h, 1, 1, usage, pool, samples, true);
    t->com->refs = 0;                             // only the surface keeps it
    if (t->resource) t->resource->back_buffer = back_buffer;
    auto* s = new Surface(t, 0, 0);
    t->sub(0, 0).view = nullptr;
    return s;
}

namespace {
// ---- IDirect3DResource9 ----------------------------------------------------------------------------------------------
uint32_t SetPrivateData(ComObject* c, const uint32_t* id, const uint8_t* data, uint32_t bytes, uint32_t) {
    Lock l(g_lock);
    object<Object>(c)->private_data[{id[0], id[1], id[2], id[3]}].assign(data, data + bytes);
    return D3D_OK;
}
uint32_t GetPrivateData(ComObject* c, const uint32_t* id, uint8_t* data, uint32_t* bytes) {
    Lock l(g_lock);
    auto& all = object<Object>(c)->private_data;
    const auto it = all.find({id[0], id[1], id[2], id[3]});
    if (it == all.end()) return D3DERR_NOTFOUND;
    const uint32_t room = *bytes;
    *bytes = uint32_t(it->second.size());
    if (!data) return D3D_OK;
    if (room < *bytes) return D3DERR_MOREDATA;
    std::memcpy(data, it->second.data(), it->second.size());
    return D3D_OK;
}
uint32_t FreePrivateData(ComObject* c, const uint32_t* id) { Lock l(g_lock); return object<Object>(c)->private_data.erase({id[0], id[1], id[2], id[3]}) ? D3D_OK : D3DERR_NOTFOUND; }
uint32_t SetPriority(ComObject* c, uint32_t p) { return std::exchange(object<Object>(c)->priority, p); }
uint32_t GetPriority(ComObject* c) { return object<Object>(c)->priority; }
void PreLoad(ComObject*) {}

// ---- locking -----------------------------------------------------------------------------------------------------------
uint32_t lock_sub(Texture& t, uint32_t level, uint32_t layer, const Box* box, uint32_t flags, addr& bits) {
    if (level >= t.levels || layer >= t.layers) return D3DERR_INVALIDCALL;
    SubResource& s = t.sub(level, layer);
    if (s.locked) return D3DERR_INVALIDCALL;
    const Box b = box ? *box : Box{0, 0, s.width, s.height, 0, s.depth};
    const uint32_t right = t.format.compressed ? (s.width + 3) & ~3u : s.width, bottom = t.format.compressed ? (s.height + 3) & ~3u : s.height;
    if (b.left > b.right || b.top > b.bottom || b.front > b.back || b.right > right || b.bottom > bottom || b.back > s.depth) return D3DERR_INVALIDCALL;
    const addr memory = t.memory(s);
    if (!memory) return E_OUTOFMEMORY;
    if (((t.usage & USAGE_RENDERTARGET && t.pool == POOL_DEFAULT) || s.gpu_newer) && !(flags & LOCK_DISCARD)) {
        read_back(t, level, layer, t, level, layer);
        s.gpu_newer = false;
    }
    s.locked = true;
    s.lock_writes = !(flags & LOCK_READONLY);
    s.dirty = b;
    bits = memory + b.front * s.layout.slice + (t.format.compressed ? b.top / 4 * s.layout.pitch + b.left / 4 * t.format.bytes : b.top * s.layout.pitch + b.left * t.format.bytes);
    return D3D_OK;
}
uint32_t unlock_sub(Texture& t, uint32_t level, uint32_t layer) {
    if (level >= t.levels || layer >= t.layers) return D3DERR_INVALIDCALL;
    SubResource& s = t.sub(level, layer);
    if (!s.locked) return D3DERR_INVALIDCALL;
    s.locked = false;
    if (s.lock_writes) upload(t, level, layer, s.dirty, s.memory, s.layout, t.format);
    return D3D_OK;
}
uint32_t lock_rect(Texture& t, uint32_t level, uint32_t layer, LockedRect* out, const Rect* r, uint32_t flags) {
    if (!out) return D3DERR_INVALIDCALL;
    Box b;
    if (r) b = {uint32_t(r->left), uint32_t(r->top), uint32_t(r->right), uint32_t(r->bottom), 0, 1};
    const uint32_t hr = lock_sub(t, level, layer, r ? &b : nullptr, flags, out->bits);
    if (hr == D3D_OK) out->pitch = int32_t(t.sub(level, layer).layout.pitch);
    return hr;
}

// ---- IDirect3DBaseTexture9 and its three kinds ---------------------------------------------------------------------------
uint32_t t_GetType(ComObject* c) { return object<Texture>(c)->type; }
uint32_t SetLOD(ComObject* c, uint32_t lod) {
    Lock l(g_lock);
    auto* t = object<Texture>(c);
    if (t->pool != POOL_MANAGED) return 0;
    g_device->dirty |= DirtyTextures;
    return std::exchange(t->lod, std::min(lod, t->levels - 1));
}
uint32_t GetLOD(ComObject* c) { return object<Texture>(c)->lod; }
uint32_t GetLevelCount(ComObject* c) { return object<Texture>(c)->levels; }
uint32_t SetAutoGenFilterType(ComObject*, uint32_t) { return D3D_OK; }
uint32_t GetAutoGenFilterType(ComObject*) { return 2; }
void GenerateMipSubLevels(ComObject* c) { Lock l(g_lock); auto* t = object<Texture>(c); if (t->resource && t->usage & USAGE_AUTOGENMIPMAP) add(CommandType::GenerateMips).texture = t->resource; }
void describe(Texture& t, uint32_t level, uint32_t type, SurfaceDesc* d) {
    const SubResource& s = t.sub(level, 0);
    *d = {t.format.d3d, type, t.usage, t.pool, t.samples > 1 ? t.samples : 0, 0, s.width, s.height};
}
uint32_t t_GetLevelDesc(ComObject* c, uint32_t level, SurfaceDesc* d) { auto* t = object<Texture>(c); if (level >= t->levels) return D3DERR_INVALIDCALL; describe(*t, level, RTYPE_SURFACE, d); return D3D_OK; }
uint32_t surface_of(Texture* t, uint32_t level, uint32_t layer, addr* out) {
    if (!out) return D3DERR_INVALIDCALL;
    *out = 0;
    if (level >= t->levels || layer >= t->layers) return D3DERR_INVALIDCALL;
    SubResource& s = t->sub(level, layer);
    if (!s.view) {
        if (!guest::host_event("new surface")) return D3DERR_INVALIDCALL;
        s.view = new Surface(t, level, layer);
        s.view->com->refs = 0;
    }
    ++t->com->refs;
    *out = s.view->guest();
    return D3D_OK;
}
uint32_t t_GetSurfaceLevel(ComObject* c, uint32_t level, addr* out) { Lock l(g_lock); return surface_of(object<Texture>(c), level, 0, out); }
uint32_t t_LockRect(ComObject* c, uint32_t level, LockedRect* out, const Rect* r, uint32_t flags) { Lock l(g_lock); return lock_rect(*object<Texture>(c), level, 0, out, r, flags); }
uint32_t t_UnlockRect(ComObject* c, uint32_t level) { Lock l(g_lock); return unlock_sub(*object<Texture>(c), level, 0); }
uint32_t t_AddDirtyRect(ComObject*, const Rect*) { return D3D_OK; }
uint32_t c_GetSurface(ComObject* c, uint32_t face, uint32_t level, addr* out) { Lock l(g_lock); return surface_of(object<Texture>(c), level, face, out); }
uint32_t c_LockRect(ComObject* c, uint32_t face, uint32_t level, LockedRect* out, const Rect* r, uint32_t flags) { Lock l(g_lock); return lock_rect(*object<Texture>(c), level, face, out, r, flags); }
uint32_t c_UnlockRect(ComObject* c, uint32_t face, uint32_t level) { Lock l(g_lock); return unlock_sub(*object<Texture>(c), level, face); }
uint32_t c_AddDirtyRect(ComObject*, uint32_t, const Rect*) { return D3D_OK; }
uint32_t v_GetLevelDesc(ComObject* c, uint32_t level, VolumeDesc* d) {
    auto* t = object<Texture>(c);
    if (level >= t->levels) return D3DERR_INVALIDCALL;
    const SubResource& s = t->sub(level, 0);
    *d = {t->format.d3d, RTYPE_VOLUME, t->usage, t->pool, s.width, s.height, s.depth};
    return D3D_OK;
}
uint32_t v_GetVolumeLevel(ComObject* c, uint32_t level, addr* out) {
    Lock l(g_lock);
    auto* t = object<Texture>(c);
    if (level >= t->levels) { *out = 0; return D3DERR_INVALIDCALL; }
    SubResource& s = t->sub(level, 0);
    if (!s.view) { s.view = new Volume(t, level); s.view->com->refs = 0; }
    ++t->com->refs;
    *out = s.view->guest();
    return D3D_OK;
}
uint32_t lock_box(Texture& t, uint32_t level, LockedBox* out, const Box* b, uint32_t flags) {
    const uint32_t hr = lock_sub(t, level, 0, b, flags, out->bits);
    if (hr == D3D_OK) { out->row_pitch = int32_t(t.sub(level, 0).layout.pitch); out->slice_pitch = int32_t(t.sub(level, 0).layout.slice); }
    return hr;
}
uint32_t v_LockBox(ComObject* c, uint32_t level, LockedBox* out, const Box* b, uint32_t flags) { Lock l(g_lock); return lock_box(*object<Texture>(c), level, out, b, flags); }
uint32_t v_UnlockBox(ComObject* c, uint32_t level) { Lock l(g_lock); return unlock_sub(*object<Texture>(c), level, 0); }
uint32_t v_AddDirtyBox(ComObject*, const Box*) { return D3D_OK; }

// ---- IDirect3DSurface9, IDirect3DVolume9 -------------------------------------------------------------------------------------
uint32_t s_GetType(ComObject*) { return RTYPE_SURFACE; }
uint32_t s_GetContainer(ComObject* c, const uint32_t* iid, addr* out) {
    Lock l(g_lock);
    Texture* t = object<Surface>(c)->texture;
    if (!t->standalone) return query_interface(t->com, iid, out);
    if (iid[0] == 0xd0223b96 || !iid[0]) return get_device(c, out);
    *out = 0;
    return E_NOINTERFACE;
}
uint32_t s_GetDesc(ComObject* c, SurfaceDesc* d) { auto* s = object<Surface>(c); describe(*s->texture, s->level, RTYPE_SURFACE, d); return D3D_OK; }
uint32_t s_LockRect(ComObject* c, LockedRect* out, const Rect* r, uint32_t flags) { Lock l(g_lock); auto* s = object<Surface>(c); return lock_rect(*s->texture, s->level, s->layer, out, r, flags); }
uint32_t s_UnlockRect(ComObject* c) { Lock l(g_lock); auto* s = object<Surface>(c); return unlock_sub(*s->texture, s->level, s->layer); }
uint32_t s_GetDC(ComObject*, uint32_t* dc) { log::warn(Cat::Direct3D, "IDirect3DSurface9::GetDC is not supported"); *dc = 0; return D3DERR_INVALIDCALL; }
uint32_t s_ReleaseDC(ComObject*, uint32_t) { return D3DERR_INVALIDCALL; }
uint32_t vo_GetContainer(ComObject* c, const uint32_t* iid, addr* out) { Lock l(g_lock); return query_interface(object<Volume>(c)->texture->com, iid, out); }
uint32_t vo_GetDesc(ComObject* c, VolumeDesc* d) { auto* v = object<Volume>(c); return v_GetLevelDesc(v->texture->com, v->level, d); }
uint32_t vo_LockBox(ComObject* c, LockedBox* out, const Box* b, uint32_t flags) { Lock l(g_lock); auto* v = object<Volume>(c); return lock_box(*v->texture, v->level, out, b, flags); }
uint32_t vo_UnlockBox(ComObject* c) { Lock l(g_lock); auto* v = object<Volume>(c); return unlock_sub(*v->texture, v->level, 0); }

// ---- buffers -------------------------------------------------------------------------------------------------------------------
uint32_t b_Lock(ComObject* c, uint32_t offset, uint32_t bytes, addr* out, uint32_t flags) {
    Lock l(g_lock);
    auto* b = object<Buffer>(c);
    if (!out || offset > b->size) return D3DERR_INVALIDCALL;
    if (!bytes || bytes > b->size - offset) bytes = b->size - offset;
    ++b->locks;
    if (!(flags & LOCK_READONLY)) {
        b->dirty_low = std::min(b->dirty_low, offset);
        b->dirty_high = std::max(b->dirty_high, offset + bytes);
    }
    *out = b->memory + offset;
    return D3D_OK;
}
uint32_t b_Unlock(ComObject* c) {
    Lock l(g_lock);
    auto* b = object<Buffer>(c);
    if (!b->locks) return D3DERR_INVALIDCALL;
    if (--b->locks || b->dirty_low >= b->dirty_high) return D3D_OK;
    ++b->version;
    b->written = g_device->frame_number;
    if (!b->dynamic) {
        const uint32_t at = put(guest::ptr(b->memory + b->dirty_low), b->dirty_high - b->dirty_low, 16);
        Command& u = add(CommandType::UpdateBuffer);
        u.buffer = b->resource;
        u.region.x = b->dirty_low; u.data = at; u.bytes = b->dirty_high - b->dirty_low;
        u.flags = u.bytes == b->size;                // DISCARD does not count: Direct3D ignores it for buffers that are not dynamic
    }
    b->dirty_low = ~0u; b->dirty_high = 0;
    return D3D_OK;
}
uint32_t b_GetType(ComObject* c) { return object<Buffer>(c)->index ? RTYPE_INDEXBUFFER : RTYPE_VERTEXBUFFER; }
uint32_t vb_GetDesc(ComObject* c, BufferDesc9* d) { auto* b = object<Buffer>(c); *d = {F_VERTEXDATA, RTYPE_VERTEXBUFFER, b->usage, b->pool, b->size, b->format}; return D3D_OK; }
uint32_t ib_GetDesc(ComObject* c, uint32_t* d) { auto* b = object<Buffer>(c); const uint32_t v[5] = {b->format, RTYPE_INDEXBUFFER, b->usage, b->pool, b->size}; std::memcpy(d, v, sizeof v); return D3D_OK; }

// ---- declarations, shaders, state blocks, queries ---------------------------------------------------------------------------------
uint32_t d_GetDeclaration(ComObject* c, VertexElement* out, uint32_t* n) {
    const auto& e = object<Declaration>(c)->elements;
    if (n) *n = uint32_t(e.size() + 1);
    if (out) { std::ranges::copy(e, out); out[e.size()] = {0xff, 0, 17, 0, 0, 0}; }
    return D3D_OK;
}
uint32_t sh_GetFunction(ComObject* c, void* out, uint32_t* bytes) {
    const auto& code = object<Shader>(c)->resource->code;
    const uint32_t n = uint32_t(code.size() * 4);
    if (out) { if (*bytes < n) return D3DERR_INVALIDCALL; std::memcpy(out, code.data(), n); }
    *bytes = n;
    return D3D_OK;
}
uint32_t sb_Capture(ComObject* c) { Lock l(g_lock); if (g_device->recording) return D3DERR_INVALIDCALL; object<StateBlock>(c)->capture(g_device->state); return D3D_OK; }
uint32_t sb_Apply(ComObject* c) { Lock l(g_lock); if (g_device->recording) return D3DERR_INVALIDCALL; object<StateBlock>(c)->apply(); return D3D_OK; }

uint32_t q_GetType(ComObject* c) { return object<Query>(c)->type; }
uint32_t q_GetDataSize(ComObject* c) { switch (object<Query>(c)->type) { case 10: case 12: return 8; default: return 4; } }
uint32_t q_Issue(ComObject* c, uint32_t flags) {
    Lock l(g_lock);
    auto* q = object<Query>(c);
    if (flags & 2 && q->type != 9) return D3DERR_INVALIDCALL;
    if (q->type == 9 && q->state == Query::Issued && !q->resource->ready) { // the renderer still has to answer the last one; that must not look like the new answer
        add(CommandType::DestroyQuery).query = q->resource;
        q->resource = new QueryResource;
        q->resource->id = g_next_id++;
    }
    if (flags & 2) { // BEGIN
        q->resource->ready = false;
        add(CommandType::QueryBegin).query = q->resource;
        q->state = Query::Building;
    }
    if (flags & 1) {
        if (q->type == 9) {
            if (q->state != Query::Building) { q->resource->ready = false; add(CommandType::QueryBegin).query = q->resource; }
            add(CommandType::QueryEnd).query = q->resource;
        }
        q->state = Query::Issued;
        q->end_frame = g_device->frame_serial;
    }
    return D3D_OK;
}
uint32_t q_GetData(ComObject* c, void* out, uint32_t bytes, uint32_t flags) {
    Lock l(g_lock);
    auto* q = object<Query>(c);
    if (q->state == Query::Building) return D3DERR_INVALIDCALL;
    uint64_t value = 1;                              // events: the picture will be finished in order anyway
    if (q->type == 9 && q->state == Query::Issued) {
        if (!q->resource->ready) {
            if (flags & 1 && q->end_frame == g_device->frame_serial) submit(false);
            if (g_sink && !guest::has_exited()) return S_FALSE;
        }
        value = q->resource->samples;
    }
    if (q->type == 12) value = 1'000'000'000;        // TIMESTAMPFREQ
    if (q->type == 10) value = uint64_t(std::chrono::steady_clock::now().time_since_epoch().count());
    if (q->type == 11) value = 0;
    if (out) std::memcpy(out, &value, std::min(bytes, 8u));
    return D3D_OK;
}
} // namespace

Buffer::Buffer(bool i, uint32_t n, uint32_t u, uint32_t f, uint32_t p)
    : Object(i ? Kind::IndexBuffer : Kind::VertexBuffer), index(i), size(n), usage(u), format(f), pool(p), memory(guest::alloc(n)), dynamic(u & USAGE_DYNAMIC || p == POOL_SYSTEMMEM) {
    ++g_counters.buffers;
    written = g_device->frame_number;
    if (!dynamic) create_resource();
}
void Buffer::create_resource() {
    resource = new BufferResource;
    resource->id = g_next_id++; resource->size = size; resource->index = index; resource->index32 = format == F_INDEX32;
    add(CommandType::CreateBuffer).buffer = resource;
}
bool on_gpu(Buffer& b) {
    if (!b.dynamic) return true;
    if (b.locks) return false;                       // the game may be writing at this moment
    if (b.resource && b.resource_version == b.version) return true;
    if (g_device->frame_number < b.written + b.patience) return false;
    if (!b.resource) b.create_resource();
    Command& u = add(CommandType::UpdateBuffer);
    u.buffer = b.resource;
    u.flags = 1;
    u.bytes = b.size;
    const uint32_t at = put(guest::ptr(b.memory), b.size, 16);
    u.data = at;
    b.resource_version = b.version;
    b.patience = std::min(b.patience * 2, 1000u);
    return true;
}
Buffer::~Buffer() {
    if (resource) add(CommandType::DestroyBuffer).buffer = resource;
    guest::free(memory);
    --g_counters.buffers;
}
Declaration::Declaration(std::vector<VertexElement> e) : Object(Kind::Declaration), elements(std::move(e)), id(g_next_id++) {}
Shader::Shader(Kind k, const uint32_t* code, uint32_t dwords, shader::Info info) : Object(k) {
    static std::map<uint64_t, std::unique_ptr<ShaderResource>> known; // engines create the same shader again and again
    const uint64_t hash = hash_bytes(reinterpret_cast<const std::byte*>(code), size_t(dwords) * 4);
    auto& slot = known[hash];
    if (!slot) {
        slot = std::make_unique<ShaderResource>();
        slot->id = g_next_id++; slot->vertex = k == Kind::VertexShader; slot->code.assign(code, code + dwords); slot->info = std::move(info); slot->hash = hash;
        ++g_counters.shaders;
        log::trace(Cat::Direct3D, "shader {} {} {}.{} hash {:016x}, {} constants", slot->id, slot->vertex ? "vs" : "ps", slot->info.major, slot->info.minor, hash, slot->info.float_constants);
    }
    resource = slot.get();
}
Shader::~Shader() = default;
Query::Query(uint32_t t) : Object(Kind::Query), type(t) { if (t == 9) { resource = new QueryResource; resource->id = g_next_id++; } }
Query::~Query() { if (resource) add(CommandType::DestroyQuery).query = resource; }

void register_resource_vtables() {
    using guest::stdcall_thunk;
    using guest::make_vtable;
#define M(fn) stdcall_thunk<fn>(#fn)
    const std::vector<addr> base{M(query_interface), M(obj_add_ref), M(obj_release), M(get_device)};
    const std::vector<addr> priv{M(SetPrivateData), M(GetPrivateData), M(FreePrivateData)};
    const std::vector<addr> pre{M(SetPriority), M(GetPriority), M(PreLoad)};
    const std::vector<addr> tex{M(t_GetType), M(SetLOD), M(GetLOD), M(GetLevelCount), M(SetAutoGenFilterType), M(GetAutoGenFilterType), M(GenerateMipSubLevels)};
    const auto join = [](std::initializer_list<std::vector<addr>> parts) { std::vector<addr> r; for (const auto& p : parts) r.insert(r.end(), p.begin(), p.end()); return make_vtable(r); };
    set_vtable(Kind::Texture, join({base, priv, pre, tex, {M(t_GetLevelDesc), M(t_GetSurfaceLevel), M(t_LockRect), M(t_UnlockRect), M(t_AddDirtyRect)}}), RTYPE_TEXTURE);
    set_vtable(Kind::Texture, join({base, priv, pre, tex, {M(t_GetLevelDesc), M(c_GetSurface), M(c_LockRect), M(c_UnlockRect), M(c_AddDirtyRect)}}), RTYPE_CUBETEXTURE);
    set_vtable(Kind::Texture, join({base, priv, pre, tex, {M(v_GetLevelDesc), M(v_GetVolumeLevel), M(v_LockBox), M(v_UnlockBox), M(v_AddDirtyBox)}}), RTYPE_VOLUMETEXTURE);
    set_vtable(Kind::Surface, join({base, priv, pre, {M(s_GetType), M(s_GetContainer), M(s_GetDesc), M(s_LockRect), M(s_UnlockRect), M(s_GetDC), M(s_ReleaseDC)}}));
    set_vtable(Kind::Volume, join({base, priv, {M(vo_GetContainer), M(vo_GetDesc), M(vo_LockBox), M(vo_UnlockBox)}}));
    set_vtable(Kind::VertexBuffer, join({base, priv, pre, {M(b_GetType), M(b_Lock), M(b_Unlock), M(vb_GetDesc)}}));
    set_vtable(Kind::IndexBuffer, join({base, priv, pre, {M(b_GetType), M(b_Lock), M(b_Unlock), M(ib_GetDesc)}}));
    set_vtable(Kind::Declaration, join({base, {M(d_GetDeclaration)}}));
    set_vtable(Kind::VertexShader, join({base, {M(sh_GetFunction)}}));
    set_vtable(Kind::PixelShader, join({base, {M(sh_GetFunction)}}));
    set_vtable(Kind::StateBlock, join({base, {M(sb_Capture), M(sb_Apply)}}));
    set_vtable(Kind::Query, join({base, {M(q_GetType), M(q_GetDataSize), M(q_Issue), M(q_GetData)}}));
#undef M
}
} // namespace xmn::d3d9
