#pragma once
// Direct3D 9 shader bytecode (1.x to 3.0) and fixed-function state to GLSL for gpu::ProgramDesc (see gpu.h for the
// preamble and layout macros). Pure functions, usable from any thread.
//
// Interface between the stages, the same for bytecode and fixed function so that they mix freely:
//   vertex input   location = input register number (fixed function: FixedInput)
//   varyings       location 0 COLOR0, 1 COLOR1, 2..9 TEXCOORD0..7, 10 x = fog factor, y = view-space depth for table fog
//                  shader model 3 semantics outside this set use 11..15 in the order of (usage, index)
//   Vertex stages always write all of 0..10; what a 1.x/2.x shader leaves out gets COLOR0 = 1, COLOR1 = 0, TEXCOORD = 0, fog = 1.
//
// Uniform blocks (std140); C++ mirrors below.
//   0 VsFloat { vec4 c[N]; }      N = float_constants of the vertex shader
//   1 VsInt   { ivec4 i[16]; uvec4 b; }   b.x bit n = bool register n
//   2 PsFloat { vec4 c[N]; }
//   3 PsInt   { ivec4 i[16]; uvec4 b; }
//   4 DrawParams
//   5 FixedVertex
// Textures: pixel sampler n = XMN_TEX(n), vertex sampler n = XMN_TEX(16 + n). 20..23 are free for the renderer.
#include <array>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace xmn::shader {
enum class Usage : uint8_t { Position, BlendWeight, BlendIndices, Normal, PointSize, TexCoord, Tangent, Binormal, TessFactor, PositionT, Color, Fog, Depth, Sample }; // D3DDECLUSAGE

struct Input { uint8_t reg = 0; Usage usage = Usage::Position; uint8_t index = 0; };
struct Info {
    bool vertex = false;
    uint8_t major = 0, minor = 0;
    std::vector<Input> inputs;                 // vertex: declared inputs. Pixel 3.0: declared inputs
    uint32_t float_constants = 0;              // size of the block; 256 (224) with relative addressing
    std::vector<std::pair<uint16_t, std::array<float, 4>>> immediates; // def: the translator already writes them into the text
    int16_t clip_rows = -1;                    // vertex: first of four rows, object to clip space, that the position is made with; -1: none found
    bool int_constants = false;
    uint16_t samplers = 0;                     // registers that are read
    std::array<uint8_t, 16> sampler_dims{};    // 0 unknown (1.x, taken from the key), 2 2D, 3 cube, 4 volume (D3DSAMPLER_TEXTURE_TYPE >> 27)
    bool writes_depth = false, uses_discard = false, writes_point_size = false, writes_fog = false;
    uint8_t color_outputs = 1;                 // bit mask
};

// State that changes the generated code. Keep keys small: every distinct key is another pipeline.
struct PixelKey {
    uint64_t dims = 0;                         // 2 bits per sampler: 0 2D, 1 cube, 2 volume. Only used where the bytecode does not say
    uint16_t projected = 0;                    // D3DTTFF_PROJECTED on this coordinate set, for 1.0 to 1.3 and fixed function
    uint16_t shadow = 0;                       // sampler reads a depth texture and compares (Direct3D 9 hardware shadow maps): sampler2DShadow
    bool flat = false;                         // D3DSHADE_FLAT
    bool alpha_test = false;                   // function and reference come from DrawParams
    bool point_sprite = false;                 // D3DRS_POINTSPRITEENABLE with a point list: TEXCOORDn = (gl_PointCoord, 0, 1)
    bool operator==(const PixelKey&) const = default;
};
struct VertexKey {
    bool flat = false;
    bool clip_planes = false;                  // gl_ClipDistance from DrawParams
    bool operator==(const VertexKey&) const = default;
};
struct Result { bool ok = false; std::string text; std::string error; Info info; };

bool inspect(std::span<const uint32_t> bytecode, Info&, std::string& error);  // bytecode length need not be exact
uint32_t length(const uint32_t* bytecode, uint32_t max_dwords);               // in dwords including the end token; 0 when invalid
Result translate_vertex(std::span<const uint32_t> bytecode, const VertexKey&);
Result translate_pixel(std::span<const uint32_t> bytecode, const PixelKey&);
std::string disassemble(std::span<const uint32_t> bytecode);

