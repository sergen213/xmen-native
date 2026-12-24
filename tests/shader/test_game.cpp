// The shader texts of the user's own copy, assembled, translated, compiled for both interfaces and compared with an
// interpreter. Needs XMN_GAME_DIR, the folder with Xmen.exe.
#include "check.h"
#include "shader/bytecode.h"
#include <algorithm>
#include <cfloat>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <random>

using namespace xmn::shader;
using namespace xmn::shader::test;

namespace {
struct Text { std::string name, text; };
std::vector<Text> game_shaders() {
    std::vector<Text> r;
    const char* folder = std::getenv("XMN_GAME_DIR");
    if (!folder) return r;
    std::error_code e;
    for (const auto& f : std::filesystem::directory_iterator(std::filesystem::path(folder) / "shaders", e)) {
        std::ifstream in(f.path(), std::ios::binary);
        if (f.path().extension() == ".txt") r.push_back({f.path().filename().string(), std::string(std::istreambuf_iterator<char>(in), {})});
    }
    std::ranges::sort(r, {}, &Text::name);
    return r;
}

// Direct interpretation of vs_1_1 and ps_1_1 instructions, written from the reference pages and independent of the translator.
struct Machine {
    const Shader* s;
    std::array<Vec4, 16> input{};
    std::array<Vec4, 256> constants{};
    std::array<Vec4, 12> r{};
    std::array<Vec4, 4> t{}, texture{};
    std::array<Vec4, 2> color{Vec4{1, 1, 1, 1}, Vec4{}};
    std::array<Vec4, 8> texcoord{};
    Vec4 position{}, fog{1, 1, 1, 1};
    int a0 = 0;

