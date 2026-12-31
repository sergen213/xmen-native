// Materials come and go, and what others set on them.
#include "zge/textures.h"
#include "zge/chunk_file.h"
#include "zge/device.h"
#include "zge/geometry.h"
#include "zge/material_file.h"
#include "zge/math.h"
#include "zge/memory.h"
#include "zge/original.h"
#include "zge/renderer.h"
#include "zge/shader_state.h"
#include "zge/text.h"
#include "zge/xbox_material.h"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace xmn::zge {
using guest::ptr;
using guest::ref;
namespace {
constexpr addr kStarted = 0x4a56880, kPool = 0x4a56884, kUnknownState = 0x4aa8868, kNumber = 0x4aaf62c;
constexpr addr kFirstColours = 0x85d200, kFirstSpecular = 0x4aaf514;
Pool* pool() { return ptr<Pool>(ref<addr>(kPool)); }

// The index-th material that fits; it and its number stay in static memory.
template <class Fits> Material* find(uint32_t name, uint32_t index, Fits fits) {
    struct Search { uint32_t name, index; addr found; };
    auto& s = ref<Search>(0x4a56894);
    s = {name, index, 0};
    for (Link* l = pool() ? pool()->used.first.get() : nullptr; l; l = l->next.get()) {
        auto* const m = reinterpret_cast<Material*>(static_cast<PoolLink*>(l) + 1);
        if (!m->users || !fits(m) || s.index--) continue;
        s.found = guest::to_guest(m);
        return m;
    }
    return nullptr;
}
} // namespace

