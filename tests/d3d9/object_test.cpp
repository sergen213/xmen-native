// Life times: what the game may release while the device or a picture still uses it.
#include "guest_d3d.h"
#include <atomic>
#include <gtest/gtest.h>
using namespace xmn::d3d9;
using namespace xmn::d3d9::test;

namespace {
size_t count(const Recorder& r, CommandType t) {
    size_t n = 0;
    for (const auto& f : r.frames) for (const Command& c : f->commands) n += c.type == t;
    return n;
}
uint32_t alive() { const Counters c = counters(); return c.textures + c.buffers; }
} // namespace

TEST(Objects, SurfaceSharesTheCountOfItsTexture) {
    on_guest([] {
        Recorder r;
        const Game g(r);
        const uint32_t before = alive();
        const Com t = g.texture(8, 8, 2);
        const Com s = g.surface_of(t);
        EXPECT_EQ(g.surface_of(t).o, s.o);                      // the same object every time
        EXPECT_EQ(s.release(), 2u);
        EXPECT_EQ(t.release(), 1u);
        EXPECT_EQ(alive(), before + 1);                         // the surface alone keeps the texture
        Mem<SurfaceDesc> d;
        EXPECT_EQ(s(SurfaceGetDesc, {d}), D3D_OK);
        EXPECT_EQ(d->width, 8u);
        EXPECT_EQ(s.release(), 0u);
        EXPECT_EQ(alive(), before);
        g.present();
        EXPECT_EQ(count(r, CommandType::DestroyTexture), 1u);
    });
}

TEST(Objects, DeviceKeepsWhatIsBound) {
    on_guest([] {
        Recorder r;
        const Game g(r);
        const uint32_t before = alive();
        const Com t = g.texture(8, 8), v = g.vertices(64), i = g.indices(64);
        g(SetTexture, {0, t});
        g(SetStreamSource, {0, v, 0, 16});
        g(SetIndices, {i});
        EXPECT_EQ(t.release(), 0u);
        EXPECT_EQ(v.release(), 0u);
        EXPECT_EQ(i.release(), 0u);
        EXPECT_EQ(alive(), before + 3);
        Mem<addr> out;
        EXPECT_EQ(g(GetTexture, {0, out}), D3D_OK);             // a new reference to an object that had none
        EXPECT_EQ(*out, t.o);
        EXPECT_EQ(t.release(), 0u);
        g(SetTexture, {0, 0});
        g(SetStreamSource, {0, 0, 0, 0});
        g(SetIndices, {0});
        EXPECT_EQ(alive(), before);
    });
}

TEST(Objects, RenderTargetOfAReleasedTexture) {
    on_guest([] {
        Recorder r;
        const Game g(r);
        const uint32_t before = alive();
        const Com t = g.texture(16, 16, 1, USAGE_RENDERTARGET, F_A8R8G8B8, POOL_DEFAULT), s = g.surface_of(t);
        Mem<addr> back;
        g(GetRenderTarget, {0, back});
        EXPECT_EQ(g(SetRenderTarget, {0, s}), D3D_OK);
        s.release();
        EXPECT_EQ(t.release(), 0u);
        EXPECT_EQ(alive(), before + 1);
        EXPECT_EQ(g(Clear, {0, 0, 1, 0, 0, 0}), D3D_OK);
        EXPECT_EQ(g(SetRenderTarget, {0, *back}), D3D_OK);
        EXPECT_EQ(alive(), before);
        EXPECT_EQ(Com{*back}.release(), 0u);                    // the device still has it
        g.present();
        // The clear comes before the end of its target.
        const Frame& f = *r.frames.back();
        size_t clear = 0, destroy = 0;
        for (size_t n = 0; n < f.commands.size(); ++n) { if (f.commands[n].type == CommandType::Clear) clear = n; if (f.commands[n].type == CommandType::DestroyTexture) destroy = n; }
        EXPECT_LT(clear, destroy);
        EXPECT_EQ(f.targets[f.commands[clear].index].color[0], f.commands[destroy].texture);
    });
}

TEST(Objects, StateBlockKeepsItsObjects) {
    on_guest([] {
        Recorder r;
        const Game g(r);
        const uint32_t before = alive();
        const Com t = g.texture(4, 4);
        g(SetTexture, {1, t});
        const Com block = g.make(CreateStateBlock, {1});
        g(SetTexture, {1, 0});
        EXPECT_EQ(t.release(), 0u);
        EXPECT_EQ(alive(), before + 1);
        EXPECT_EQ(block(BlockApply), D3D_OK);
        EXPECT_EQ(block.release(), 0u);
        EXPECT_EQ(alive(), before + 1);
        g(SetTexture, {1, 0});
        EXPECT_EQ(alive(), before);
    });
}

TEST(Objects, ResourcesMayOutliveTheDevice) {
    on_guest([] {
        Recorder r;
        Com t, s;
        {
            const Game g(r);
            t = g.texture(8, 8);
            s = g.make(CreateOffscreenPlainSurface, {8, 8, F_A8R8G8B8, POOL_SYSTEMMEM});
        }
        EXPECT_EQ(s.release(), 0u);
        EXPECT_EQ(t.release(), 0u);
        const Game again(r);                                     // and a second device works
        EXPECT_EQ(again(Clear, {0, 0, 3, 0, bits(1), 0}), D3D_OK);
        again.present();
        EXPECT_EQ(r.width, 64u);
    });
}

TEST(Objects, QueryInterface) {
    on_guest([] {
        Recorder r;
        const Game g(r);
        const Com t = g.texture(4, 4);
        Mem<uint32_t> texture{0x85c31227, 0x48123de5, 0x0f3a1dbd, 0xb0a32c0f}, cube{0xfff32f81, 0, 0, 0};
        Mem<addr> out;
        EXPECT_EQ(t(QueryInterface, {texture, out}), D3D_OK);
        EXPECT_EQ(*out, t.o);
        EXPECT_EQ(t(QueryInterface, {cube, out}), E_NOINTERFACE);
        EXPECT_EQ(*out, 0u);
        EXPECT_EQ(t.release(), 1u);
        EXPECT_EQ(t.release(), 0u);
    });
}

// The game creates its device for several threads and loads textures on a second one.
TEST(Objects, TwoThreads) {
    on_guest([] {
        Recorder r;
        const Game g(r);
        const uint32_t before = alive();
        g.present();
        r.clear();
        size_t made = 0, gone = 0;
        const auto take = [&] { g.present(); made += count(r, CommandType::CreateTexture); gone += count(r, CommandType::DestroyTexture); r.clear(); };
        std::atomic<bool> stop = false;
        const uint32_t loader = start_guest([&] {
            Mem<LockedRect> l;
            for (int n = 0; n < 400; ++n) {
                const Com t = g.texture(16, 16, 0);
                ASSERT_EQ(t(TextureLockRect, {0, l, 0, 0}), D3D_OK);
                std::memset(ptr(l->bits), n, 16 * 16 * 4);
                ASSERT_EQ(t(TextureUnlockRect, {0}), D3D_OK);
                g(SetTexture, {uint32_t(n % 4), t});
                ASSERT_EQ(t.release(), 0u);
            }
            stop = true;
        });
        while (!stop) { g(SetTexture, {0, 0}); g(Clear, {0, 0, 1, 0, 0, 0}); take(); }
        join_guest(loader);
        for (uint32_t n = 0; n < 4; ++n) g(SetTexture, {n, 0});
        take();
        EXPECT_EQ(alive(), before);
        EXPECT_EQ(made, 400u);
        EXPECT_EQ(gone, 400u);
    });
}
