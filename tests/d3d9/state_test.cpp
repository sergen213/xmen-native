// State blocks, defaults, Reset, clears, caps and the gamma ramp.
#include "guest_d3d.h"
#include <gtest/gtest.h>
using namespace xmn;
using namespace xmn::d3d9;
using namespace xmn::d3d9::test;

namespace {
uint32_t render_state(const Game& g, uint32_t i) { Mem<uint32_t> v; EXPECT_EQ(g(GetRenderState, {i, v}), D3D_OK); return *v; }
std::vector<Command> clears(const Frame& f) { std::vector<Command> v; for (const Command& c : f.commands) if (c.type == CommandType::Clear) v.push_back(c); return v; }
bool is(const gpu::Region& r, uint32_t x, uint32_t y, uint32_t w, uint32_t h) { return r.x == x && r.y == y && r.width == w && r.height == h; }
} // namespace

TEST(State, RecordedBlocksHoldOnlyWhatWasSet) {
    on_guest([] {
        Recorder r;
        const Game g(r);
        g(SetRenderState, {RS_ALPHAREF, 5});
        g(SetRenderState, {RS_FOGENABLE, 1});
        ASSERT_EQ(g(BeginStateBlock), D3D_OK);
        EXPECT_EQ(g(BeginStateBlock), D3DERR_INVALIDCALL);
        g(SetRenderState, {RS_ALPHAREF, 77});
        Mem<float> c{1, 2, 3, 4};
        g(SetVertexShaderConstantF, {9, c, 1});
        g(LightEnable, {2, 1});
        EXPECT_EQ(render_state(g, RS_ALPHAREF), 5u);              // the device itself does not change
        Mem<addr> out;
        EXPECT_EQ(g(CreateStateBlock, {1, out}), D3DERR_INVALIDCALL);
        ASSERT_EQ(g(EndStateBlock, {out}), D3D_OK);
        const Com block{*out};
        EXPECT_EQ(g(EndStateBlock, {out}), D3DERR_INVALIDCALL);
        g(SetRenderState, {RS_FOGENABLE, 0});
        EXPECT_EQ(block(BlockApply), D3D_OK);
        EXPECT_EQ(render_state(g, RS_ALPHAREF), 77u);
        EXPECT_EQ(render_state(g, RS_FOGENABLE), 0u);
        Mem<float> got(4);
        g(GetVertexShaderConstantF, {9, got, 1});
        EXPECT_EQ(got[3], 4.f);
        Mem<Light> light;
        EXPECT_EQ(g(GetLight, {2, light}), D3D_OK);               // enabling an unknown light creates a white one along z
        EXPECT_EQ(light->type, 3u); EXPECT_EQ(light->diffuse[0], 1.f); EXPECT_EQ(light->direction[2], 1.f);
        g(SetRenderState, {RS_ALPHAREF, 88});
        EXPECT_EQ(block(BlockCapture), D3D_OK);
        g(SetRenderState, {RS_ALPHAREF, 0});
        block(BlockApply);
        EXPECT_EQ(render_state(g, RS_ALPHAREF), 88u);
        block.release();
    });
}

TEST(State, PixelAndVertexBlocks) {
    on_guest([] {
        Recorder r;
        const Game g(r);
        Mem<addr> out;
        EXPECT_EQ(g(CreateStateBlock, {0, out}), D3DERR_INVALIDCALL);
        EXPECT_EQ(g(CreateStateBlock, {4, out}), D3DERR_INVALIDCALL);
        const Com pixel = g.make(CreateStateBlock, {2}), vertex = g.make(CreateStateBlock, {3});
        g(SetRenderState, {RS_ALPHABLENDENABLE, 1});
        g(SetRenderState, {RS_CULLMODE, 1});
        g(SetTextureStageState, {0, TSS_COLOROP, 2});
        g(SetTextureStageState, {0, TSS_TEXCOORDINDEX, 3});
        pixel(BlockApply);
        EXPECT_EQ(render_state(g, RS_ALPHABLENDENABLE), 0u);
        EXPECT_EQ(render_state(g, RS_CULLMODE), 1u);
        Mem<uint32_t> v;
        g(GetTextureStageState, {0, TSS_COLOROP, v});
        EXPECT_EQ(*v, 4u);
        g(SetTextureStageState, {0, TSS_TEXCOORDINDEX, 3});
        vertex(BlockApply);
        EXPECT_EQ(render_state(g, RS_CULLMODE), 3u);
        g(GetTextureStageState, {0, TSS_TEXCOORDINDEX, v});
        EXPECT_EQ(*v, 0u);
        pixel.release(); vertex.release();
    });
}