int start_materials() {
    constexpr uint32_t kKinds = 5, kNumbers = 6, kPerChunk = 0x680; // kNumbers: behind the pool, among them those of find()
    constexpr addr kDeleteMaterial = 0x46c410, kDefaultMaterial = 0x4aaf628;
    struct Chunk { char name[5]; addr read; };          // "MTL2": read_material_chunks(), "MTLD": read_texture_layer()
    static constexpr Chunk kChunks[kKinds] = {{"MATI", 0x6d6400}, {"MTL2", 0x46bf60}, {"MTLD", 0x46bfc0}, {"MTLS", 0x46c0a0}, {"MTLT", 0x46c150}};
    std::memset(ptr(kPool), 0, (1 + kNumbers) * 4);
    ref<uint32_t>(kStarted) = 1;
    ref<Ptr<Pool>>(kPool) = ptr_to(create_pool(sizeof(Material), kPerChunk, 0, 0, kDeleteMaterial));
    for (const Chunk& c : kChunks) {
        uint32_t id;
        std::memcpy(&id, c.name, sizeof id);
        add_chunk_handler(id, c.read);
    }
    ref<uint32_t>(kUnknownState) = 1;
    Material* const m = create_material();               // for what has none
    ref<Ptr<Material>>(kDefaultMaterial) = ptr_to(m);
    ++m->textures;
    m->flags = uint16_t((m->flags & ~0x40u) | 0x20);
    forget_material();
    start_material_changes();
    return 1;
}
int end_materials() {
    if (ref<uint32_t>(kStarted)) {
        ref<uint32_t>(kUnknownState) = 0;
        destroy(pool());
        ref<uint32_t>(kStarted) = 0;
        end_material_changes();
    }
    return 1;
}
Material* create_material() {
    constexpr uint32_t kNumbers = 0xffe;                 // materials are drawn in the order of these, if nothing else tells them apart
    auto* const m = static_cast<Material*>(take(pool()));
    std::memset(static_cast<void*>(m), 0, sizeof *m);
    m->flags = 0x100;
    m->type = 5;
    m->users = 1;
    reset(m);
    uint32_t& number = ref<uint32_t>(kNumber);
    if (number > kNumbers) number = 0;
    m->unknown_2c = 1.0f;
    m->order = (m->order & 0xff000000) | (number++ & 0xfff);
    std::memcpy(m->diffuse, ptr(kFirstColours), sizeof m->diffuse + sizeof m->second_colour);
    std::memcpy(m->specular, ptr(kFirstSpecular), sizeof m->specular);
    m->shine_power = 1.0f;
    return m;
}
int release(Material* m) {
    if (--m->users) return 0;
    throw_away(m, Thrown::Material);
    return 1;
}
int delete_material(Material* m) {
    for (uint32_t i = 0; i < m->textures; ++i) if (Texture* const t = m->layers[i].texture.get()) drop_texture(t);
    if (Buffer* const b = m->values.get(); b && !--b->users) engine_heap().release(b);
    release_changes(m);
    for (Ptr<Matrix>& a : m->matrices) if (a) { engine_heap().release(a.get()); a = {}; }
    give_back(pool(), m);
    return 1;
}
int read_material_chunks(ChunkReader* r, void* context) {
    constexpr uint32_t kMaterialRead = 0x4a56890;       // who is told: the reader of a level, a mesh or an emitter
    Material* const m = create_material();
    if (!m) return 0;
    if (!enter_chunk(r)) {
        delete_material(m);
        return 0;
    }
    {
        const port::Deeper inner(16);
        read_chunks(r, m);
    }
    leave_chunk(r);
    if (const Callback<void(Material*, void*)> read{ref<addr>(kMaterialRead)}) read.at_depth(20, m, context);
    return 1;
}
int read_texture_layer(ChunkReader* r, Material* m) {
    struct Chunk { TextureUse use; uint8_t diffuse[4]; };
    static_assert(sizeof(Chunk) == 0x14);
    const port::Temporary<Chunk> in_file;                // where the file reader can write
    Chunk& c = *in_file;
    c = {};                                              // the files give all of it
    r->read(static_cast<void*>(&c), std::min<uint32_t>(r->level->child_bytes, sizeof c));
    m->flags = uint16_t((m->flags & ~uint32_t(Material::Adds)) | (c.use.adds & 1) << 7);
    m->name = c.use.name;
    set_texture_use(m, &c.use);
    std::memcpy(m->diffuse, c.diffuse, sizeof c.diffuse);
    const uint32_t name = guest::to_guest(m->layers[0].texture.get()); // the file has the name of the picture there
    add_texture(m, name ? find_texture(name) : nullptr);
    return 1;
}
int set_material_opacity(Material* m, uint32_t, uint32_t kind, uint32_t value) {
    enum : uint32_t { SecondLayer = 1, Whole = 2 };
    static const float kPart = 0.00392156886f, kWhole = 255.0f;
    if (!m || (kind != SecondLayer && kind != Whole)) return 0;
    const x87 part = x87(value) * kPart;
    if (kind == SecondLayer) m->layers[1].flags = (m->layers[1].flags & ~0xffu) | uint8_t(int32_t(part * kWhole));
    else m->alpha = uint8_t(int32_t(x87(m->layers[0].flags & 0xff) * kPart * part * kWhole));
    return 1;
}
uint32_t* material_opacity(const Material* m, uint32_t, uint32_t kind) {
    constexpr addr kAnswer = 0x4abf3e4;
    uint32_t& answer = ref<uint32_t>(kAnswer);
    answer = 0;
    if (!m) return nullptr;
    if (kind == 1) answer = m->alpha;
    return &answer;
}
int read_material_rows(ChunkReader* r, Material* m) {
    const uint32_t bytes = r->level->child_bytes & 0x3ff;
    const port::Temporary<BufferForm> form;
    *form = {(bytes | 0x400) << 6 | 0xc, 0};             // the original takes two low bits from a word it never set
    Buffer* const rows = create_buffer(&*form);
    m->values = {guest::to_guest(rows)};
    rows->name = name_hash(0, "MTL");
    if (const uint32_t count = rows->form.form >> 6 & 0x3ff) r->read(ptr(rows->rows), count);
    return 1;
}
int read_material_chunk(ChunkReader* r, Material* m) {
    const uint32_t bytes = r->level->child_bytes;
    auto* const file = static_cast<uint8_t*>(bytes ? engine_heap().allocate_high(16, bytes) : nullptr);
    r->read(static_cast<void*>(file), bytes);
    read_material(m, file);
    engine_heap().release(file);
    return 1;
}
void add_texture(Material* m, Texture* t) {
    constexpr uint8_t kSetIsOld = 8;
    MaterialLayer& l = m->layers[uint8_t(m->textures++)];
    l.flags &= ~(0x3fu << MaterialLayer::Source);
    l.texture = {guest::to_guest(t)};
    if (t) ++t->users;
    m->look |= Material::ChooseKind;
    if (m->textures != 1 || !t) return;
    m->flags = uint16_t(t->flags & 1 ? m->flags | 4 : m->flags & ~4);
    if (m->set) m->set->flags |= kSetIsOld;
}
Material* find_material_with(uint32_t texture, uint32_t index) { return find(texture, index, [=](const Material* m) { return m->layers[0].texture && m->layers[0].texture->name == texture; }); }
Material* find_material(uint32_t name, uint32_t index) { return find(name, index, [=](const Material* m) { return m->name == name; }); }
Material* find_material(const MaterialSet* s, uint32_t name) {
    const auto* const all = reinterpret_cast<const Ptr<Material>*>(s + 1);
    for (uint32_t i = s->count; i-- > 0;) if (all[i] && all[i]->name == name) return all[i].get();
    return nullptr;
}
uint16_t material_count(const MaterialSet* s) { return s->count; }
void set_material_state(Material* m, uint32_t state, uint32_t value, uint8_t layer) {
    enum : uint32_t { SeesThrough = 0, Depth = 4, WritesDepth = 5, Blend = 6, Sides = 8, Cull = 12, Wrap = 13, WrapDown = 14, Cutout = 17, Clamp = 19, ClampDown = 20 };
    const auto put = [](auto& to, uint32_t bits, uint32_t shift, uint32_t v) { to = std::remove_reference_t<decltype(to)>((to & ~bits) | (v << shift & bits)); };
    uint32_t& in_layer = m->layers[layer].flags;
    constexpr uint32_t kWrapU = 7 << MaterialLayer::WrapU, kWrapV = 7 << MaterialLayer::WrapV;
    switch (state) {
    case SeesThrough: put(m->flags, 8, 3, value); break;
    case Depth: put(m->look, Material::TestDepth, 1, value); break;
    case WritesDepth: put(m->look, Material::WriteDepth, 2, value); break;
    case Blend:
        m->blend = uint8_t(value);
        put(m->flags, 8, 3, m->blend != 0);
        break;
    case Sides: put(m->flags, Material::BothSides, 4, value); break;
    case Cull: put(m->flags, 3 << Material::CullShift, Material::CullShift, value); break;
    case Wrap: put(in_layer, kWrapU, MaterialLayer::WrapU, value); break;
    case WrapDown: put(in_layer, kWrapV, MaterialLayer::WrapV, value); break;
    case Cutout: put(m->look, Material::Cutout, 8, value); break;
    case Clamp: if (value < 2) put(in_layer, kWrapU, MaterialLayer::WrapU, value); break;
    case ClampDown: if (value < 2) put(in_layer, kWrapV, MaterialLayer::WrapV, value); break;
    }
    m->look |= Material::ChooseKind;
    m->order &= 0xff000fff;
}
Material* copy(const Material* from) {
    Material* const m = create_material();
    if (!m) return nullptr;
    std::memcpy(static_cast<void*>(m), from, sizeof *m);
    m->users = 1;
    m->values = {};
    for (uint32_t i = 0; i < from->textures; ++i) if (Texture* const t = m->layers[i].texture.get()) ++t->users;
    if (from->values) m->values = ptr_to(copy(from->values.get()));
    if (from->changes) copy_changes(from, m);
    restart_changes(const_cast<Material*>(from));
    copy_matrices(from, m);
    return m;
}
void set_added_particles(float v) { ref<float>(0x85d214) = v; }
void set_merged_particles(float v) { ref<float>(0x85d218) = v; }
void set_subtracted_particles(float v) { ref<float>(0x85d21c) = v; }

