#pragma once
// The shaders of the game, written by us: a material puts the vertex shader together out of steps, one behind the other, and takes a
// pixel shader as a whole. Nothing here reads the original program; shader_exe.h has its texts, for the developer's comparison.
//
// What the steps of one shader hand on is in the registers that shader_registers.h names.
#include <cstdint>
#include <span>
#include <vector>

namespace xmn::zge {
// How a light shines, as two bits of ShaderKey::vertices say.
enum class LightKind : uint8_t { None = 0, Far = 1, Point = 2, Spot = 3 };

enum class Step : uint8_t {
    // ---- at the start and at the end ----
    Declarations,        // names the registers, for the original's texts only
    Finish,              // nothing, too
    // ---- already on the screen ----
    Flat,                // colour and texture coordinates as the vertex has them
    FlatOpaque,          // white and opaque instead of the colour
    PlaceFlat,           // the place is one of the picture already
    PlaceScreen,         // moved by the world matrix in the plane of the screen
    // ---- where the vertex is ----
    Place,               // by the matrix from object to screen, with fog
    PlaceByMatrix,       // the same, written as one product
    PlaceSkinned,        // blended by four bones; on the screen it stays where it was
    PlaceBillboard,      // a particle that turns to the camera
    PlaceRipple,         // for a ripple: in the view, then on the screen
    // ---- its normal ----
    Normal,              // of the object, and in the world
    NormalSkinned,       // turned by the first bone
    NormalFlipped,       // seen in a mirror
    NormalRipple,
    NormalNormalized,    // to length one, and turned round
    // ---- light and colour ----
    NoLight, LightColour, LightToColour, ColourFromVertex, ColourFromAmbient,
    Light1None,          // the only step for a light that is not there
    Light2None, Light3None, Light4None, // of the ice alone: the light so far is the colour
    Light1Far, Light1Point, Light1Spot, Light2Far, Light2Point, Light2Spot, Light3Far, Light3Point, Light3Spot, Light4Far, Light4Point, Light4Spot,
    FadeWithDistance, ColourTimesMaterial,
    IceLight,            // how much Iceman's ice lets through, by the angle to the camera
    // ---- texture coordinates ----
    Texture, TextureMoved, SecondTextureMoved, SecondTextureSame, ParticleTexture, ParticleTextureIndirect, Reflection, ReflectionSphere,
    DistortionHeat, DistortionDepth, ColourMatrixTextures, CurvedColourTextures, BloomTextures, BlurCopy,
    // ---- waves on water ----
    WaveDetail, WaveStart, WaveOne, WaveTwo, WaveThree, WaveFour, WaveFromDirection, WaveFromPlace, WaveMove, WaveNormalStart, WaveNormal,
    WaveNormalEnd, WaveEnd, RippleEnd,
    // ---- particles that move on the graphics card ----
    Particle, Billboard, BillboardAngle, BillboardTurnX, BillboardTurnY, BillboardTurnZ, ParticleProject,
    Count
};
// The step for light `slot` (0 to 3); only the first one has a step for LightKind::None.
constexpr Step light_step(uint32_t slot, LightKind kind) {
    return kind == LightKind::None ? Step(uint32_t(Step::Light1None) + slot) : Step(uint32_t(Step::Light1Far) + slot * 3 + uint32_t(kind) - 1);
}

// The pixel shaders. None: there is none, the texture stages decide.
enum class Pixel : uint8_t {
    None, AlphaCull, IceMan,
    Chrome, ChromeSubtracted, ChromeAdded, ChromeAddedInverted, ChromeWithReflection, ChromeWithReflectionSubtracted, ChromeWithReflectionAdded,
    Decal, DecalMerged, DecalSubtracted, DecalAdded,
    ColourMatrix, ColourMatrixWithOffset, CurvedColourMatrix, NightVision,
    Bloom, Square, SquarePlus, GreyTint, InverseGrey, DepthOfField, HeatHaze,
    Blend,               // four textures, each with a colour, added up
    Count
};

// One element of a vertex format, as Direct3D's D3DVERTEXELEMENT9; `stream` 0xff ends the list.
struct VertexElement { uint16_t stream, offset; uint8_t type, method, usage, index; };

// The code of the shaders, as Direct3D's device takes it.
std::vector<uint32_t> vertex_shader_code(std::span<const VertexElement> format, std::span<const Step> steps);
std::vector<uint32_t> pixel_shader_code(Pixel);
// The shader of a pass with up to three point lights (Iceman's ice). `ambient`: not the colours of the vertices.
std::vector<uint32_t> lit_shader_code(uint32_t lights, bool ambient, bool textured, bool reflects, bool sphere);
std::vector<uint32_t> shadow_shader_code();          // a shadow volume that follows up to one bone per corner
std::vector<uint32_t> replacement_shader_code();     // what the game puts in place of its first shader of one kind
std::vector<uint32_t> nothing_shader_code();         // the place as it is, nothing else
} // namespace xmn::zge
