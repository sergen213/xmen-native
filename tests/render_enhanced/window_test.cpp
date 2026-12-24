// What the window gets: ordinary pictures untouched, HDR windows the right brightness.
#include "fixture.h"
#include "render/present.h"
#include <cstring>

namespace xmn::render::enhanced::test {
namespace {
class WindowTest : public EnhancedTest {};
constexpr uint32_t kSide = 64;
float pq(float nits) {
    const float y = std::pow(nits / 10000, 0.1593017578125f);
    return std::pow((0.8359375f + 18.8515625f * y) / (1 + 18.6875f * y), 78.84375f);
}

TEST_P(WindowTest, OrdinaryWindowsShowEveryValueUnchanged) {
    std::vector<uint8_t> v(size_t(kSide) * kSide * 4);
    for (size_t n = 0; n < v.size(); ++n) v[n] = n % 4 == 3 ? 255 : uint8_t(n * 37 + n / 256);
    const Ref<Texture> picture = make_texture(kSide, kSide, Format::RGBA8, std::as_bytes(std::span(v))), window = make_target(kSide, kSide, Format::RGBA8);
    Presenter p;
    p.draw(dev(), picture.get(), window.get(), {0, 0, kSide, kSide, int(kSide), int(kSide)}, nullptr);
    const Image got = read(window.get());
    ASSERT_EQ(got.bytes.size(), v.size());
    EXPECT_EQ(std::memcmp(got.bytes.data(), v.data(), v.size()), 0);
}

TEST_P(WindowTest, HdrWindowsGetTheBrightnessInTheirOwnUnits) {
    // Left half white at 200, right half black; with a highlight of 1000 cd/m2 below.
    const auto half = [](float x) { int e = 0; const float m = std::frexp(x, &e); return x > 0 ? uint16_t((e + 14) << 10 | int((m * 2 - 1) * 1024 + 0.5f)) : uint16_t(0); };
    std::vector<uint16_t> v;
    for (uint32_t y = 0; y < kSide; ++y) for (uint32_t x = 0; x < kSide; ++x) {
        const uint16_t light = half(x >= kSide / 2 ? 0 : y < kSide / 2 ? 200 / 80.f : 1000 / 80.f);
        v.insert(v.end(), {light, light, light, 0x3c00});
    }
    const Ref<Texture> picture = make_texture(kSide, kSide, Format::RGBA16F, std::as_bytes(std::span(v)));
    struct Case { gpu::ColorSpace space; Format format; };
    for (const Case c : {Case{gpu::ColorSpace::Hdr10, Format::RGB10A2}, Case{gpu::ColorSpace::ScRgb, Format::RGBA16F}}) {
        SCOPED_TRACE(int(c.space));
        const bool ten = c.space == gpu::ColorSpace::Hdr10;
        const auto value = [&](float nits) { return ten ? pq(nits) : nits / 80; };
        for (const uint32_t side : {kSide, kSide / 2 * 3, kSide / 4}) { // as large, larger, smaller; bars at the sides
            const Ref<Texture> window = make_target(side + 20, side, c.format);
            Presenter p;
            p.draw(dev(), picture.get(), window.get(), {10, 0, float(side), float(side), int(kSide), int(kSide)}, nullptr, c.space);
            const Image got = read(window.get());
            for (int k = 0; k < 3; ++k) {
                EXPECT_NEAR(got.color(12, 2)[size_t(k)], value(200), 0.003f) << "white";
                EXPECT_NEAR(got.color(12, side - 2)[size_t(k)], value(1000), ten ? 0.003f : 0.02f) << "highlight";
                EXPECT_NEAR(got.color(side + 6, side / 2)[size_t(k)], 0, 0.001f) << "black";
                EXPECT_EQ(got.color(3, side / 2)[size_t(k)], 0) << "bar";
            }
        }
    }
}
XMN_GPU_TESTS(WindowTest);
} // namespace
} // namespace xmn::render::enhanced::test