// For pictures in front of everything: menus, texts.
void set_flat_states() {
    using namespace device;
    enum : uint32_t { Wrap = 1, Clamp = 3, Linear = 2, Point = 1, Modulate = 4, FromTexture = 2, FromVertex = 0, Disable = 1, ColourWrite = 168, BlendOperation = 171, DepthBias = 195 };
    constexpr addr kAlways = 0x8e0400;
    for (uint32_t i = 0; i < 4; ++i) if (texture(i) || ref<uint8_t>(kAlways)) set_texture(i, 0);
    shader_state()->use_texture_scale(0, 0);
    shader_state()->use_texture_scale(1, 0);
    set_state(ColourWrite, 15);
    set_state(ZEnable, 0);
    set_state(ZWrite, 0);
    set_state(AlphaBlend, 1);
    set_state(AlphaFunction, Always);
    set_state(BlendOperation, 1);
    set_state(SourceBlend, SourceAlpha);
    set_state(TargetBlend, InverseSourceAlpha);
    set_state(CullMode, 1);
    for (uint32_t i = 0; i < 2; ++i) { set_sampler(i, AddressU, Clamp); set_sampler(i, AddressV, Clamp); }
    set_stage(0, ColourOperation, Modulate);
    set_stage(0, ColourArgument1, FromTexture);
    set_stage(0, ColourArgument2, FromVertex);
    set_stage(0, AlphaOperation, Modulate);
    set_stage(0, AlphaArgument1, FromTexture);
    set_stage(0, AlphaArgument2, FromVertex);
    for (uint32_t i = 0; i < 2; ++i) { set_sampler(i, MinifyFilter, Linear); set_sampler(i, MagnifyFilter, Linear); set_sampler(i, MipFilter, Point); }
    for (uint32_t i = 1; i < 4; ++i) { set_stage(i, ColourOperation, Disable); set_stage(i, AlphaOperation, Disable); }
    set_state(DepthBias, 0);
}
} // namespace xmn::zge
