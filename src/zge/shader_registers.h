#pragma once
// What the steps of a vertex shader find in the registers: the vertex, the constants that ShaderState sends, and what one step hands to the next.
#include "shader/build.h"

namespace xmn::zge::reg {
using shader::build::Register;
using shader::build::constant;
using shader::build::input;
using shader::build::temp;

// ---- the vertex ----
inline constexpr Register kVertex = input(0), kWeights = input(1), kNormalIn = input(2), kColourIn = input(3), kCoordinates = input(9), kCoordinatesSecond = input(10),
    kCoordinatesThird = input(11), kCoordinatesFourth = input(12), kBones = input(13), kSecondCorner = input(14), kThirdCorner = input(15);
// ---- from step to step ----
inline constexpr Register kScreen = temp(5);             // the place on the screen, moved to the output at the end
inline constexpr Register kLight = temp(6);              // colour: light so far
inline constexpr Register kWaveWorld = temp(7);          // place of a vertex of a wave or ripple, in the world or the view
inline constexpr Register kWaveDirection = temp(8);      // xyz: of the wave, w: how much of it this far away
inline constexpr Register kNormal = temp(9);             // of the object
inline constexpr Register kWorldNormal = temp(10);
inline constexpr Register kPlace = temp(11);             // of the vertex, in the object

// ---- constants that every shader has; 4 and 5 are numbers, see ShaderState::send_first_constants ----
inline constexpr Register kHalves = constant(4);         // 0, 0.5, 1, 2
inline constexpr Register kSmall = constant(5);          // -0.05, 0.53125, 0.1, 0.01
inline constexpr Register kTime = constant(9), kWaveOffsets = constant(41);
inline constexpr Register kSecondTextureMatrix = constant(14), kTextureMatrix = constant(30), kTextureScale = constant(38), kOtherTextureScale = constant(39),
    kRipple = constant(40), kWave = constant(44), kWaveDistance = constant(48), kQuarters = constant(50), kSineA = constant(51), kSineB = constant(52),
    kViewProjection = constant(53), kScreenConstant = constant(76), kViewportSize = constant(78), kViewportScale = constant(79);
inline constexpr Register kFilterA = constant(0), kFilterB = constant(1), kFilterC = constant(2); // what an effect on the picture sets

// The registers of the constants that both kinds of vertex shader need, but at different numbers.
struct Constants {
    Register ambient, halves, camera, to_screen, to_world, fog, texture_scale, material, lights;
    uint32_t light_step, colour, position, attenuation; // of one light, from its first register
    Register light(uint32_t n, uint32_t part) const { return constant(lights.index + n * light_step + part); }
    uint32_t bones;                                    // the first register of the bones
};
inline constexpr Constants kUsual{constant(3), kHalves, constant(8), constant(10), constant(18), constant(23), kTextureScale, constant(49), constant(80), 4, 1, 2, 3, 60};
// The shader of ShaderState's fixed list of point lights has its own places.
inline constexpr Constants kLitConstants{constant(1), constant(2), constant(4), constant(5), constant(9), constant(13), constant(14), constant(15), constant(16), 3, 0, 1, 2, 0};
inline constexpr Register kLitNumbers = constant(3);     // as kSmall
} // namespace xmn::zge::reg