    static float times(float a, float b) { return a == 0 || b == 0 ? 0 : a * b; }
    Vec4 fetch(const Source& o, unsigned row = 0) const {
        const int index = static_cast<int>(o.index + row) + (o.relative.used ? a0 : 0);
        Vec4 raw{};
        if (o.type == Reg::Temp) raw = r[index];
        else if (o.type == Reg::Input) raw = input[index];
        else if (o.type == Reg::Addr) raw = t[index];
        else if (index >= 0 && index < 256) raw = constants[index];
        Vec4 v;
        for (unsigned n = 0; n < 4; ++n) {
            float x = raw[o.component(n)];
            if (!s->vertex && o.type == Reg::Const) x = std::clamp(x, -1.f, 1.f);
            switch (o.modifier) {
            case Mod::Neg: x = -x; break;
            case Mod::Comp: x = 1 - x; break;
            case Mod::Bias: x -= .5f; break;
            case Mod::Sign: x = 2 * x - 1; break;
            default: break;
            }
            v[n] = x;
        }
        return v;
    }
    static float dot(const Vec4& a, const Vec4& b, int n) {
        float sum = 0;
        for (int k = 0; k < n; ++k) sum += times(a[k], b[k]);
        return sum;
    }
    bool step(const Instruction& i) {
        if (i.op == Op::Dcl) return true;
        if (i.op == Op::Def) return constants[i.dest.index] = std::bit_cast<Vec4>(i.immediate), true;
        Vec4 a{}, b{}, c{}, v{};
        if (i.source_count > 0) a = fetch(i.source[0]);
        if (i.source_count > 1) b = fetch(i.source[1]);
        if (i.source_count > 2) c = fetch(i.source[2]);
        auto each = [&](auto f) { for (int n = 0; n < 4; ++n) v[n] = f(n); };
        auto all = [&](float x) { v = {x, x, x, x}; };
        auto inverse = [](float x) { return x == 0 ? FLT_MAX : std::clamp(1 / x, -FLT_MAX, FLT_MAX); };
        switch (i.op) {
        case Op::Tex: v = texture[i.dest.index]; break;
        case Op::Mov: v = a; break;
        case Op::Add: each([&](int n) { return a[n] + b[n]; }); break;
        case Op::Sub: each([&](int n) { return a[n] - b[n]; }); break;
        case Op::Mul: each([&](int n) { return times(a[n], b[n]); }); break;
        case Op::Mad: each([&](int n) { return times(a[n], b[n]) + c[n]; }); break;
        case Op::Lrp: each([&](int n) { return times(a[n], b[n] - c[n]) + c[n]; }); break;
        case Op::Min: each([&](int n) { return std::min(a[n], b[n]); }); break;
        case Op::Max: each([&](int n) { return std::max(a[n], b[n]); }); break;
        case Op::Slt: each([&](int n) { return a[n] < b[n] ? 1.f : 0.f; }); break;
        case Op::Sge: each([&](int n) { return a[n] >= b[n] ? 1.f : 0.f; }); break;
        case Op::Dp3: all(dot(a, b, 3)); break;
        case Op::Dp4: all(dot(a, b, 4)); break;
        case Op::Rcp: all(inverse(a[3])); break;
        case Op::Rsq: all(a[3] == 0 ? FLT_MAX : 1 / std::sqrt(std::abs(a[3]))); break;
        case Op::ExpP: v = {std::exp2(std::floor(a[3])), a[3] - std::floor(a[3]), std::exp2(a[3]), 1}; break;
        case Op::Lit: v = {1, std::max(a[0], 0.f), a[0] > 0 && a[1] > 0 ? std::pow(a[1], std::clamp(a[3], -127.9961f, 127.9961f)) : 0, 1}; break;
        case Op::Frc: each([&](int n) { return a[n] - std::floor(a[n]); }); break;
        case Op::Dst: v = {1, times(a[1], b[1]), a[2], b[3]}; break;
        case Op::Cnd: each([&](int n) { return a[n] > .5f ? b[n] : c[n]; }); break;
        case Op::M4x4: case Op::M4x3: case Op::M3x4: case Op::M3x3: case Op::M3x2:
            for (unsigned n = 0; n < matrix_rows(i.op); ++n) v[n] = dot(a, fetch(i.source[1], n), i.op == Op::M4x4 || i.op == Op::M4x3 ? 4 : 3);
            break;
        default: return false;
        }
        const Dest& d = i.dest;
        if (s->vertex && d.type == Reg::Addr) return a0 = static_cast<int>(std::floor(v[0])), true;
        const bool limited = d.type == Reg::AttrOut || (d.type == Reg::RastOut && d.index == 1) || d.saturate;
        Vec4& to = d.type == Reg::Temp ? r[d.index] : d.type == Reg::Addr ? t[d.index] : d.type == Reg::AttrOut ? color[d.index] : d.type == Reg::Output ? texcoord[d.index] : d.index ? fog : position;
        for (unsigned n = 0; n < 4; ++n) {
            if (!(d.mask >> n & 1) || (matrix_rows(i.op) && n >= matrix_rows(i.op))) continue;
            float x = std::ldexp(v[n], d.shift);
            if (limited) x = std::clamp(x, 0.f, 1.f);
            if (!s->vertex) x = std::clamp(x, -8.f, 8.f);
            to[n] = x;
        }
        return true;
    }
};
} // namespace

