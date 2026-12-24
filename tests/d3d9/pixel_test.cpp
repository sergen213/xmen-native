// Small scenes from the guest's calls through the renderer to pixels, on llvmpipe unless XMN_TEST_HARDWARE=1 (scripts/gpu.sh).
#include "guest_d3d.h"
#include "render/renderer.h"
#include <cstdlib>
#include <filesystem>
#include <gtest/gtest.h>
using namespace xmn;
using namespace xmn::d3d9;
using namespace xmn::d3d9::test;

namespace {
std::unique_ptr<render::Renderer> g_renderer;                    // one for all tests: opening a device is slow
std::string g_error;

struct Point2 { float x, y, z, w; uint32_t color; float u, v; };
constexpr uint32_t kFlat = 0x144;                                 // XYZRHW | DIFFUSE | TEX1
constexpr uint32_t kRed = 0xffff0000, kGreen = 0xff00ff00, kBlue = 0xff0000ff, kWhite = 0xffffffff, kBlack = 0xff000000;

struct Screen {                                                   // pixels without their alpha
    std::vector<uint32_t> p;
    uint32_t at(uint32_t x, uint32_t y) const { return p[size_t(y) * 64 + x]; }
};
struct Scene : Game {
    Scene() : Game(*g_renderer) {
        (*this)(BeginScene);
        (*this)(Clear, {0, 0, 7, 0, bits(1), 0});
        (*this)(SetFVF, {kFlat});
    }
    Screen read() const {
        (*this)(EndScene);
        Mem<addr> back;
        (*this)(GetBackBuffer, {0, 0, 0, back});
        const Com to = make(CreateOffscreenPlainSurface, {64, 48, F_X8R8G8B8, POOL_SYSTEMMEM});
        EXPECT_EQ((*this)(GetRenderTargetData, {*back, to}), D3D_OK);
        Mem<LockedRect> l;
        to(SurfaceLockRect, {l, 0, LOCK_READONLY});
        Screen s;
        for (uint32_t y = 0; y < 48; ++y) for (uint32_t x = 0; x < 64; ++x) s.p.push_back(ref<uint32_t>(l->bits + y * uint32_t(l->pitch) + x * 4) | 0xff000000);
        to(SurfaceUnlockRect);
        to.release();
        Com{*back}.release();
        present();
        return s;
    }
    void state(uint32_t i, uint32_t v) const { (*this)(SetRenderState, {i, v}); }
};
// Corners in screen coordinates, as the user interface gives them.
std::vector<Point2> quad(float x0, float y0, float x1, float y1, uint32_t color, float z = 0.5f, float u1 = 1, float v1 = 1) {
    return {{x0, y0, z, 1, color, 0, 0}, {x1, y0, z, 1, color, u1, 0}, {x0, y1, z, 1, color, 0, v1}, {x1, y1, z, 1, color, u1, v1}};
}
void draw(const Game& g, const std::vector<Point2>& v) { const Mem<Point2> m(v); EXPECT_EQ(g(DrawPrimitiveUP, {TriangleStrip, 2, m, sizeof(Point2)}), D3D_OK); }
void run(std::function<void()> body) {
    if (!g_renderer) GTEST_SKIP() << g_error;
    on_guest(std::move(body));
}
} // namespace

TEST(Pixels, ScreenCoordinatesHitWholePixels) {
    run([] {
        const Scene g;
        draw(g, quad(10, 5, 20, 15, kRed));                        // pixel centres lie on whole numbers
        const Mem<Point2> fan({{30, 5, 0.5f, 1, kGreen, 0, 0}, {40, 5, 0.5f, 1, kGreen, 0, 0}, {40, 15, 0.5f, 1, kGreen, 0, 0}, {30, 15, 0.5f, 1, kGreen, 0, 0}});
        g(DrawPrimitiveUP, {TriangleFan, 2, fan, sizeof(Point2)});
        const Screen s = g.read();
        for (const auto& [x, c] : {std::pair{10u, kRed}, {30u, kGreen}}) {
            EXPECT_EQ(s.at(x, 5), c); EXPECT_EQ(s.at(x + 9, 14), c);
            EXPECT_EQ(s.at(x - 1, 5), kBlack); EXPECT_EQ(s.at(x, 4), kBlack); EXPECT_EQ(s.at(x + 10, 14), kBlack); EXPECT_EQ(s.at(x + 9, 15), kBlack);
        }
    });
}