TEST(State, ResetRestoresTheDefaults) {
    on_guest([] {
        Recorder r;
        const Game g(r);
        EXPECT_EQ(render_state(g, RS_ZENABLE), 1u);
        const Com t = g.texture(4, 4);
        g(SetTexture, {0, t});
        g(SetRenderState, {RS_LIGHTING, 0});
        g(BeginStateBlock);                                       // left open; Reset ends it
        Mem<PresentParameters> p;
        *p = {.width = 100, .height = 80, .format = F_X8R8G8B8, .count = 1, .swap_effect = 1, .window = 5, .windowed = 1, .auto_depth = 0};
        ASSERT_EQ(g(Reset, {p}), D3D_OK);
        EXPECT_EQ(r.width, 100u); EXPECT_FALSE(r.fullscreen);
        EXPECT_EQ(render_state(g, RS_ZENABLE), 0u);               // no depth buffer
        EXPECT_EQ(render_state(g, RS_LIGHTING), 1u);
        EXPECT_EQ(t.release(), 0u);
        Mem<addr> out;
        EXPECT_EQ(g(GetDepthStencilSurface, {out}), D3DERR_NOTFOUND);
        Mem<Viewport> v;
        g(GetViewport, {v});
        EXPECT_EQ(v->width, 100u); EXPECT_EQ(v->max_z, 1.f);
        g.present();
        EXPECT_EQ(r.frames.back()->back_buffer->desc.width, 100u);
        EXPECT_EQ(g(BeginStateBlock), D3D_OK);
        g(EndStateBlock, {out});
        Com{*out}.release();
    });
}

TEST(State, ClearsObeyViewportScissorAndTarget) {
    on_guest([] {
        Recorder r;
        const Game g(r);                                          // 64 x 48
        const auto one = [&](std::initializer_list<uint32_t> args) { r.clear(); EXPECT_EQ(g(Clear, args), D3D_OK); g.present(); return clears(*r.frames.back()); };
        auto c = one({0, 0, 7, 0x80ff0000, bits(0.5f), 3});
        ASSERT_EQ(c.size(), 1u);
        EXPECT_TRUE(is(c[0].region, 0, 0, 64, 48));
        EXPECT_EQ(c[0].flags, 7u); EXPECT_EQ(c[0].depth, 0.5f); EXPECT_EQ(c[0].stencil, 3u); EXPECT_EQ(c[0].color[0], 1.f); EXPECT_EQ(c[0].color[3], 128 / 255.f);
        Mem<Viewport> v{{10, 20, 200, 10, 0, 1}};
        g(SetViewport, {v});
        c = one({0, 0, 1, 0, 0, 0});
        EXPECT_TRUE(is(c.at(0).region, 10, 20, 54, 10));          // cut off at the target
        Mem<Rect> s{{0, 25, 30, 48}};
        g(SetScissorRect, {s});
        c = one({0, 0, 1, 0, 0, 0});
        EXPECT_TRUE(is(c.at(0).region, 10, 20, 54, 10));          // the test is off
        g(SetRenderState, {RS_SCISSORTESTENABLE, 1});
        c = one({0, 0, 1, 0, 0, 0});
        EXPECT_TRUE(is(c.at(0).region, 10, 25, 20, 5));
        Mem<Rect> rects{{0, 0, 12, 48}, {50, 0, 60, 48}, {20, 28, 22, 29}};
        c = one({3, rects, 1, 0, 0, 0});
        ASSERT_EQ(c.size(), 2u);                                  // the second one lies outside of the scissor rectangle
        EXPECT_TRUE(is(c[0].region, 10, 25, 2, 5));
        EXPECT_TRUE(is(c[1].region, 20, 28, 2, 1));
    });
}

TEST(State, ClearOfAMissingDepthBufferFails) {
    on_guest([] {
        Recorder r;
        const Game g(r, 64, 48, 0);
        EXPECT_EQ(g(Clear, {0, 0, 3, 0, bits(1), 0}), D3DERR_INVALIDCALL);
        EXPECT_EQ(g(Clear, {0, 0, 1, 0, 0, 0}), D3D_OK);
        g.present();
        EXPECT_EQ(clears(*r.frames.back()).size(), 1u);
    });
}

