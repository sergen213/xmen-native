#pragma once
// How a material is drawn. Each kind is a class of the original (XBoxMaterial_...), of which there is one object. It sets the states of the graphics card,
// writes the vertex shader if nobody has needed this one before, and chooses the pixel shader.
#include "zge/material.h"
#include "zge/shader_store.h"

namespace xmn::zge {
struct MaterialKind {
    enum Slot : uint32_t { Type = 1, Features = 2, Layers = 5, Begin = 6, Set = 7, Draw = 8, End = 9, WriteShader = 10, WriteDepthShader = 11, WriteUnknownShader = 12, WriteScreenShader = 13, ChoosePixels = 14 };
    enum Pass : uint32_t { DepthPass = 0, RipplePass = 1, ScreenPass = 5, OneTexture = 4 };
    addr table;
    uint32_t pass;                                       // while set() runs
    uint8_t first, layers, unknown_0a[2];
    Ptr<Material> material;

    uint32_t type() { return port::virtual_call<uint32_t>(this, Type); }
    uint32_t features(const Material* m) { return port::virtual_call<uint32_t>(this, Features, m); }
    uint8_t layer_count() { return port::virtual_call<uint8_t>(this, Layers); }
    void begin() { port::virtual_call<void>(this, Begin); }
    void set(const Material* m, uint32_t kind, uint32_t vertices, uint32_t first_layer) { port::virtual_call<void>(this, Set, m, kind, vertices, first_layer); }
    void draw(const Material* m, uint32_t kind, uint32_t vertices) { port::virtual_call<void>(this, Draw, m, kind, vertices); }
    void end() { port::virtual_call<void>(this, End); }
    void choose_pixels(const Material* m, uint32_t kind, uint32_t vertices) { port::virtual_call<void>(this, ChoosePixels, m, kind, vertices); }
};
static_assert(sizeof(MaterialKind) == 0x10);
struct MaterialKinds {                                   // a material may be drawn several times
    Ptr<MaterialKind> parts[4];
    uint8_t first[4];                                    // layer
    uint8_t unknown_14, count, unknown_16[2];
};
static_assert(sizeof(MaterialKinds) == 0x18);
const WaveSettings* wave_settings(const Material*);      // 0: it has others

// ---- drawing with a material ----
int use_material(uint32_t part, Material*, uint32_t kind, uint32_t vertices, uint32_t alpha); // always 1
void draw_with(const Material*, uint32_t part, uint32_t kind, uint32_t vertices, uint32_t plain); // plain: with the standard material
int use_and_draw(Material*, uint32_t part, uint32_t kind, uint32_t vertices, uint8_t a, uint8_t b, uint8_t c, uint8_t d, uint32_t plain); // four alphas, multiplied. Always 1
void forget_material();                                  // the next one is set in any case
uint32_t parts_of(const Material*);
uint32_t type_of(const Material*);
int set_up(MaterialKinds*, uint32_t part, Material*, uint32_t kind, uint32_t vertices); // everything but the shader. 0: there is no such part
void set_depth(const Material*);
void set_alpha_test(const Material*);
void choose_kind(Material*);                             // from its type in the file and its look
int copy_matrices(const Material* from, Material* to);   // always 1
void reset(Material*);
struct TextureUse { uint8_t unknown_00, adds, blend, wrap; uint32_t unknown_04, name; Ptr<Texture> texture; }; // adds: bit 0; name: of the material
void set_texture_use(Material*, const TextureUse*);

// ---- textures ----
void bind_texture(Texture*, uint32_t n, const Material*); // material may be 0
void bind_target(uint32_t n, addr picture);              // something that was drawn before

// ---- the text of a vertex shader ----
struct ShaderWriter {
    Ptr<const Material> material;
    Ptr<const ShaderKey> key;
    uint32_t traits, matrices;                          // for store_shader()
    uint32_t lit, moves_first, moves_second;             // the first two textures
    Ptr<ShaderState> state;

    void start(const Material*, const ShaderKey*);       // the text is empty
    uint32_t pass() const { return (key->vertices & ShaderKey::Pass) >> 15; }
    bool has_texture() const { return (key->vertices & ShaderKey::Format) != ShaderKey::SimpleFormat; }
    void add(addr piece);                                // where the pointer to it is
    void need_place();                                   // the matrices that nearly every shader needs
    void add_place();
    void add_normal();
    void add_lights(uint32_t count, uint8_t kinds);      // kinds: bits by type of the light
    void add_colour();
    void add_texture();
    void add_two_textures();
    void add_reflection();                               // behind the first texture
    void add_waves();
    void add_ripple_place();
    void add_ripple_normal();
    void end_with_distance();                            // for a material that fades with it
    int store();                                         // always 1
};
static_assert(sizeof(ShaderWriter) == 0x20);
} // namespace xmn::zge
