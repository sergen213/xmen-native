// The pixel shaders (see shader_steps.h). t0, t1 ...: the textures of the stages; v0: the colour from the vertex shader.
#include "shader/build.h"
#include "zge/shader_steps.h"

namespace xmn::zge {
namespace {
using shader::build::Program;
using shader::build::Register;
using shader::build::constant;
using shader::build::input;
using shader::build::temp;
using shader::build::texture_register;

constexpr Register kColour = input(0), kResult = temp(0), kOther = temp(1);
constexpr Register t0 = texture_register(0), t1 = texture_register(1), t2 = texture_register(2), t3 = texture_register(3);

void sample(Program& p, uint32_t textures) {
    for (uint32_t i = 0; i < textures; ++i) p.texture(texture_register(i));
}
// A second layer over the first, both lit: `add` or `subtract` it by its alpha.
void decal(Program& p, bool subtracted) {
    p.define(constant(0), 0, 0, 0, 0);
    sample(p, 2);
    p.mul(kResult, kColour, t0);
    p.mul(kOther, kColour, t1);
    p.lrp(kOther["rgb"], kOther["a"], kOther, constant(0));
    if (subtracted) p.sub(kResult["rgb"], kResult["rgb"], kOther["rgb"]);
    else p.add(kResult, kResult, kOther);
}
// The result is times the light of the vertex.
void lit(Program& p) { p.mul(kResult, kResult, kColour); }
// c0 to c2: the rows of a matrix for the colour, c4 to c6: how much of each of the three, of the picture or its square; c3: added.
void colour_matrix(Program& p, bool offset) {
    sample(p, 1);
    p.dp3(t1, constant(0), t0);
    p.dp3(t2, constant(1), t0);
    p.dp3(t3, constant(2), t0);
    p.mul(t1, constant(4), t1);
    p.mul(t2, constant(5), t2);
    p.mul(t3, constant(6), t3);
    p.mul(kResult, kColour, t1);
    p.mad(kResult, kColour, t2, kResult);
    if (!offset) {
        p.mad(kResult["rgb"], kColour, t3, kResult);
        return;
    }
    p.mad(kOther, constant(3), kColour, kResult);
    p.mad(kResult["rgb"], kColour, t3, kOther);
}
void write(Program& p, Pixel which) {
    switch (which) {
    case Pixel::None: case Pixel::Count: break;
    case Pixel::AlphaCull:                               // the alpha test cuts; the shader only multiplies
        sample(p, 1);
        p.mul(kOther, kColour, t0);
        p.mov(kResult, kOther);
        break;
    case Pixel::IceMan:                                  // the sphere's picture, as much as the base picture's alpha says
        sample(p, 2);
        p.mul(kResult, kColour, t0);
        p.mad(kOther, t1, t0["a"], kResult);
        p.mov(kResult["rgb"], kOther);
        p.mov(kResult["a"], kColour["a"]);
        break;
    case Pixel::Chrome:                                  // the picture of the surroundings shines through by the base picture's alpha
        sample(p, 2);
        p.lrp(kResult, t0["a"], t1, t0);
        lit(p);
        break;
    case Pixel::ChromeSubtracted:
        sample(p, 2);
        p.mul(kResult, kColour, t0);
        p.mad(kResult, t1, -kResult["a"], kResult);
        break;
    case Pixel::ChromeAdded:
        sample(p, 2);
        p.mul(kResult, kColour, t0);
        p.mul(kOther, kColour, t1);
        p.mad(kResult, kOther, kResult["a"], kResult);
        break;
    case Pixel::ChromeAddedInverted:
        sample(p, 2);
        p.mul(kResult, kColour, t0);
        p.mad(kResult, t1, kResult["a"], kResult);
        p.mov(kResult["a"], kResult["a"].complement());
        break;
    case Pixel::ChromeWithReflection:                    // c1: how much each colour of the surroundings counts
        sample(p, 2);
        p.mul(kResult, t1, constant(1));
        p.lrp(kResult, kResult["a"], t1, t0);
        lit(p);
        break;
    case Pixel::ChromeWithReflectionSubtracted:          // c1.a: how much of the surroundings
        sample(p, 2);
        p.mad(kResult, t1, -constant(1)["a"], t0);
        lit(p);
        break;
    case Pixel::ChromeWithReflectionAdded:
        sample(p, 2);
        p.mad(kResult, t1, constant(1)["a"], t0);
        lit(p);
        p.mov(kResult["a"], t0["a"]);
        break;
    case Pixel::Decal:
        sample(p, 1);
        p.mul(kResult, kColour, t0);
        break;
    case Pixel::DecalMerged:
        sample(p, 2);
        p.mul(kResult, kColour, t0);
        p.mul(kOther, kColour, t1);
        p.lrp(kResult["rgb"], kOther["a"], kOther, kResult);
        break;
    case Pixel::DecalSubtracted: decal(p, true); break;
    case Pixel::DecalAdded: decal(p, false); break;
    case Pixel::ColourMatrix: colour_matrix(p, false); break;
    case Pixel::ColourMatrixWithOffset: colour_matrix(p, true); break;
    case Pixel::CurvedColourMatrix: break;               // the original's does not assemble: see pixel_shader_code()
    case Pixel::NightVision:
        sample(p, 3);
        p.mad(kResult, t1, t1["a"], t0);
        p.add(kOther, kResult, -t2);
        p.mul(kResult["rgb"], kColour, kOther);
        break;
    case Pixel::Bloom:                                   // c0.rgb: how much of each colour, c0.a: how strong
        sample(p, 1);
        p.mul(kResult.saturated(), constant(0)["a"], t0);
        p.mul(kResult["rgb"], constant(0), kResult);
        break;
    case Pixel::Square:                                  // c3: tint
        p.texture(t1);
        p.mul(kResult, t1, t1);
        p.mul(kResult, kResult, constant(3));
        p.mov(kResult["a"], kColour["a"]);
        break;
    case Pixel::SquarePlus:
        p.texture(t1);
        p.mul(kResult, t1, t1);
        p.add(kResult["xyz"], kResult, constant(3));
        p.mov(kResult["a"], constant(3)["w"]);
        break;
    case Pixel::GreyTint:
        sample(p, 2);
        p.add(kResult, t0, t1);
        p.dp3(kResult, kResult, kColour);
        p.mov(kResult["a"], kColour["a"]);
        break;
    case Pixel::InverseGrey:                             // the grey of the picture chooses between c1 and c2
        p.texture(t1);
        p.dp3(kResult, t1, kColour);
        p.lrp(kResult, kResult, constant(1), constant(2));
        p.mov(kResult["a"], kColour["a"]);
        break;
    case Pixel::DepthOfField:                            // the second texture, looked up by the first, holds how blurred
        p.texture(t0);
        p.texture_by_alpha_red(t1, t0);
        p.texture(t2);
        p.mul(kResult, kColour, t2);                     // overwritten: only how blurred goes out, the blending does the rest
        p.mov(kResult, t1["a"]);
        break;
    case Pixel::HeatHaze:
        p.texture(t0);
        p.texture_by_alpha_red(t1, t0);
        p.texture(t2);
        p.texture_bumped(t3, t2);
        p.mul(kResult, kColour, t3);                     // as above
        p.mov(kResult, t1["a"]);
        break;
    case Pixel::Blend:                                   // two pairs of textures, each by its colour, added up
        sample(p, 4);
        p.mul(kResult, constant(0), t0);
        p.mad(kResult, constant(1), t1, kResult);
        p.mul(kOther, constant(0), t2);
        p.mad(kOther, constant(1), t3, kOther);
        p.add(kResult, kResult, kOther);
        break;
    }
}
} // namespace

std::vector<uint32_t> pixel_shader_code(Pixel which) {
    // The original's text of the curved colour matrix names a register that there is not (1-zero), so that neither Direct3D nor we get a
    // shader out of it: the picture is drawn without one.
    if (which == Pixel::None || which == Pixel::CurvedColourMatrix || which >= Pixel::Count) return {};
    Program p(Program::Pixel);
    write(p, which);
    return std::move(p).code();
}
} // namespace xmn::zge