TEST(Game, EveryShader) {
    const std::vector<Text> shaders = game_shaders();
    if (shaders.empty()) GTEST_SKIP() << "XMN_GAME_DIR is not set or has no shaders folder";
    std::string error;
    const bool software = available(error);

    FixedVertexKey fv;
    fv.has_normal = fv.has_color0 = fv.lighting = fv.specular = true, fv.light_count = 1, fv.light_types[0] = 1, fv.texcoord_count = 1, fv.texcoord_sizes = 1;
    const Result vertex = fixed_vertex(fv);
    FixedPixelKey fp;
    fp.stages[0] = {.color_op = 4, .color_arg1 = 2, .color_arg2 = 0, .alpha_op = 4, .alpha_arg1 = 2, .alpha_arg2 = 0, .texture_bound = true};
    fp.specular = fp.common.alpha_test = true;
    const Result pixel = fixed_pixel(fp);
    ASSERT_TRUE(vertex.ok && pixel.ok);

    std::mt19937 random(7);
    std::uniform_real_distribution<float> unit(0, 1), wide(-2, 2);
    std::vector<std::string> vertex_texts, pixel_texts;
    for (const Text& t : shaders) {
        SCOPED_TRACE(t.name);
        const std::vector<uint32_t> tokens = assemble(t.text, error);
        ASSERT_FALSE(tokens.empty()) << error;
        Shader s;
        ASSERT_TRUE(parse(tokens, s, error)) << error;
        const Result r = s.vertex ? translate_vertex(tokens, {}) : translate_pixel(tokens, {});
        ASSERT_TRUE(r.ok) << r.error;
        ASSERT_TRUE(s.vertex ? to_spirv(r.text, pixel.text, error) : to_spirv(vertex.text, r.text, error)) << error;
        (s.vertex ? vertex_texts : pixel_texts).push_back(r.text);
        if (!software) continue;

        std::array<Vec4, 256> constants;
        // Some shaders take the fraction of large numbers. Input where a change in the last bits already shows in the result
        // cannot tell right from wrong, so other input is drawn then.
        Machine m{&s};
        for (int attempt = 0;; ++attempt) {
            ASSERT_LT(attempt, 50);
            m = Machine{&s};
            for (Vec4& v : m.input) for (float& x : v) x = s.vertex ? wide(random) : unit(random);
            for (Vec4& v : m.constants) for (float& x : v) x = wide(random);
            for (Vec4& v : m.texture) for (float& x : v) x = unit(random);
            for (const Input& i : r.info.inputs)
                if (i.usage == Usage::BlendIndices) for (float& x : m.input[i.reg]) x = static_cast<float>(random() % 60 + 10);
            Machine moved = m;
            for (Vec4& v : moved.constants) for (float& x : v) x *= 1 + 0x1p-21f;
            constants = m.constants;
            for (const Instruction& i : s.code) ASSERT_TRUE(m.step(i) && moved.step(i)) << name(i.op);
            bool stable = close(m.position, moved.position, 1e-4f) && close(m.color[0], moved.color[0]) && close(m.color[1], moved.color[1]) && close(m.r[0], moved.r[0], s.vertex ? INFINITY : 1e-4f);
            for (int n = 0; n < 8; ++n) stable &= bool(close(m.texcoord[n], moved.texcoord[n], 1e-4f));
            if (stable) break;
        }
        Bindings b;
        b.set(s.vertex ? 0 : 2, constants);
        b.set(4, DrawParams{});
        if (s.vertex) {
            VertexResult got;
            ASSERT_TRUE(run_vertex(r.text, m.input, b, got, error)) << error;
            EXPECT_TRUE(close(got.position, m.position, 2e-3f)) << r.text;
            for (int n = 0; n < 2; ++n) EXPECT_TRUE(close(got.color[n], m.color[n], 2e-3f)) << r.text;
            EXPECT_NEAR(got.fog, m.fog[0], 2e-3f);
            for (const Instruction& i : s.code) {
                if (!i.has_dest || i.dest.type != Reg::Output) continue;
                for (unsigned n = 0; n < 4; ++n) {
                    if (!(i.dest.mask >> n & 1)) continue;
                    EXPECT_NEAR(got.texcoord[i.dest.index][n], m.texcoord[i.dest.index][n], 2e-3f * std::max(1.f, std::abs(m.texcoord[i.dest.index][n]))) << r.text;
                }
            }
        } else {
            PixelInput in;
            std::copy_n(m.input.begin(), 2, in.varyings.begin());
            for (unsigned n = 0; n < 4; ++n) b.textures[n] = {Texture::Constant, 0, m.texture[n]};
            PixelResult got;
            ASSERT_TRUE(run_pixel(r.text, in, b, got, error)) << error;
            Vec4 want = m.r[0];
            for (float& x : want) x = std::clamp(x, 0.f, 1.f);
            EXPECT_TRUE(close(got.color[0], want, 1e-3f)) << r.text;
        }
    }
    // Vertex and pixel shaders of the game with each other
    ASSERT_FALSE(vertex_texts.empty() || pixel_texts.empty());
    for (size_t n = 0; n < std::max(vertex_texts.size(), pixel_texts.size()); ++n) {
        const std::string &v = vertex_texts[n % vertex_texts.size()], &p = pixel_texts[n % pixel_texts.size()];
        ASSERT_TRUE(to_spirv(v, p, error)) << error;
        if (software) { ASSERT_TRUE(link_opengl(v, p, error)) << error; }
    }
    RecordProperty("shaders", static_cast<int>(shaders.size()));
}