TEST(Pixels, DynamicPiecesAndBaseVertices) {
    run([] {
        const Scene g;
        const uint32_t colors[4] = {kRed, kGreen, kBlue, kWhite};
        const Com b = g.vertices(16 * sizeof(Point2), USAGE_DYNAMIC | USAGE_WRITEONLY, POOL_DEFAULT), fixed = g.vertices(16 * sizeof(Point2)), i = g.indices(64);
        write(i, 0, std::vector<uint16_t>{9, 9, 0, 1, 2, 2, 1, 3, 4, 5, 6, 6, 5, 7});
        g(SetStreamSource, {0, b, 0, sizeof(Point2)});
        g(SetIndices, {i});
        for (uint32_t n = 0; n < 4; ++n) {                         // written with flags 0, drawn at once
            write(b, n * 4 * sizeof(Point2), quad(float(n * 10), 0, float(n * 10 + 10), 10, colors[n]));
            g(DrawPrimitive, {TriangleStrip, n * 4, 2});
        }
        for (uint32_t n = 0; n < 4; ++n) write(fixed, n * 4 * sizeof(Point2), quad(float(n * 10), 20, float(n * 10 + 10), 30, colors[n]));
        g(SetStreamSource, {0, fixed, 4 * sizeof(Point2), sizeof(Point2)}); // starts at the second one
        g(DrawIndexedPrimitive, {TriangleList, 0, 0, 4, 2, 2});
        g(DrawIndexedPrimitive, {TriangleList, 4, 4, 4, 8, 2});    // indices 4..7 on top of base 4: the fourth
        const Screen s = g.read();
        for (uint32_t n = 0; n < 4; ++n) EXPECT_EQ(s.at(n * 10 + 5, 5), colors[n]) << n;
        EXPECT_EQ(s.at(5, 25), kBlack); EXPECT_EQ(s.at(15, 25), kGreen); EXPECT_EQ(s.at(25, 25), kBlack); EXPECT_EQ(s.at(35, 25), kWhite);
        b.release(); fixed.release(); i.release();
    });
}

TEST(Pixels, TexturesWithPartialUpdates) {
    run([] {
        const Scene g;
        const Com t = g.texture(8, 8, 1, 0, F_R5G6B5);
        Mem<LockedRect> l;
        t(TextureLockRect, {0, l, 0, 0});
        for (uint32_t n = 0; n < 64; ++n) ref<uint16_t>(l->bits + n / 8 * uint32_t(l->pitch) + n % 8 * 2) = 0xf800;
        t(TextureUnlockRect, {0});
        const Mem<Rect> part{{3, 2, 5, 4}};
        t(TextureLockRect, {0, l, part, 0});
        for (uint32_t n = 0; n < 4; ++n) ref<uint16_t>(l->bits + n / 2 * uint32_t(l->pitch) + n % 2 * 2) = 0x07e0;
        t(TextureUnlockRect, {0});
        g(SetTexture, {0, t});
        g(SetTextureStageState, {0, TSS_COLOROP, 2});
        draw(g, quad(9.5f, 9.5f, 17.5f, 17.5f, kWhite));           // one texel per pixel
        const Screen s = g.read();
        for (uint32_t y = 0; y < 8; ++y) for (uint32_t x = 0; x < 8; ++x)
            EXPECT_EQ(s.at(10 + x, 10 + y), x >= 3 && x < 5 && y >= 2 && y < 4 ? kGreen : kRed) << x << " " << y;
        t.release();
    });
}

TEST(Pixels, TargetWithoutAlphaCountsAsOpaque) {
    run([] {
        const Scene g;                                              // cleared with alpha 0
        g.state(RS_ALPHABLENDENABLE, 1);
        g.state(RS_SRCBLEND, 7);                                    // DESTALPHA, INVDESTALPHA
        g.state(RS_DESTBLEND, 8);
        draw(g, quad(0, 0, 10, 10, kRed));
        EXPECT_EQ(g.read().at(5, 5), kRed);
    });
}

