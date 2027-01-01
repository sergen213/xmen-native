// Our shaders beside those of the user's own copy: the original's texts, put together as the game puts them together, and our code run
// on the same made-up vertices, constants and textures and give the same outputs, to the bit, and are translated to the same program for
// the graphics card. Needs XMN_GAME_DIR, the folder with Xmen.exe; without it the tests are skipped.
#include "../shader/machine.h"
#include "shader/assemble.h"
#include "shader/shader.h"
#include "zge/shader_exe.h"
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <iterator>
#include <random>
#include <string>

using namespace xmn;
using namespace xmn::zge;
using xmn::shader::test::Machine;
using xmn::shader::test::Vec;

namespace {
// ---- the user's program ---------------------------------------------------------------------------------------------------------------
struct Program {
    std::string bytes;
    struct Section { uint32_t address, size, at; };
    std::vector<Section> sections;
    uint32_t word(size_t at) const { uint32_t v; std::memcpy(&v, bytes.data() + at, 4); return v; }
    const char* at(uint32_t address) const {
        for (const Section& s : sections)
            if (address - s.address < s.size) return bytes.data() + s.at + (address - s.address);
        return nullptr;
    }
};
const Program* program() {
    static const Program p = [] {
        Program r;
        const char* const folder = std::getenv("XMN_GAME_DIR");
        if (!folder) return r;
        std::ifstream in(std::filesystem::path(folder) / "Xmen.exe", std::ios::binary);
        r.bytes.assign(std::istreambuf_iterator<char>(in), {});
        if (r.bytes.size() < 0x1000) return r;
        const uint32_t pe = r.word(0x3c), count = r.word(pe + 6) & 0xffff, optional = r.word(pe + 20) & 0xffff, base = r.word(pe + 24 + 28);
        for (uint32_t i = 0; i < count; ++i) {
            const size_t h = pe + 24 + optional + 40 * i;
            r.sections.push_back({base + r.word(h + 12), r.word(h + 16), r.word(h + 20)});
        }
        return r;
    }();
    return p.sections.empty() ? nullptr : &p;
}
#define NEEDS_THE_GAME() \
    if (!program()) GTEST_SKIP() << "XMN_GAME_DIR is not set or has no Xmen.exe"
std::string text_at(uint32_t address) { return program()->at(address); }

// ---- running both ------------------------------------------------------------------------------------------------------------------------
shader::Shader parsed(std::span<const uint32_t> code) {
    shader::Shader s;
    std::string error;
    EXPECT_TRUE(shader::parse(code, s, error)) << error;
    return s;
}
// The numbers that every shader finds in these registers, as the game sends them.
void send_fixed_constants(std::array<Vec, 256>& c, bool vertex) {
    if (!vertex) return;
    c[4] = {0, 0.5f, 1, 2}, c[5] = {-0.05f, 0.53125f, 0.1f, 0.01f}, c[7] = {0, 0.15f, 0.4f, 0.75f};
    c[50] = {0.25f, 0.5f, 0.75f, 1}, c[51] = {-24.9808044f, 60.1458092f, -85.4537888f, 64.9393539f}, c[52] = {-19.7392082f, 1, -1, 0.159154937f};
}
struct Compare {
    std::mt19937 random{11};
    uint32_t cases = 0;
    Vec vector(float low, float high) {
        std::uniform_real_distribution<float> d(low, high);
        return {d(random), d(random), d(random), d(random)};
    }
    // lit: the constants have the places of the lit and the shadow shader, whose bones start at c0.
    Machine made_up(bool vertex, bool low_bones) {
        Machine m;
        m.sample_by_coordinates = true;
        for (Vec& v : m.constants) v = vector(-2, 2);
        if (!low_bones) send_fixed_constants(m.constants, vertex);
        for (Vec& v : m.input) v = vertex ? vector(-2, 2) : vector(0, 1);
        for (Vec& v : m.r) v = vector(-2, 2);
        for (Vec& v : m.texcoord) v = vector(-2, 2);
        if (vertex) {
            std::uniform_int_distribution<int> bone(0, 9);
            for (float& x : m.input[13]) x = float(bone(random)) * 3; // three rows for each
            m.input[3] = vector(0, 1);                       // colour, and a particle's age
            m.constants[22].at(1) = 2.5f;                    // particle: entries of the tables of eight per unit of age
        }
        return m;
    }
    static bool same(float a, float b) { return std::bit_cast<uint32_t>(a) == std::bit_cast<uint32_t>(b) || (std::isnan(a) && std::isnan(b)); }
    static bool same(const Vec& a, const Vec& b) { return same(a[0], b[0]) && same(a[1], b[1]) && same(a[2], b[2]) && same(a[3], b[3]); }
    // False and a failure when the two differ somewhere.
    bool check(std::span<const uint32_t> original, std::span<const uint32_t> ours, const std::string& what, bool low_bones = false, uint32_t inputs = 8) {
        const shader::Shader a = parsed(original), b = parsed(ours);
        ++cases;
        const auto translated = [&](std::span<const uint32_t> code) { return a.vertex ? shader::translate_vertex(code, {}).text : shader::translate_pixel(code, {}).text; };
        if (translated(original) != translated(ours)) return ADD_FAILURE() << what << ": the graphics card would get another program", false;
        for (uint32_t n = 0; n < inputs; ++n) {
            Machine start = made_up(a.vertex, low_bones), x = start, y = start;
            if (!x.run(a) || !y.run(b)) return ADD_FAILURE() << what << ": an instruction that is not interpreted", false;
            bool equal = same(x.position, y.position) && same(x.fog, y.fog);
            for (int i = 0; i < 2; ++i) equal &= same(x.color[i], y.color[i]);
            for (int i = 0; i < 8; ++i) equal &= same(x.texcoord[i], y.texcoord[i]);
            if (!a.vertex) equal = same(x.r[0], y.r[0]);
            if (!equal) return ADD_FAILURE() << what << ": the outputs differ (input " << n << ")", false;
        }
        return true;
    }
};
std::vector<uint32_t> assembled(const std::string& text) {
    std::vector<uint32_t> code;
    EXPECT_TRUE(shader::assemble(text, code)) << "the original's text does not assemble";
    return code;
}
constexpr VertexElement kEnd{0xff, 0, 0, 0, 0, 0};
// Place, normal, colour, coordinates, weights, bones: every register that a step reads.
constexpr VertexElement kEverything[] = {{0, 0, 0, 0, 0, 0}, {0, 0, 0, 0, 1, 0}, {0, 0, 0, 0, 2, 0}, {0, 0, 0, 0, 3, 0}, {0, 0, 0, 0, 10, 0},
    {0, 0, 0, 0, 5, 0}, {0, 0, 0, 0, 5, 1}, {0, 0, 0, 0, 5, 2}, {0, 0, 0, 0, 5, 3}, kEnd};
std::string header(std::span<const VertexElement> format) {
    std::string t = "vs.1.1\n\n";
    for (const VertexElement& e : format) {
        if (e.stream == 0xff) break;
        t += exe::declared(e);
    }
    return t;
}
std::string names(std::span<const Step> steps) {
    std::string r = "steps";
    for (const Step s : steps) r += ' ' + std::to_string(int(s));
    return r;
}
struct Steps {
    Compare compare;
    std::array<bool, size_t(Step::Count)> used{};
    uint32_t failures = 0;
    void check(std::span<const Step> steps, uint32_t inputs = 8) {
        if (failures > 5) return;                        // enough to see what is wrong
        std::string text = header(kEverything);
        for (const Step s : steps) used[size_t(s)] = true, text += text_at(exe::piece(s).text);
        text += "\nmov oPos, oPosR\n";
        // pre_0 names the registers for all pieces: every shader starts with it, as the game's do
        failures += !compare.check(assembled(text), vertex_shader_code(kEverything, steps), names(steps), false, inputs);
    }
};

// ---- the steps of the materials ----------------------------------------------------------------------------------------------------------
using List = std::vector<Step>;
List operator+(List a, const List& b) {
    a.insert(a.end(), b.begin(), b.end());
    return a;
}
// Every set of lights that add_lights() can make: none, the particle's, and one to four of any kind.
std::vector<List> all_lights() {
    std::vector<List> r{{Step::NoLight}, {Step::Light1None}};
    std::vector<List> some{{}};
    for (uint32_t slot = 0; slot < 4; ++slot) {
        std::vector<List> next;
        for (const List& before : some)
            for (const LightKind kind : {LightKind::Far, LightKind::Point, LightKind::Spot}) next.push_back(before + List{light_step(slot, kind)});
        for (const List& l : next) r.push_back(l + List{Step::LightColour});
        some = std::move(next);
    }
    return r;
}
} // namespace