TEST(State, RenderTargetResetsViewportAndScissor) {
    on_guest([] {
        Recorder r;
        const Game g(r);
        const Com t = g.texture(32, 16, 2, USAGE_RENDERTARGET, F_A8R8G8B8, POOL_DEFAULT), s = g.surface_of(t, 1);
        EXPECT_EQ(g(SetRenderTarget, {0, 0}), D3DERR_INVALIDCALL);
        const Com plain = g.texture(4, 4), wrong = g.surface_of(plain);
        EXPECT_EQ(g(SetRenderTarget, {0, wrong}), D3DERR_INVALIDCALL);
        ASSERT_EQ(g(SetRenderTarget, {0, s}), D3D_OK);
        Mem<Viewport> v;
        Mem<Rect> sc;
        g(GetViewport, {v}); g(GetScissorRect, {sc});
        EXPECT_EQ(v->width, 16u); EXPECT_EQ(v->height, 8u); EXPECT_EQ(sc->right, 16); EXPECT_EQ(sc->bottom, 8);
        g(Clear, {0, 0, 1, 0, 0, 0});
        g.present();
        const Frame& f = *r.frames.back();
        const Targets& targets = f.targets[clears(f).at(0).index];
        EXPECT_EQ(targets.color_level[0], 1u); EXPECT_EQ(targets.width, 16u);
        wrong.release(); plain.release(); s.release(); t.release();
    });
}

TEST(State, Gamma) {
    on_guest([] {
        Recorder r;
        const Game g(r);
        Mem<uint16_t> ramp(768);
        for (uint32_t i = 0; i < 768; ++i) ramp[i] = uint16_t((i % 256) << 8);
        g(SetGammaRamp, {0, 0, ramp});
        g.present();
        EXPECT_FALSE(r.frames.back()->has_gamma);                 // 8-bit values shifted up are the identity too
        for (uint32_t i = 0; i < 768; ++i) ramp[i] = uint16_t((i % 256) << 7);
        g(SetGammaRamp, {0, 0, ramp});
        g.present();
        ASSERT_TRUE(r.frames.back()->has_gamma);
        EXPECT_EQ(r.frames.back()->gamma[256 + 255], 255 << 7);
        Mem<uint16_t> back(768);
        g(GetGammaRamp, {0, back});
        EXPECT_EQ(back[700], ramp[700]);
        for (uint32_t i = 0; i < 768; ++i) ramp[i] = uint16_t((i % 256) * 257);
        g(SetGammaRamp, {0, 0, ramp});
        g.present();
        EXPECT_FALSE(r.frames.back()->has_gamma);
    });
}

