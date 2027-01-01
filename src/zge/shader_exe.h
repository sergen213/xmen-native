#pragma once
// Developer only: where the original program keeps its texts of the steps (shader_steps.h). The objects are its ShaderPiece's, made when
// it starts; the texts are what our own shaders are compared with. No game that needs nothing of the program reads this.
#include "zge/shader_steps.h"
#include <string_view>

namespace xmn::zge::exe {
template <class T> struct Piece { T which; uint32_t object, text; };
inline constexpr Piece<Step> kSteps[] = {
    {Step::Declarations, 0x4ab19d8, 0x8a6f70},
    {Step::Finish, 0x4ab2c38, 0x8ad0f8},
    {Step::Flat, 0x4ab2b78, 0x8ad04c},
    {Step::FlatOpaque, 0x4ab2bd8, 0x8ad088},
    {Step::PlaceFlat, 0x4ab3658, 0x8afec8},
    {Step::PlaceScreen, 0x4ab36b8, 0x8affd8},
    {Step::Place, 0x4ab30b8, 0x8ae4d0},
    {Step::PlaceByMatrix, 0x4ab35f8, 0x8afdb8},
    {Step::PlaceSkinned, 0x4ab3598, 0x8af9c8},
    {Step::PlaceBillboard, 0x4ab3538, 0x8af888},
    {Step::PlaceRipple, 0x4ab2ed8, 0x8ad540},
    {Step::Normal, 0x4ab3a18, 0x8b0d80},
    {Step::NormalSkinned, 0x4ab3a78, 0x8b0e00},
    {Step::NormalFlipped, 0x4ab3058, 0x8ae468},
    {Step::NormalRipple, 0x4ab2db8, 0x8ad388},
    {Step::NormalNormalized, 0x4ab39b8, 0x8b0cf0},
    {Step::NoLight, 0x4ab1af8, 0x8a84dc},
    {Step::LightColour, 0x4ab1b58, 0x8a8518},
    {Step::LightToColour, 0x4ab1bb8, 0x8a856c},
    {Step::ColourFromVertex, 0x4ab1a38, 0x8a83d8},
    {Step::ColourFromAmbient, 0x4ab1a98, 0x8a8460},
    {Step::Light1None, 0x4ab1c78, 0x8a88d0},
    {Step::Light2None, 0x4ab1df8, 0x8a9428},
    {Step::Light3None, 0x4ab1f78, 0x8a9f50},
    {Step::Light4None, 0x4ab20f8, 0x8aaab8},
    {Step::Light1Far, 0x4ab1cd8, 0x8a8940},
    {Step::Light1Point, 0x4ab1d38, 0x8a8a90},
    {Step::Light1Spot, 0x4ab1d98, 0x8a8ea0},
    {Step::Light2Far, 0x4ab1e58, 0x8a9470},
    {Step::Light2Point, 0x4ab1eb8, 0x8a9590},
    {Step::Light2Spot, 0x4ab1f18, 0x8a99a0},
    {Step::Light3Far, 0x4ab1fd8, 0x8a9f98},
    {Step::Light3Point, 0x4ab2038, 0x8aa0c8},
    {Step::Light3Spot, 0x4ab2098, 0x8aa4d8},
    {Step::Light4Far, 0x4ab2158, 0x8aab00},
    {Step::Light4Point, 0x4ab21b8, 0x8aac58},
    {Step::Light4Spot, 0x4ab2218, 0x8ab090},
    {Step::FadeWithDistance, 0x4ab2e18, 0x8ad3e8},
    {Step::ColourTimesMaterial, 0x4ab2e78, 0x8ad4f0},
    {Step::IceLight, 0x4ab3fb8, 0x8b2758},
    {Step::Texture, 0x4ab2458, 0x8ab990},
    {Step::TextureMoved, 0x4ab2278, 0x8ab648},
    {Step::SecondTextureMoved, 0x4ab2338, 0x8ab780},
    {Step::SecondTextureSame, 0x4ab2398, 0x8ab898},
    {Step::ParticleTexture, 0x4ab2518, 0x8abab0},
    {Step::ParticleTextureIndirect, 0x4ab2578, 0x8abb20},
    {Step::Reflection, 0x4ab3cb8, 0x8b1f40},
    {Step::ReflectionSphere, 0x4ab3d78, 0x8b22c0},
    {Step::DistortionHeat, 0x4ab2938, 0x8acd38},
    {Step::DistortionDepth, 0x4ab28d8, 0x8accc8},
    {Step::ColourMatrixTextures, 0x4ab2998, 0x8ace10},
    {Step::CurvedColourTextures, 0x4ab2a58, 0x8acf20},
    {Step::BloomTextures, 0x4ab29f8, 0x8aceb0},
    {Step::BlurCopy, 0x4ab3f58, 0x8b26b8},
    {Step::WaveDetail, 0x4ab3118, 0x8ae5d8},
    {Step::WaveStart, 0x4ab3178, 0x8ae708},
    {Step::WaveOne, 0x4ab31d8, 0x8ae770},
    {Step::WaveTwo, 0x4ab3238, 0x8ae7e0},
    {Step::WaveThree, 0x4ab3298, 0x8ae850},
    {Step::WaveFour, 0x4ab32f8, 0x8ae8c0},
    {Step::WaveFromDirection, 0x4ab3358, 0x8ae930},
    {Step::WaveFromPlace, 0x4ab33b8, 0x8ae980},
    {Step::WaveMove, 0x4ab3478, 0x8af0a0},
    {Step::WaveNormalStart, 0x4ab3898, 0x8b0b20},
    {Step::WaveNormal, 0x4ab38f8, 0x8b0b68},
    {Step::WaveNormalEnd, 0x4ab3958, 0x8b0ca8},
    {Step::WaveEnd, 0x4ab34d8, 0x8af820},
    {Step::RippleEnd, 0x4ab2ff8, 0x8ad8e0},
    {Step::Particle, 0x4ab4018, 0x8b2838},
    {Step::Billboard, 0x4ab4078, 0x8b2fa8},
    {Step::BillboardAngle, 0x4ab40d8, 0x8b3090},
    {Step::BillboardTurnX, 0x4ab4198, 0x8b3948},
    {Step::BillboardTurnY, 0x4ab41f8, 0x8b3a70},
    {Step::BillboardTurnZ, 0x4ab4138, 0x8b3728},
    {Step::ParticleProject, 0x4ab4258, 0x8b3b98},
};
inline constexpr Piece<Pixel> kPixels[] = {
    {Pixel::AlphaCull, 0x4ab5ab8, 0x8b8fd8},
    {Pixel::IceMan, 0x4ab5a58, 0x8b8ec8},
    {Pixel::Chrome, 0x4ab5e18, 0x8b9538},
    {Pixel::ChromeSubtracted, 0x4ab5e78, 0x8b95c8},
    {Pixel::ChromeAdded, 0x4ab5ed8, 0x8b9658},
    {Pixel::ChromeAddedInverted, 0x4ab5f38, 0x8b9728},
    {Pixel::ChromeWithReflection, 0x4ab5cf8, 0x8b93c0},
    {Pixel::ChromeWithReflectionSubtracted, 0x4ab5d58, 0x8b9430},
    {Pixel::ChromeWithReflectionAdded, 0x4ab5db8, 0x8b9498},
    {Pixel::Decal, 0x4ab5f98, 0x8b9800},
    {Pixel::DecalMerged, 0x4ab6058, 0x8b98b8},
    {Pixel::DecalSubtracted, 0x4ab60b8, 0x8b99e0},
    {Pixel::DecalAdded, 0x4ab6118, 0x8b9b18},
    {Pixel::ColourMatrix, 0x4ab5698, 0x8b86d8},
    {Pixel::ColourMatrixWithOffset, 0x4ab5638, 0x8b8530},
    {Pixel::CurvedColourMatrix, 0x4ab56f8, 0x8b8870},
    {Pixel::NightVision, 0x4ab5758, 0x8b89e0},
    {Pixel::Bloom, 0x4ab5818, 0x8b8b60},
    {Pixel::Square, 0x4ab5878, 0x8b8bf0},
    {Pixel::SquarePlus, 0x4ab58d8, 0x8b8c80},
    {Pixel::GreyTint, 0x4ab5938, 0x8b8d10},
    {Pixel::InverseGrey, 0x4ab5998, 0x8b8da8},
    {Pixel::DepthOfField, 0x4ab5158, 0x8b6dc8},
    {Pixel::HeatHaze, 0x4ab5578, 0x8b8148},
};
static_assert(std::size(kSteps) == uint32_t(Step::Count) && std::size(kPixels) == uint32_t(Pixel::Count) - 2);
// The pieces of the shadow volumes, whose text the renderer replaces with a whole one.
inline constexpr uint32_t kRigidShadow = 0x4ab3b98, kSkinnedShadow = 0x4ab3b38;
// Whole texts: what takes the place of one shader, the shadow volumes', the four textures' and the parts of the lit one.
inline constexpr uint32_t kReplacementText = 0x85e8f0, kShadowText = 0x838608, kBlendText = 0x7fe100;
inline constexpr uint32_t kLitStart = 0x839268, kLitLights[] = {0x83a0a0, 0x83a4b0, 0x83a8b8}, kLitDiffuse = 0x83ad00, kLitNoLight = 0x83acc0, kLitAmbient = 0x83add0,
    kLitVertexColour = 0x83ad50, kLitTexture = 0x83ae48, kLitReflection = 0x83ae70, kLitSphere = 0x83b140, kLitEnd = 0x83b194;
// The original's line for one element of a vertex format, without its remarks.
inline std::string_view declared(const VertexElement& e) {
    enum Usage : uint8_t { Position = 0, BlendWeight = 1, BlendIndices = 2, Normal = 3, TextureCoordinate = 5, Tangent = 6, TransformedPosition = 9, Colour = 10 };
    static constexpr std::string_view kCoordinates[] = {"dcl_texcoord0 v9\n", "dcl_texcoord1 v10\n", "dcl_texcoord2 v11\n", "dcl_texcoord3 v12\n"};
    static constexpr std::string_view kTangents[] = {"dcl_color0 v14\n", "dcl_color1 v15\n"};
    switch (e.usage) {
    case Position: case TransformedPosition: return "dcl_position v0\n";
    case BlendWeight: return "dcl_blendweight v1\n";
    case BlendIndices: return "dcl_blendindices v13\n";
    case Normal: return "dcl_normal v2\n";
    case Colour: return "dcl_color v3\n";
    case TextureCoordinate: return e.index < std::size(kCoordinates) ? kCoordinates[e.index] : "";
    case Tangent: return e.index < std::size(kTangents) ? kTangents[e.index] : "";
    default: return "";
    }
}
// All of the steps, in their order; Pixel::None has none, Pixel::Blend is a whole text.
constexpr const Piece<Step>& piece(Step s) { return kSteps[uint32_t(s)]; }
constexpr const Piece<Pixel>& piece(Pixel p) { return kPixels[uint32_t(p) - 1]; }
} // namespace xmn::zge::exe