// Where the vertex is, its normal and every set of lights, in front of the same end.
TEST(ShaderSteps, PlacesNormalsAndLights) {
    NEEDS_THE_GAME();
    Steps t;
    for (const List& place : {List{Step::Place}, List{Step::PlaceByMatrix}, List{Step::PlaceSkinned}})
        for (const List& normal : {List{}, List{Step::Normal}, List{Step::Normal, Step::NormalFlipped}, List{Step::NormalSkinned}, List{Step::NormalSkinned, Step::NormalFlipped}})
            for (const List& lights : all_lights())
                t.check(List{Step::Declarations} + place + normal + lights + List{Step::ColourFromVertex, Step::Texture, Step::Finish}, 4);
    EXPECT_GT(t.compare.cases, 1800u);
}
// Colour, textures, reflection, ice and the fading with the distance, behind some lights.
TEST(ShaderSteps, ColoursAndTextures) {
    NEEDS_THE_GAME();
    Steps t;
    const std::vector<List> lights = all_lights();
    for (size_t l = 0; l < lights.size(); l += 7)
        for (const Step colour : {Step::ColourFromVertex, Step::ColourFromAmbient})
            for (const List& first : {List{}, List{Step::Texture}, List{Step::TextureMoved}})
                for (const List& second : {List{}, List{Step::SecondTextureMoved}, List{Step::SecondTextureSame}})
                    for (const List& more : {List{}, List{Step::Reflection, Step::ReflectionSphere}})
                        for (const List& ice : {List{}, List{Step::IceLight}})
                            for (const List& end : {List{Step::Finish}, List{Step::Finish, Step::FadeWithDistance}})
                                t.check(List{Step::Declarations, Step::Place, Step::Normal} + lights[l] + ice + List{colour} + first + second + more + end, 4);
}
// Iceman in ice, as write_ice_man() puts it together: the first light without a type still has its step, and nothing mixes the light with the material.
TEST(ShaderSteps, IceMan) {
    NEEDS_THE_GAME();
    Steps t;
    std::vector<List> all, some{{}};
    for (uint32_t slot = 0; slot < 4; ++slot) {
        std::vector<List> next;
        for (const List& before : some) {
            all.push_back(before + List{light_step(slot, LightKind::None)});
            for (const LightKind kind : {LightKind::Far, LightKind::Point, LightKind::Spot}) next.push_back(before + List{light_step(slot, kind)});
        }
        some = std::move(next);
    }
    all.insert(all.end(), some.begin(), some.end());
    for (const List& place : {List{Step::Place, Step::Normal}, List{Step::PlaceByMatrix, Step::Normal}, List{Step::PlaceSkinned, Step::NormalSkinned}})
        for (const List& flipped : {List{}, List{Step::NormalFlipped}})
            for (const List& lights : all)
                for (const Step colour : {Step::ColourFromVertex, Step::ColourFromAmbient})
                    t.check(List{Step::Declarations} + place + flipped + List{Step::IceLight} + lights
                            + List{colour, Step::Texture, Step::Reflection, Step::ReflectionSphere, Step::Finish}, 8);
    EXPECT_EQ(t.compare.cases, 3u * 2 * 121 * 2);
}
TEST(ShaderSteps, Waves) {
    NEEDS_THE_GAME();
    Steps t;
    const std::vector<List> lights = all_lights();
    for (uint32_t count = 0; count <= 4; ++count)
        for (const Step from : {Step::WaveFromDirection, Step::WaveFromPlace})
            for (size_t l = 0; l < lights.size(); l += 3)
                for (const Step colour : {Step::ColourFromVertex, Step::ColourFromAmbient})
                    for (const List& flipped : {List{}, List{Step::NormalFlipped}}) {
                        List steps{Step::Declarations, Step::WaveStart, Step::WaveDetail, Step::WaveNormalStart};
                        for (uint32_t i = 0; i < count; ++i) steps = steps + List{Step(uint32_t(Step::WaveOne) + i), from, Step::WaveMove, Step::WaveNormal};
                        t.check(steps + List{Step::WaveEnd, Step::WaveNormalEnd, Step::NormalNormalized} + flipped + lights[l]
                                + List{colour, Step::TextureMoved, Step::SecondTextureMoved, Step::Finish}, 4);
                    }
}
TEST(ShaderSteps, Ripples) {
    NEEDS_THE_GAME();
    Steps t;
    for (const List& place : {List{}, List{Step::PlaceRipple}})
        for (const List& normal : {List{}, List{Step::NormalRipple}})
            t.check(List{Step::Declarations} + place + normal + List{Step::ColourTimesMaterial, Step::RippleEnd}, 200);
}
TEST(ShaderSteps, Particles) {
    NEEDS_THE_GAME();
    Steps t;
    for (const List& turn : {List{Step::Billboard}, List{Step::BillboardAngle}, List{Step::BillboardAngle, Step::BillboardTurnX},
             List{Step::BillboardAngle, Step::BillboardTurnY}, List{Step::BillboardAngle, Step::BillboardTurnZ}})
        t.check(List{Step::Declarations, Step::Particle} + turn + List{Step::ParticleProject, Step::LightToColour, Step::ParticleTexture, Step::Finish}, 200);
    // Particles that the processor turns: one light or none, and the colour of the vertex.
    for (const Step place : {Step::Place, Step::PlaceBillboard})
        for (const Step light : {Step::Light1None, Step::Light1Far, Step::Light1Point, Step::Light1Spot})
            for (const Step coordinates : {Step::ParticleTexture, Step::ParticleTextureIndirect}) {
                const List steps{Step::Declarations, place, light, Step::ColourFromVertex, coordinates, Step::Finish};
                if (place == Step::Place) t.check(steps, 50);
            }
}
TEST(ShaderSteps, PicturesAndEffects) {
    NEEDS_THE_GAME();
    Steps t;
    for (const List& texture : {List{}, List{Step::Texture}}) {
        t.check(List{Step::Declarations, Step::Flat, Step::PlaceFlat} + texture, 100);
        t.check(List{Step::Declarations, Step::FlatOpaque, Step::PlaceScreen} + texture, 100);
    }
    for (const Step effect : {Step::DistortionHeat, Step::DistortionDepth, Step::ColourMatrixTextures, Step::CurvedColourTextures, Step::BloomTextures})
        t.check(List{Step::Declarations, Step::Flat, Step::PlaceFlat, effect}, 100);
    t.check(List{Step::Declarations, Step::BlurCopy}, 100);
}
// Every vertex format of the game declares the same inputs as in the original's text.
TEST(ShaderSteps, Declarations) {
    NEEDS_THE_GAME();
    constexpr uint32_t kVertexFormats = 0x85e170, kFormats = 24;
    for (uint32_t n = 0; n < kFormats; ++n) {
        std::array<VertexElement, 10> format;
        std::memcpy(format.data(), program()->at(kVertexFormats + n * sizeof format), sizeof format);
        const shader::Shader a = parsed(assembled(header(format) + "mov oPos, v0\n")), b = parsed(vertex_shader_code(format, {}));
        std::vector<std::array<int, 3>> inputs[2];
        for (const shader::Shader* s : {&a, &b})
            for (const shader::Instruction& i : s->code)
                if (i.op == shader::Op::Dcl) inputs[s == &b].push_back({int(i.usage), i.usage_index, i.dest.index});
        EXPECT_EQ(inputs[0], inputs[1]) << "vertex format " << n;
    }
}
TEST(ShaderSteps, WholeShaders) {
    NEEDS_THE_GAME();
    Compare compare;
    compare.check(assembled(text_at(exe::kReplacementText)), replacement_shader_code(), "replacement", false, 100);
    compare.check(assembled(text_at(exe::kShadowText)), shadow_shader_code(), "shadow", true, 400);
    // The lit shader, as write_lit_shader() puts it together.
    for (uint32_t lights = 0; lights <= 3; ++lights)
        for (const bool ambient : {false, true})
            for (const bool textured : {false, true})
                for (const bool reflects : {false, true})
                    for (const bool sphere : {false, true}) {
                        std::string t = text_at(exe::kLitStart);
                        for (uint32_t n = 0; n < lights; ++n) t += text_at(exe::kLitLights[n]);
                        t += text_at(lights ? exe::kLitDiffuse : exe::kLitNoLight);
                        t += text_at(ambient ? exe::kLitAmbient : exe::kLitVertexColour);
                        if (textured) t += text_at(exe::kLitTexture);
                        if (reflects) t += text_at(exe::kLitReflection);
                        if (sphere) t += text_at(exe::kLitSphere);
                        t += text_at(exe::kLitEnd);
                        compare.check(assembled(t), lit_shader_code(lights, ambient, textured, reflects, sphere), "lit " + std::to_string(lights), true, 50);
                    }
}
// Every pixel shader; where the original's text does not assemble (the device then has none), ours is none either.
TEST(ShaderSteps, PixelShaders) {
    NEEDS_THE_GAME();
    Compare compare;
    std::vector<Pixel> none;
    for (uint32_t i = 1; i < uint32_t(Pixel::Count); ++i) {
        const Pixel p = Pixel(i);
        std::vector<uint32_t> original;
        const bool assembles = shader::assemble(text_at(p == Pixel::Blend ? exe::kBlendText : exe::piece(p).text), original);
        const std::vector<uint32_t> ours = pixel_shader_code(p);
        ASSERT_EQ(assembles, !ours.empty()) << "pixel shader " << i;
        if (assembles) compare.check(original, ours, "pixel shader " + std::to_string(i), false, 2000);
        else none.push_back(p);
    }
    EXPECT_EQ(none, std::vector<Pixel>{Pixel::CurvedColourMatrix});
}