TEST(Pixels, ClearsDepthAndCulling) {
    run([] {
        const Scene g;
        const Mem<Rect> r{{0, 0, 20, 20}, {30, 0, 100, 20}};
        g(Clear, {2, r, 1, kBlue, 0, 0});
        const Mem<Viewport> v{{0, 0, 40, 48, 0, 1}};
        g(SetViewport, {v});
        draw(g, quad(0, 10, 64, 20, kRed, 0.5f));                  // cut off by the viewport
        draw(g, quad(0, 15, 40, 20, kGreen, 0.6f));                // behind
        auto back = quad(0, 30, 40, 40, kWhite);
        std::swap(back[1], back[2]);                               // counter-clockwise: culled
        draw(g, back);
        g.state(RS_CULLMODE, 2);
        draw(g, quad(0, 40, 40, 48, kWhite));                      // and now the other one
        const Screen s = g.read();
        EXPECT_EQ(s.at(5, 5), kBlue); EXPECT_EQ(s.at(25, 5), kBlack); EXPECT_EQ(s.at(63, 5), kBlue);
        EXPECT_EQ(s.at(39, 12), kRed); EXPECT_EQ(s.at(40, 12), kBlue); EXPECT_EQ(s.at(10, 17), kRed);
        EXPECT_EQ(s.at(10, 35), kBlack); EXPECT_EQ(s.at(10, 45), kBlack);
    });
}

TEST(Pixels, TargetsCopiesAndLocks) {
    run([] {
        const Scene g;
        const Com t = g.texture(16, 16, 1, USAGE_RENDERTARGET, F_A8R8G8B8, POOL_DEFAULT), s = g.surface_of(t);
        const Com plain = g.make(CreateOffscreenPlainSurface, {4, 4, F_A8R8G8B8, POOL_DEFAULT});
        Mem<addr> back;
        g(GetRenderTarget, {0, back});
        g(SetRenderTarget, {0, s});
        g(SetDepthStencilSurface, {0});
        g(Clear, {0, 0, 1, kGreen, 0, 0});
        draw(g, quad(0, 0, 8, 16, kRed));
        g(SetRenderTarget, {0, *back});
        const Mem<Rect> half{{0, 0, 16, 8}}, to{{32, 0, 64, 8}};
        EXPECT_EQ(g(StretchRect, {s, half, *back, to, 1}), D3D_OK);
        g(SetTexture, {0, t});
        g(SetTextureStageState, {0, TSS_COLOROP, 2});
        draw(g, quad(-0.5f, 19.5f, 15.5f, 35.5f, kWhite));
        EXPECT_EQ(g(ColorFill, {plain, 0, 0x01020304}), D3D_OK);
        Mem<LockedRect> l;
        ASSERT_EQ(plain(SurfaceLockRect, {l, 0, LOCK_READONLY}), D3D_OK);
        EXPECT_EQ(ref<uint32_t>(l->bits + uint32_t(l->pitch) + 4), 0x01020304u);
        plain(SurfaceUnlockRect);
        const Screen p = g.read();
        EXPECT_EQ(p.at(33, 4), kRed); EXPECT_EQ(p.at(62, 4), kGreen); EXPECT_EQ(p.at(40, 9), kBlack);
        EXPECT_EQ(p.at(2, 25), kRed); EXPECT_EQ(p.at(12, 25), kGreen);
        g(SetTexture, {0, 0});
        Com{*back}.release(); plain.release(); s.release(); t.release();
    });
}

int main(int argc, char** argv) {
    ::testing::InitGoogleTest(&argc, argv);
    guest::init_memory();                                         // before a driver takes the low addresses
    setenv("SDL_VIDEO_DRIVER", "offscreen", 0);
    if (const char* hardware = std::getenv("XMN_TEST_HARDWARE"); !hardware || *hardware != '1') {
        setenv("LIBGL_ALWAYS_SOFTWARE", "1", 1);
        setenv("GALLIUM_DRIVER", "llvmpipe", 1);
        constexpr const char* mesa = "/usr/share/glvnd/egl_vendor.d/50_mesa.json";
        if (std::filesystem::exists(mesa)) setenv("__EGL_VENDOR_LIBRARY_FILENAMES", mesa, 1);
    }
    if (!::testing::GTEST_FLAG(list_tests)) {
        render::RendererDesc d;
        d.api = gpu::Api::OpenGL;
        d.validation = true;
        g_renderer = render::Renderer::create(d, g_error);
    }
    const int result = RUN_ALL_TESTS();
    set_sink(nullptr);
    g_renderer.reset();
    return result;
}
