#include "zge/draw_list.h"
#include "zge/device.h"
#include "zge/math.h"
#include "zge/original.h"
#include "zge/shader_state.h"
#include "zge/shapes.h"
#include <cstring>

namespace xmn::zge {
using guest::ptr;
using guest::ref;
namespace {
constexpr float kFar = 100000;
constexpr uint32_t kQuads = 8, kTriangleList = 4, kTriangleStrip = 5;
Heap& heap() { return ref<Heap>(original::kDrawHeap); }
AnyPtr& heap_memory() { return ref<AnyPtr>(original::kDrawHeapMemory); }
PointerArray* lists() { return ptr<PointerArray>(ref<addr>(original::kDrawLists)); }
void rewind(DrawCommands* c) {
    c->at = c->data;
    c->texture = ~0u;
    c->unknown_20 = kFar;
}
Ptr<uint8_t> aligned(Ptr<uint8_t> p, uint32_t to) { return {(p.value + to - 1) & ~(to - 1)}; }
void write(DrawCommands* c, DrawCommands::Command command) {
    c->last = c->at;
    uint8_t* const p = c->at.get();
    p[0] = command;
    p[1] = p[2] = p[3] = 0;
}
template <class T> void write_value(DrawCommands* c, T v) { // behind the command
    c->at = aligned({c->at.value + 4}, 4);
    std::memcpy(c->at.get(), &v, 4);
    c->at.value += 4;
}
template <class T> T read_value(DrawCommands* c) {
    c->at = aligned({c->at.value + 4}, 4);
    const T v = *reinterpret_cast<const T*>(c->at.get());
    c->at.value += 4;
    return v;
}
DrawCommands* create_commands(uint32_t bytes) {
    auto* const c = static_cast<DrawCommands*>(engine_heap().allocate(16, sizeof(DrawCommands)));
    return c ? init_commands(c, bytes) : nullptr;
}
void prepare(uint32_t texture, const Matrix* place) {
    shader_state()->set_world(const_cast<Matrix*>(place)); // sets its fourth column, and the original does that to the matrix of the caller
    const uint32_t pass[2] = {0, 0x8800};
    use_shape_material(pass, guest::ptr<Material>(texture ? texture : ref<uint32_t>(original::kNoTexture)), 0);
}
} // namespace
void draw(const DrawVertices* v, uint32_t texture, const Matrix* place) {
    switch (v->shape) {
    case DrawVertices::Triangles:
        prepare(texture, place);
        device::draw(kTriangleList, v->count / 3u, v->vertex, sizeof(DrawVertex));
        break;
    case DrawVertices::Strip:
        prepare(texture, place);
        device::draw(kTriangleStrip, uint32_t(v->count) - 2, v->vertex, sizeof(DrawVertex));
        break;
    case DrawVertices::Quads: draw(kQuads, v->vertex, v->count, texture, place); break;
    default: break;
    }
}

// ---- heap ------------------------------------------------------------------------------------------------------------------
void set_draw_heap_size(uint32_t bytes) { ref<uint32_t>(original::kDrawHeapBytes) = bytes; }
void start_draw_heap() {
    if (heap_memory()) return;
    const uint32_t bytes = ref<uint32_t>(original::kDrawHeapBytes);
    const addr memory = guest::to_guest(bytes ? engine_heap().allocate(16, bytes) : nullptr);
    heap_memory() = {memory};
    heap().create(memory, memory + bytes, ptr<char>(original::kDrawHeapName));
}
void end_draw_heap() {
    if (!heap_memory()) return;
    heap().close();
    engine_heap().release(heap_memory().get());
    heap_memory() = {};
}
int start_draw_lists() {
    ref<uint32_t>(original::kDrawHeapMemory) = 0;
    ref<uint32_t>(original::kDrawListsReady) = 1;
    ref<addr>(original::kDrawLists) = guest::to_guest(create_array(0x200));
    return 1;
}
int end_draw_lists() {
    if (!ref<uint32_t>(original::kDrawListsReady)) return 1;
    destroy(lists());
    ref<addr>(original::kDrawLists) = 0;
    if (heap_memory()) {
        heap().reset();
        engine_heap().release(heap_memory().get());
        heap_memory() = {};
    }
    ref<uint32_t>(original::kDrawListsReady) = 0;
    return 1;
}

// ---- vertices ------------------------------------------------------------------------------------------------------------------
DrawVertices* create_vertices(uint32_t shape, uint32_t unknown_0c, uint32_t count) {
    const uint32_t bytes = offsetof(DrawVertices, vertex) + count * sizeof(DrawVertex);
    auto* const v = static_cast<DrawVertices*>(heap().allocate(16, bytes));
    if (!v) return nullptr;
    std::memset(static_cast<void*>(v), 0, bytes);
    v->unknown_0c = unknown_0c;
    v->count = uint16_t(count);
    v->unknown_04 = 20;
    v->shape = shape;
    return v;
}
void destroy(DrawVertices* v) { heap().release(v); }
void set_vertices_number(DrawVertices* v, float n) { v->unknown_04 = n; }
void set_vertex_colour(DrawVertices* v, uint32_t index, const uint8_t* c) { v->vertex[index].colour = uint32_t(c[3]) << 24 | uint32_t(c[0]) << 16 | uint32_t(c[1]) << 8 | c[2]; }

// ---- lists --------------------------------------------------------------------------------------------------------------------
DrawList* create_draw_list(uint32_t, uint32_t textures, uint32_t matrices, uint32_t blocks, uint32_t vertices) {
    auto* const l = static_cast<DrawList*>(heap().allocate(16, sizeof(DrawList)));
    if (!l) return nullptr;
    *l = {};
    l->unknown_flags = 0x10;
    const uint32_t bytes = (textures + vertices) * 32 + blocks * 144 + matrices * 80 + 16;
    auto* const b = static_cast<DrawListBuffers*>(engine_heap().allocate(16, sizeof(DrawListBuffers)));
    l->buffers = ptr_to(init_buffers(bytes, b));
    return l;
}
DrawCommands* init_commands(DrawCommands* c, uint32_t bytes) {
    c->data = {guest::to_guest(bytes ? engine_heap().allocate(16, bytes) : nullptr)};
    c->bytes = bytes;
    rewind(c);
    return c;
}
DrawListBuffers* init_buffers(uint32_t bytes, DrawListBuffers* b) {
    b->both[0] = ptr_to(create_commands(bytes));
    b->both[1] = ptr_to(create_commands(bytes));
    return b;
}
void release_commands(DrawListBuffers* b) {
    for (const auto c : b->both) if (c) {
        engine_heap().release(c->data.get());
        operator_delete(c.get());
    }
}
void destroy(DrawList* l) {
    if (l->listed) remove(lists(), l);
    if (DrawListBuffers* const b = l->buffers.get()) {
        release_commands(b);
        operator_delete(b);
    }
    heap().release(l);
}
int begin(DrawList* l) {
    if (!l->listed) {                                   // else it was not drawn yet
        l->second = !l->second;
        l->listed = 1;
        append(lists(), l);
    }
    DrawListBuffers* const b = l->buffers.get();
    b->filled = b->both[l->second];
    rewind(b->filled.get());
    l->filled = b->filled;
    return 1;
}
void end(DrawList* l) {
    write(l->filled.get(), DrawCommands::End);
    l->filled->at = {};
    l->filled = {};
}
void place(DrawList* l, const Matrix* m) {
    DrawCommands* const c = l->filled.get();
    write(c, DrawCommands::Placed);
    c->at = aligned({c->at.value + 4}, 16);
    std::memcpy(c->at.get(), m, sizeof *m);
    c->at.value += sizeof *m;
}
void use_texture(DrawList* l, uint32_t texture) {
    DrawCommands* const c = l->filled.get();
    if (texture == c->texture) return;
    c->texture = texture;
    write(c, DrawCommands::Texture);
    write_value(c, texture);
}
void add(DrawList* l, const DrawVertices* v) {
    write(l->filled.get(), DrawCommands::Vertices);
    write_value(l->filled.get(), guest::to_guest(v));
}

// ---- drawing --------------------------------------------------------------------------------------------------------------------
void draw(const DrawList* l) {
    static const bool skipped = port::skipped("zge::DrawList.draw"); // for comparisons without Direct3D
    if (!skipped) draw(l->buffers->both[l->second].get());
}
void draw(DrawCommands* c) {
    rewind(c);
    const Matrix* where = nullptr;
    uint32_t texture = 0;
    while (*c->at != DrawCommands::End) switch (*c->at) { // the numbers without a command make the original hang, too
    case DrawCommands::Texture: texture = read_value<uint32_t>(c); break;
    case DrawCommands::List: draw(read_value<Ptr<DrawCommands>>(c).get()); break;
    case DrawCommands::Vertices: draw(read_value<Ptr<DrawVertices>>(c).get(), texture, where); break;
    case DrawCommands::Placed: {
        const Ptr<uint8_t> m = aligned({c->at.value + 4}, 16);
        where = reinterpret_cast<const Matrix*>(m.get());
        c->at.value = m.value + sizeof(Matrix);
        break;
    }
    default: break;
    }
}
void draw(uint32_t shape, const DrawVertex* v, uint32_t count, uint32_t texture, const Matrix* m) {
    prepare(texture, m);
    uint32_t type = shape, primitives = 0;
    switch (shape) {                                    // D3DPT_
    case 1: primitives = count; break;
    case 2: primitives = count / 2; break;
    case 3: primitives = count - 1; break;
    case 4: primitives = count / 3; break;
    case 5: case 6: primitives = count - 2; break;
    case kQuads: {
        auto* to = ptr<DrawVertex>(original::kQuadRoom);
        type = kTriangleList;
        primitives = count / 4 * 2;
        if (count >= 4) {
            for (uint32_t i = 0; i < count / 4; ++i, v += 4) for (const int corner : {0, 1, 2, 0, 2, 3}) *to++ = v[corner];
        }
        v = ptr<DrawVertex>(original::kQuadRoom);
        break;
    }
    default: type = 1; break;
    }
    device::draw(type, primitives, v, sizeof(DrawVertex));
}
} // namespace xmn::zge
