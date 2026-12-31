#include "zge/shader_store.h"
#include "zge/device.h"
#include "zge/memory.h"
#include "zge/text.h"
#include "shader/assemble.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <string_view>
#include <vector>

namespace xmn::zge {
using guest::ptr;
using guest::ref;
namespace {
struct ShaderText { ShaderKey key; char text[1]; };      // what is being written
ShaderText& written() { return ref<ShaderText>(original::kShaderText); }
uint32_t& written_instructions() { return ref<uint32_t>(original::kShaderInstructions); }
struct VertexElement { uint16_t stream, offset; uint8_t type, method, usage, index; }; // D3DVERTEXELEMENT9
constexpr uint32_t kFormats = 24, kLastStream = 0xff;
using VertexFormat = VertexElement[10];
const VertexFormat& vertex_format(uint32_t n) { return ref<VertexFormat>(original::kVertexFormats + n * sizeof(VertexFormat)); }
addr& declaration(uint32_t n) { return ref<addr>(original::kDeclarations + n * 4); }
uint32_t format_of(uint32_t vertices) { return (vertices & ShaderKey::Format) >> 9; }

void release(addr object) { port::Original<uint32_t(addr)>::call(ref<addr>(ref<addr>(object) + 8), port::Convention::Stdcall, object); }
// What the text calls the elements of a vertex.
const char* declared(const VertexElement& e) {
    enum Usage : uint8_t { Position = 0, BlendWeight = 1, BlendIndices = 2, Normal = 3, TextureCoordinate = 5, Tangent = 6, TransformedPosition = 9, Colour = 10 };
    static constexpr const char* kCoordinates[] = {"dcl_texcoord0\tv9\n", "dcl_texcoord1\tv10\n", "dcl_texcoord2\tv11\n", "dcl_texcoord3\tv12\n"};
    static constexpr const char* kTangents[] = {" dcl_color0\tv14\n ; DT: Tangent doesn't exist on some video cards dcl_tangent0\tv14\n", " dcl_color1\tv15\n ; DT: Tangent doesn't exist on some video cards dcl_tangent1\tv15\n"};
    switch (e.usage) {
    case Position: case TransformedPosition: return "dcl_position\tv0\n";
    case BlendWeight: return "dcl_blendweight\tv1\n";
    case BlendIndices: return "dcl_blendindices\tv13\n";
    case Normal: return "dcl_normal\tv2\n";
    case Colour: return "dcl_color\tv3\n";
    case TextureCoordinate: return e.index < std::size(kCoordinates) ? kCoordinates[e.index] : "";
    case Tangent: return e.index < std::size(kTangents) ? kTangents[e.index] : "";
    default: return "";
    }
}
// Written by the renderer into kShaderMode for some passes.
enum class ShaderMode : uint32_t { Written = 0, Lit = 1, Whole = 2, LitToo = 3 };
// The shader of a pass with a fixed list of lights, in place of the text of the material.
const char* write_lit_shader(ShaderKey key, const char* text) {
    char* const to = ptr<char>(original::kLitShader);
    copy_text(to, ptr<char>(original::kLitStart));
    if (key.vertices & ShaderKey::FirstLight) {
        for (uint32_t n = 0; n < 3 && key.vertices & ShaderKey::FirstLight << n * 2; ++n) append_text(to, ptr<char>(original::kLitLights[n]));
        append_text(to, ptr<char>(original::kLitDiffuse));
    } else append_text(to, ptr<char>(original::kLitNoLight));
    append_text(to, ptr<char>(key.kind & 0x1000000 ? original::kLitAmbient : original::kLitVertexColour));
    if ((key.vertices & ShaderKey::Format) != ShaderKey::SimpleFormat) append_text(to, ptr<char>(original::kLitTexture));
    if (std::strstr(text, "ShaderFragment_mtl_ReflectVector")) append_text(to, ptr<char>(original::kLitReflection));
    if (std::strstr(text, "ShaderFragment_mtl_ReflectVector_SphereT1")) append_text(to, ptr<char>(original::kLitSphere));
    append_text(to, ptr<char>(original::kLitEnd));
    return to;
}
} // namespace

// ---- assembling. Several codes are kept in turn: every caller is done with one before the next is asked for. They lie in guest memory, because the
// device reads them there, and are taken at the start: inside a comparison the heap must not move. The turn is part of it, so that a
// repeated comparison gets the same place.
namespace {
struct CodeRing {
    static constexpr uint32_t kCodes = 8;
    std::atomic<uint32_t> turn;
    uint32_t padding[3];
    ShaderCode code[kCodes];
};
CodeRing* g_ring;
addr g_code_table;
// The methods of an ID3DXBuffer, of which the original's functions call GetBufferPointer and Release. They change nothing (port.cpp: harmless).
uint32_t code_query(addr, addr, addr) { return 0x80004002; }                // E_NOINTERFACE
uint32_t code_add_ref(addr) { return 1; }
uint32_t code_release(addr) { return 1; }
addr code_words(addr self) { return guest::ref<ShaderCode>(self).code; }
uint32_t code_bytes(addr self) { return guest::ref<ShaderCode>(self).bytes; }
}
void prepare_assembler() {
    if (g_ring) return;
    g_ring = guest::ptr<CodeRing>(guest::alloc(sizeof(CodeRing)));
    g_code_table = guest::make_vtable(std::array{guest::stdcall_thunk<&code_query>("shader_code_query"), guest::stdcall_thunk<&code_add_ref>("shader_code_add_ref"),
        guest::stdcall_thunk<&code_release>("shader_code_release"), guest::stdcall_thunk<&code_words>("shader_code_words"),
        guest::stdcall_thunk<&code_bytes>("shader_code_bytes")});
}
ShaderCode* assemble(std::string_view text) {
    std::vector<uint32_t> words;
    if (!shader::assemble(text, words) || words.size() > std::size(g_ring->code[0].words)) return nullptr;
    ShaderCode& c = g_ring->code[g_ring->turn++ % CodeRing::kCodes];
    c.table = g_code_table;
    c.bytes = uint32_t(words.size() * 4);
    c.code = guest::to_guest(c.words);
    std::ranges::copy(words, c.words);
    return &c;
}

// ---- start and end ----------------------------------------------------------------------------------------------------
void start_shaders() {
    auto& state = ref<addr>(original::kDrawState);
    if (!state) {
        auto* const s = static_cast<ShaderState*>(engine_heap().allocate(16, sizeof(ShaderState)));
        state = guest::to_guest(s->create());
        create_simple_shaders(s);
    }
    create_vertex_formats();
}
int create_simple_shaders(ShaderState* s) {
    const ShaderCode* const made = assemble("vs.1.1\ndcl_position v0\nmov oPos,v0");
    if (!made) return 0;
    for (addr& shader : s->simple_shaders) if (!device::create_vertex_shader(made->code, &shader)) return 0;
    return 1;
}
void create_vertex_formats() {
    for (uint32_t i = 0; i < kFormats; ++i) device::create_vertex_declaration(guest::to_guest(&vertex_format(i)), &declaration(i));
}
int release_shaders(ShaderState* s) {
    const auto drop = [](addr& object) { release(object); object = 0; };
    for (addr& shader : s->simple_shaders) drop(shader);
    for (uint32_t i = 0; i < kFormats; ++i) drop(declaration(i));
    auto& pixel = s->pixel_shaders;
    for (auto* n = pixel.head->left.get(); n != pixel.head.get(); n = pixel.next(n)) release(n->item.value);
    pixel.clear();
    auto& vertex = s->shaders;
    auto& pool = ref<ClassPool>(original::kStoredShaders);
    for (auto* n = vertex.head->left.get(); n != vertex.head.get(); n = vertex.next(n)) {
        StoredShader* const stored = n->item.value.get();
        release(stored->shader);
        *reinterpret_cast<AnyPtr*>(stored) = pool.unused;
        pool.unused = {guest::to_guest(stored)};
    }
    vertex.clear();
    s->stored = 0;
    return 1;
}
void end_shaders(ShaderState* s) {
    auto& names = ref<HashTable>(original::kShaderPieces);
    if (names.buckets) {
        engine_heap().release(names.buckets.get());
        names.buckets = {};
    }
    names.size = 0;
    release_shaders(s);
    s->pixel_shaders.destroy();
    s->shaders.destroy();
}
void register_piece(ShaderPiece* p) {
    auto& names = ref<HashTable>(original::kShaderPieces);
    if (!names.size) zge::create(&names, 32);
    insert(&names, p);
}

// ---- writing and compiling ----------------------------------------------------------------------------------------------
void start_shader(ShaderKey key) {
    written().key = key;
    written().text[0] = 0;
    written_instructions() = 0;
}
void append(const ShaderPiece* p) {
    written_instructions() += p->instructions;
    append_text(written().text, p->text.get());
}
int store_shader(ShaderState* s, uint32_t matrices, uint32_t traits) {
    auto* const stored = static_cast<StoredShader*>(ref<ClassPool>(original::kStoredShaders).take());
    *stored = {0, 0, 0, 0, 0, stored->unknown_14, {0, 0}, 0};
    append_text(written().text, "\nmov oPos, oPosR\n");
    const ShaderKey key = written().key;
    struct Text { char s[0x8400]; };
    const port::Temporary<Text> whole;
    char* const text = whole->s;
    copy_text(text, "vs.1.1\n\n");
    for (const VertexElement& e : vertex_format(format_of(key.vertices))) {
        if (e.stream == kLastStream) break;
        append_text(text, declared(e));
    }
    append_text(text, written().text);
    // The game itself replaces the first shader of this kind.
    const bool replaced = key.kind == 0x50c0012 && (key.vertices == 0 || key.vertices == 0x9588c12);
    const char* const used = replaced ? ptr<char>(original::kReplacementShader) : text;
    stored->shader = compile_vertex_shader(key.kind, key.vertices, used, text_length(used));
    stored->matrices = matrices;
    stored->traits = traits;
    stored->key = key;
    stored->first_constant = 0xff;
    const uint64_t number = key.number();
    *s->shaders.value_of(&number) = {guest::to_guest(stored)};
    ++s->stored;
    return 1;
}
addr compile_vertex_shader(uint32_t kind, uint32_t vertices, const char* text, uint32_t length) {
    const auto mode = ref<ShaderMode>(original::kShaderMode);
    if (mode == ShaderMode::Lit || mode == ShaderMode::LitToo) {
        text = write_lit_shader({kind, vertices}, text);
        length = text_length(text);
    } else if (mode == ShaderMode::Whole) {
        text = ptr<char>(original::kWholeShader);
        length = text_length(text);
    }
    // 0x838574 says whether there are shaders: 1 from the start, and written once, with 1 (0x61f4f3), whatever the graphics card can do.
    // Without them the original compiles an empty one here.
    const ShaderCode* const made = assemble({text, length});
    if (!made) return 0;
    const port::Temporary<addr> shader;
    device::create_vertex_shader(made->code, &*shader);
    return *shader;
}
addr compile_pixel_shader(const char* text) {
    const ShaderCode* const made = assemble(text);
    if (!made) {
        copy_text(written().text, text);
        return 0;
    }
    const port::Temporary<addr> shader;
    device::create_pixel_shader(made->code, &*shader);
    return *shader;
}
void create_blend_shader() {
    const ShaderCode* const made = assemble(ptr<char>(original::kBlendText));
    if (!made) return;
    device::create_pixel_shader(made->code, ptr<addr>(original::kBlendShader));
}

// ---- choosing -------------------------------------------------------------------------------------------------------------
void ShaderState::forget_shader() {
    key = ref<ShaderKey>(original::kNoShader);
    for (uint32_t& one : scale_is_one) one = 1;
    shader = {};
    ++round;
    constants_used = 0;
    used_vertices = used_indices = ~0u;
}
int ShaderState::use_shader(uint32_t kind, uint32_t vertices, uint32_t send) {
    const ShaderKey wanted{kind, vertices};
    if (key.number() == wanted.number()) {
        if (send) send_matrices(shader->matrices);
        return 1;
    }
    const uint64_t number = wanted.number();
    auto* const found = shaders.find(&number);
    if (found == shaders.head.get()) return 0;
    StoredShader* const s = found->item.value.get();
    constexpr uint32_t kRoom = 130;                      // constants for all shaders of a round
    if (s->first_constant == 0xff || s->round != round) {
        if (s->constants + constants_used > kRoom) {
            constants_used = 0;
            ++round;
        }
        s->round = round;
        s->first_constant = uint8_t(constants_used);
        constants_used += s->constants + 1;
    }
    device::set_vertex_declaration(declaration(format_of(vertices)));
    device::set_vertex_shader(s->shader);
    key = wanted;
    shader = found->item.value;
    if (send) send_matrices(s->matrices);
    return 1;
}
int ShaderState::use_stored_pixel_shader(uint32_t number) {
    if (pixel_shader == number) return 1;
    if (number == ~0u) device::set_pixel_shader(0);
    else {
        const auto* const found = pixel_shaders.find(&number);
        if (found == pixel_shaders.head.get()) return 0;
        device::set_pixel_shader(found->item.value);
    }
    pixel_shader = number;
    return 1;
}
void ShaderState::use_pixel_shader(const ShaderPiece* p) {
    if (!p) { use_stored_pixel_shader(~0u); return; }
    const uint32_t number = p->number;
    if (use_stored_pixel_shader(number)) return;
    const addr made = compile_pixel_shader(p->text.get());
    *pixel_shaders.value_of(&number) = made;
    use_stored_pixel_shader(number);
}
} // namespace xmn::zge
