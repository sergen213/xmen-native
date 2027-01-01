#pragma once
// What the vertex and pixel shaders of the game work with: matrices, lights and other constants. A matrix goes to the graphics card when
// a shader is chosen that needs it and it has changed since.
//
// The shaders are always on (0x838574 is 1 from the start, and nobody clears it), so nothing here serves the fixed pipeline. Only the
// world matrix still reaches it, together with those of set_transform().
#include "zge/entity.h"
#include "zge/ordered_map.h"

namespace xmn::zge {
struct ShaderKey {
    uint32_t kind;                                       // lower 24 bits: features. 0x1000000: ignores the colours of the vertices, 0x2000000: only for skins
    uint32_t vertices;                                   // see the enum
    enum : uint32_t { Format = 0x3f << 9, SimpleFormat = 1 << 9, Pass = 0xf << 15, LightCount = 7 << 19, FirstLight = 3 << 22 }; // 2 bits for each light: 1 far away, 2 a point, 3 a spot
    uint64_t number() const { return uint64_t(vertices) << 32 | kind; }
};
struct StoredShader;
struct ShaderPiece;
enum class Pixel : uint8_t;
struct ShaderState {
    // Those from InverseWorld on are computed from the first four, but for the last two.
    enum MatrixName : uint32_t { World, View, Camera, Projection, InverseWorld, InverseWorldColumns, WorldToScreen, WorldView, ViewToScreen, InverseWorldView, Sphere, Texture0, Texture1, kMatrices };
    enum Constant : uint32_t {
        Ambient = 3, Halves = 4, Numbers5 = 5, DepthRange = 6, Numbers7 = 7, CameraPlace = 8, ToScreen = 10, Inverse = 14, ToWorld = 18, WaveB = 22, Fog = 23, WaveD = 24, TextureMatrix = 30,
        TextureScale = 38, Wave = 40, WaveOffsets = 41, WaveSecond = 44, Diffuse = 49, Quarters = 50, SineA = 51, SineB = 52, ViewProjection = 53, WaveC = 68, Screen = 76, Numbers77 = 77,
        ViewportSize = 78, ViewportScale = 79, Lights = 80,             // four for each
    };
    addr used_vertices, used_indices;                    // buffers, by the lists that are sorted by material; ~0: unknown
    ShaderKey key;                                       // of the shader that is set; ~0: none
    Ptr<StoredShader> shader;
    OrderedMap<uint64_t, Ptr<StoredShader>> shaders;     // +14, by ShaderKey::number()
    uint32_t unknown_20;
    OrderedMap<uint32_t, addr> pixel_shaders;            // +24, by ShaderPiece::number
    uint32_t unknown_30;
    addr simple_shaders[20];                             // +34
    uint32_t unknown_84[3];
    Vector texture_scale[2];                             // +90: x, y of the first texture, z, w of the second, and so on
    Vector light_colours[4];
    uint32_t scale_is_one[4];                            // +f0
    Vector viewport_size, viewport_scale;                // +100
    Vector ambient;
    uint32_t stored;                                     // shaders ever made
    float unknown_134[4];
    Matrix matrices[kMatrices];                          // +144
    Vector unknown_484[96];
    Vector constants[96];                                // +a84: what the graphics card has
    Vector unknown_1084[192];
    uint32_t identities, stale, unsent;                  // +1c84, bits by MatrixName: is the identity, has to be computed, sent
    uint32_t unknown_1c90[3];
    uint8_t unknown_1c9c[4];
    uint32_t round, constants_used;                      // +1ca0
    uint32_t pixel_shader;                               // ShaderPiece::number, ~0: none
    uint32_t unknown_1cac;

    ShaderState* create();
    void send_first_constants();
    // ---- matrices ----
    Matrix* matrix(uint32_t which);                      // up to date
    void set_matrix(const Matrix*, uint32_t which);      // 0: the identity
    void set_transform(Matrix*, uint32_t direct3d_type); // tells the fixed pipeline, too. The fourth column becomes that of a movement, but for the projection
    void set_world(Matrix*);                             // the same for the world, and it is sent at once
    void send_matrices(uint32_t needed);                 // bits by MatrixName
    // ---- lights ----
    void set_far_light(uint32_t n, const Vector* direction, const Vector* colour);
    void set_point_light(const Light*, const Vector* tint, uint32_t n); // tint may be 0
    void set_spot_light(const Vector* tint, uint32_t n, const Light*);
    void set_ambient(const Light*, const Vector* tint, float alpha);    // no light: the old one with this alpha
    ShaderKey* set_lights(const Vector* tint, ShaderKey* key, uint32_t kind, uint32_t vertices, const Ptr<Light>* lights, int32_t count); // and says in the key which they are; returns it
    // ---- other constants ----
    void set_constants(int32_t first, const Vector*, uint32_t count);
    void set_constant(uint32_t n, const Vector& v) { set_constants(int32_t(n), &v, 1); }
    Vector* constant(uint32_t n) { return &constants[n]; }
    void send_all_constants();
    void use_texture_scale(uint8_t texture, uint32_t is_one); // texture 0xff: all are 1 already
    void set_depth_range(float near, float far);
    void set_fog(float);
    void set_diffuse(const uint8_t* rgba);               // alpha 0: white
    void set_shiny_diffuse(const uint8_t* rgba, float shine); // the same with the shine as its fourth number
    void set_specular(const uint8_t* rgba, float power);      // in the constant of the screen numbers
    void set_screen_size(float z, float w);
    void set_soft_range(float near, float far);
    void set_numbers_77(float x, float y);
    void send_viewport();
    void set_wave(float phase, float length, float height, float steepness, float a, float b, float c);
    void set_wave_of(uint32_t n, float phase, float length, float height, float steepness, float x, float y); // x, y: from where, or in which direction
    void set_waves(const Vector* first, float b, float c, float d, float e, int32_t count, float g, const Vector* offsets, const float* widths, const Vector* third, float k, float l, float m, float n, float o);
    // ---- shaders, see shader_store.h ----
    void forget_shader();                                // the next one is set in any case
    int use_shader(uint32_t kind, uint32_t vertices, uint32_t send); // 0: there is none with this key. send: its matrices
    int use_stored_pixel_shader(uint32_t number);        // 0: there is none
    void use_pixel_shader(Pixel);
    void use_pixel_piece(const ShaderPiece*);            // as the original's own code gives it; 0: none
};
static_assert(offsetof(ShaderState, shaders) == 0x14 && offsetof(ShaderState, pixel_shaders) == 0x24 && offsetof(ShaderState, simple_shaders) == 0x34 && offsetof(ShaderState, texture_scale) == 0x90);
static_assert(offsetof(ShaderState, scale_is_one) == 0xf0 && offsetof(ShaderState, stored) == 0x130 && offsetof(ShaderState, matrices) == 0x144 && offsetof(ShaderState, constants) == 0xa84);
static_assert(offsetof(ShaderState, identities) == 0x1c84 && offsetof(ShaderState, round) == 0x1ca0 && sizeof(ShaderState) == 0x1cb0);
ShaderState* shader_state();
} // namespace xmn::zge