// These setters run as guest code and write into the state without a host call.
TEST(State, GuestSideSettersStoreAndRefuse) {
    on_guest([] {
        Recorder r;
        const Game g(r);
        Mem<uint32_t> v;
        for (uint32_t i = 0; i < 256; ++i) EXPECT_EQ(g(SetRenderState, {i, i * 7 + 1}), D3D_OK);
        for (uint32_t i = 0; i < 256; ++i) EXPECT_EQ(render_state(g, i), i * 7 + 1);
        EXPECT_EQ(g(SetRenderState, {256, 0}), D3DERR_INVALIDCALL);
        for (uint32_t s = 0; s < 8; ++s) for (uint32_t i = 0; i < 33; ++i) EXPECT_EQ(g(SetTextureStageState, {s, i, s * 100 + i}), D3D_OK);
        for (uint32_t s = 0; s < 8; ++s) for (uint32_t i = 0; i < 33; ++i) { g(GetTextureStageState, {s, i, v}); EXPECT_EQ(*v, s * 100 + i); }
        EXPECT_EQ(g(SetTextureStageState, {8, 1, 0}), D3DERR_INVALIDCALL); EXPECT_EQ(g(SetTextureStageState, {0, 33, 0}), D3DERR_INVALIDCALL);
        for (const uint32_t s : {0u, 15u, 257u, 260u}) for (uint32_t i = 0; i < 14; ++i) EXPECT_EQ(g(SetSamplerState, {s, i, s * 100 + i}), D3D_OK);
        for (const uint32_t s : {0u, 15u, 257u, 260u}) for (uint32_t i = 0; i < 14; ++i) { g(GetSamplerState, {s, i, v}); EXPECT_EQ(*v, s * 100 + i); }
        EXPECT_EQ(g(SetSamplerState, {16, 0, 0}), D3DERR_INVALIDCALL); EXPECT_EQ(g(SetSamplerState, {0, 14, 0}), D3DERR_INVALIDCALL);

        Mem<Matrix> m, n;
        for (const uint32_t which : {2u, 3u, 16u, 256u, 511u}) {
            for (int i = 0; i < 16; ++i) m->m[i / 4][i % 4] = float(which + uint32_t(i));
            EXPECT_EQ(g(SetTransform, {which, m}), D3D_OK);
            EXPECT_EQ(g(GetTransform, {which, n}), D3D_OK);
            EXPECT_EQ(std::memcmp(ptr(m), ptr(n), 64), 0);
        }
        g(GetTransform, {17, n});
        EXPECT_EQ(n->m[2][2], 1.f); EXPECT_EQ(n->m[2][3], 0.f);
        EXPECT_EQ(g(SetTransform, {512, m}), D3DERR_INVALIDCALL);

        const auto constants = [&](int set, int get, uint32_t limit) {
            Mem<float> in(260 * 4), out(260 * 4);
            for (uint32_t i = 0; i < 260 * 4; ++i) in[i] = float(i);
            EXPECT_EQ(g(set, {0, in, limit}), D3D_OK);
            EXPECT_EQ(g(set, {limit - 1, in, 1}), D3D_OK);
            EXPECT_EQ(g(set, {5, in, 0}), D3D_OK);
            EXPECT_EQ(g(set, {limit - 1, in, 2}), D3DERR_INVALIDCALL);
            EXPECT_EQ(g(set, {limit, in, 0}), D3DERR_INVALIDCALL);
            EXPECT_EQ(g(set, {1, in, ~0u}), D3DERR_INVALIDCALL);
            EXPECT_EQ(g(get, {0, out, limit}), D3D_OK);
            EXPECT_EQ(std::memcmp(ptr(in), ptr(out), (limit - 1) * 16), 0);
            EXPECT_EQ(out[(limit - 1) * 4 + 3], 3.f);
        };
        constants(SetVertexShaderConstantF, GetVertexShaderConstantF, 256);
        constants(SetPixelShaderConstantF, GetPixelShaderConstantF, 224);
    });
}

// Positions in D3DCAPS9, checked by the values that programs of the time ask for.
TEST(State, Caps) {
    on_guest([] {
        Recorder r;
        const Game g(r);
        Mem<uint32_t> c(76);
        EXPECT_EQ(g(GetDeviceCaps, {c}), D3D_OK);
        EXPECT_EQ(c[0], 1u);                                      // hardware device
        EXPECT_EQ(c[8] & 0xf2u, 0xf2u);                           // depth mask, all cull modes, colour mask
        EXPECT_EQ(c[8] & 0x20800u, 0x20800u);                     // blend operations, separate alpha
        EXPECT_FALSE(c[8] & 0x200000u);                           // sRGB conversion after blending is not implemented
        EXPECT_FALSE(c[15] & 0x122u);                             // no limit to powers of two or squares
        EXPECT_EQ(c[22], 4096u); EXPECT_EQ(c[37], 8u); EXPECT_EQ(c[42], 4u);
        EXPECT_EQ(c[49], 0xfffe0300u); EXPECT_EQ(c[50], 256u); EXPECT_EQ(c[51], 0xffff0300u);
        const auto format = [&](uint32_t usage, uint32_t type, uint32_t f) { return g.d3d(10, {0, 1, F_X8R8G8B8, usage, type, f}); };
        EXPECT_EQ(format(0, RTYPE_TEXTURE, F_DXT5), D3D_OK);
        EXPECT_EQ(format(USAGE_RENDERTARGET, RTYPE_TEXTURE, F_DXT5), D3DERR_NOTAVAILABLE);
        EXPECT_EQ(format(USAGE_DEPTHSTENCIL, RTYPE_TEXTURE, F_D24S8), D3D_OK);
        EXPECT_EQ(format(0x40000, RTYPE_TEXTURE, F_A8R8G8B8), D3DERR_NOTAVAILABLE); // sRGB writes
        const auto samples = [&](uint32_t n) { return g.d3d(11, {0, 1, F_X8R8G8B8, 0, n, 0}); };
        EXPECT_EQ(samples(4), D3D_OK);
        EXPECT_EQ(samples(8), D3DERR_NOTAVAILABLE);               // the recorder's device has only four
    });
}