struct alignas(16) DrawParams {
    float alpha_ref = 0;                       // 0..1
    uint32_t alpha_func = 8;                   // D3DCMPFUNC
    uint32_t fog_enable = 0;                   // 0 off, 1 vertex factor (varying), 2 table fog on depth z, 3 table fog on w
    uint32_t fog_mode = 0;                     // D3DFOGMODE of table fog: 1 exp, 2 exp2, 3 linear
    float fog_start = 0, fog_end = 1, fog_density = 1;
    uint32_t clip_mask = 0;
    float fog_color[4]{};
    float texture_factor[4]{1, 1, 1, 1};
    float bump_matrix[8][4]{};                 // m00 m01 m10 m11 per stage
    float bump_luminance[8][4]{};              // scale, offset
    float stage_constant[8][4]{};
    float clip_plane[6][4]{};                  // clip space for vertex shaders, view space for fixed function
    float viewport[4]{};                       // x, y, width, height of the viewport in pixels, for pre-transformed vertices
    float viewport_depth[4]{0, 1, 1, 0};       // min z, max z, point size scale, unused
};

// ---- fixed function ---------------------------------------------------------------------------------
// Vertex input locations.
enum FixedInput : uint8_t { InPosition = 0, InBlendWeight = 1, InBlendIndices = 2, InNormal = 3, InPointSize = 4, InColor0 = 5, InColor1 = 6, InTexCoord0 = 7 };

struct FixedVertexKey {
    bool pretransformed = false;               // POSITIONT / XYZRHW
    bool has_normal = false, has_color0 = false, has_color1 = false, has_point_size = false;
    bool lighting = false, normalize_normals = false, local_viewer = false, specular = false;
    uint8_t diffuse_source = 0, specular_source = 0, ambient_source = 0, emissive_source = 0; // D3DMATERIALCOLORSOURCE
    uint8_t vertex_blend = 0;                  // number of weights; 255: one matrix with weight 1
    bool indexed_blend = false;
    uint8_t fog_mode = 0;                      // vertex fog, D3DFOGMODE
    bool range_fog = false;
    uint8_t texcoord_count = 0;                // sets present in the vertex
    uint16_t texcoord_sizes = 0;               // 2 bits per set: components - 1
    std::array<uint8_t, 8> texcoord_index{};   // low nibble set, high nibble D3DTSS_TCI >> 16
    std::array<uint8_t, 8> texcoord_transform{}; // D3DTEXTURETRANSFORMFLAGS count (0..4), | 0x80 projected
    uint8_t light_count = 0;
    std::array<uint8_t, 8> light_types{};      // D3DLIGHTTYPE
    bool flat = false, clip_planes = false;
    bool operator==(const FixedVertexKey&) const = default;
};
struct alignas(16) FixedVertex {
    float world_view[4][16];                   // row vectors, as D3DMATRIX; [1..3] for vertex blending
    float projection[16];
    float view[16];
    float texture[8][16];
    float ambient[4];
    float material_diffuse[4], material_ambient[4], material_specular[4], material_emissive[4];
    float material_power, point_size, point_min, point_max;
    float point_scale[4];                      // a, b, c, enabled
    float fog[4];                              // start, end, density
    struct Light { float diffuse[4], specular[4], ambient[4], position[4] /* view space, w = range */, direction[4] /* view space, w = falloff */, attenuation[4], cone[4]; /* cos(theta/2), cos(phi/2) */ } lights[8];
};

struct FixedStage {                            // D3DTSS_* values
    uint8_t color_op = 1, color_arg1 = 2, color_arg2 = 1, color_arg0 = 1;
    uint8_t alpha_op = 1, alpha_arg1 = 2, alpha_arg2 = 1, alpha_arg0 = 1;
    bool result_temp = false;
    bool texture_bound = false;
    bool operator==(const FixedStage&) const = default;
};
struct FixedPixelKey {
    std::array<FixedStage, 8> stages{};        // the first stage with color_op 1 (disable) ends the list
    bool specular = false;                     // D3DRS_SPECULARENABLE adds COLOR1
    PixelKey common;
    bool operator==(const FixedPixelKey&) const = default;
};
Result fixed_vertex(const FixedVertexKey&);
Result fixed_pixel(const FixedPixelKey&);      // coordinate set n of stage n is varying TEXCOORDn (the vertex stage already applied TCI)

// Optional second output for the enhanced renderer: when `text` is a pixel stage made here, returns a variant whose
// main() also writes  layout(location = 1) out vec4 xmn_normal_depth  (geometric normal from the derivatives of the
// fragment position; the declaration and code are given by the renderer).
std::string inject_epilogue(const std::string& text, std::string_view declarations, std::string_view code);
} // namespace xmn::shader
