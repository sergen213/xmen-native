// Locks, copies and conversions of textures, surfaces and buffers.
#include "guest_d3d.h"
#include <gtest/gtest.h>
#include <numeric>
using namespace xmn;
using namespace xmn::d3d9;
using namespace xmn::d3d9::test;

namespace {
std::vector<const Command*> commands(const Frame& f, CommandType t) {
    std::vector<const Command*> v;
    for (const Command& c : f.commands) if (c.type == t) v.push_back(&c);
    return v;
}
const Frame& last(Recorder& r, const Game& g) { g.present(); return *r.frames.back(); }
template <class T> std::vector<T> payload(const Frame& f, const Command& c) { std::vector<T> v(c.bytes / sizeof(T)); std::memcpy(v.data(), f.data.data() + c.data, v.size() * sizeof(T)); return v; }

// Fills a level row by row through its pitch.
template <class T> void fill(Com texture, uint32_t level, uint32_t rows, const std::vector<T>& v, uint32_t flags = 0) {
    Mem<LockedRect> l;
    ASSERT_EQ(texture(TextureLockRect, {level, l, 0, flags}), D3D_OK);
    const size_t n = v.size() / rows;
    for (uint32_t y = 0; y < rows; ++y) std::memcpy(ptr<std::byte>(l->bits) + size_t(y) * size_t(l->pitch), v.data() + y * n, n * sizeof(T));
    ASSERT_EQ(texture(TextureUnlockRect, {level}), D3D_OK);
}
template <class T> std::vector<T> numbers(size_t n, T first = 0) { std::vector<T> v(n); std::iota(v.begin(), v.end(), first); return v; }
} // namespace

TEST(Textures, PartialLockUploadsOnlyItsRectangle) {
    on_guest([] {
        Recorder r;
        const Game g(r);
        const Com t = g.texture(8, 8);
        fill(t, 0, 8, numbers<uint32_t>(64));
        last(r, g);
        Mem<LockedRect> l;
        Mem<Rect> area{{2, 3, 5, 5}};
        ASSERT_EQ(t(TextureLockRect, {0, l, area, 0}), D3D_OK);
        EXPECT_EQ(ref<uint32_t>(l->bits), 26u);                  // the old content is there
        EXPECT_EQ(t(TextureLockRect, {0, l, 0, 0}), D3DERR_INVALIDCALL); // only one lock at a time
        ref<uint32_t>(l->bits + uint32_t(l->pitch) + 4) = 1000;
        ASSERT_EQ(t(TextureUnlockRect, {0}), D3D_OK);
        EXPECT_EQ(t(TextureUnlockRect, {0}), D3DERR_INVALIDCALL);
        const Frame& f = last(r, g);
        const auto c = commands(f, CommandType::UpdateTexture);
        ASSERT_EQ(c.size(), 1u);
        EXPECT_EQ(c[0]->region.x, 2u); EXPECT_EQ(c[0]->region.y, 3u); EXPECT_EQ(c[0]->region.width, 3u); EXPECT_EQ(c[0]->region.height, 2u);
        EXPECT_EQ(payload<uint32_t>(f, *c[0]), (std::vector<uint32_t>{26, 27, 28, 34, 1000, 36}));
        t.release();
    });
}

TEST(Textures, ReadOnlyLocksUploadNothing) {
    on_guest([] {
        Recorder r;
        const Game g(r);
        const Com t = g.texture(8, 8);
        fill(t, 0, 8, numbers<uint32_t>(64), LOCK_READONLY);
        EXPECT_TRUE(commands(last(r, g), CommandType::UpdateTexture).empty());
        t.release();
    });
}

TEST(Textures, RowsOfOddFormatsAndPitch) {
    on_guest([] {
        Recorder r;
        const Game g(r);
        const Com t = g.texture(3, 2, 1, 0, F_R5G6B5);
        Mem<LockedRect> l;
        ASSERT_EQ(t(TextureLockRect, {0, l, 0, 0}), D3D_OK);
        EXPECT_EQ(l->pitch, 8);                                   // rows are filled up to four bytes
        const uint16_t rows[2][4] = {{0xf800, 0x07e0, 0x001f, 0xdead}, {0xffff, 0x0000, 0x8410, 0xdead}};
        std::memcpy(ptr(l->bits), rows, sizeof rows);
        t(TextureUnlockRect, {0});
        const Frame& f = last(r, g);
        const auto c = commands(f, CommandType::UpdateTexture);
        ASSERT_EQ(c.size(), 1u);
        EXPECT_EQ(c[0]->pitch, 12u);
        EXPECT_EQ(payload<uint32_t>(f, *c[0]), (std::vector<uint32_t>{0xffff0000, 0xff00ff00, 0xff0000ff, 0xffffffff, 0xff000000, 0xff848284}));
        t.release();
    });
}

TEST(Textures, CompressedSubRectangles) {
    on_guest([] {
        Recorder r;
        const Game g(r);
        const Com t = g.texture(16, 16, 0, 0, F_DXT1);
        EXPECT_EQ(t(TextureGetLevelCount), 5u);
        fill(t, 0, 4, numbers<uint64_t>(16));
        fill(t, 3, 1, std::vector<uint64_t>{77});                 // 2x2 texels are still one block
        const Frame& a = last(r, g);
        const auto all = commands(a, CommandType::UpdateTexture);
        ASSERT_EQ(all.size(), 2u);
        EXPECT_EQ(all[0]->pitch, 32u);
        EXPECT_EQ(all[1]->region.width, 2u); EXPECT_EQ(all[1]->region.height, 2u); EXPECT_EQ(all[1]->bytes, 8u);
        Mem<LockedRect> l;
        Mem<Rect> area{{4, 8, 12, 12}};
        ASSERT_EQ(t(TextureLockRect, {0, l, area, 0}), D3D_OK);
        EXPECT_EQ(ref<uint64_t>(l->bits), 9u);                    // block row 2, column 1
        t(TextureUnlockRect, {0});
        const Frame& f = last(r, g);
        const auto c = commands(f, CommandType::UpdateTexture);
        ASSERT_EQ(c.size(), 1u);
        EXPECT_EQ(c[0]->region.x, 4u); EXPECT_EQ(c[0]->region.y, 8u); EXPECT_EQ(c[0]->region.width, 8u); EXPECT_EQ(c[0]->region.height, 4u);
        EXPECT_EQ(payload<uint64_t>(f, *c[0]), (std::vector<uint64_t>{9, 10}));
        t.release();
    });
}

TEST(Textures, UpdateSurfaceMovesARectangle) {
    on_guest([] {
        Recorder r;
        const Game g(r);
        for (const bool compressed : {false, true}) {
            const uint32_t unit = compressed ? 4 : 1, format = compressed ? F_DXT5 : F_A8R8G8B8;
            const Com from = g.make(CreateOffscreenPlainSurface, {8 * unit, 8 * unit, format, POOL_SYSTEMMEM});
            const Com to = g.texture(8 * unit, 8 * unit, 1, 0, format, POOL_DEFAULT), level = g.surface_of(to);
            Mem<LockedRect> l;
            ASSERT_EQ(from(SurfaceLockRect, {l, 0, 0}), D3D_OK);
            const uint32_t bytes = compressed ? 16 : 4;
            for (uint32_t y = 0; y < 8; ++y) for (uint32_t x = 0; x < 8; ++x) ref<uint32_t>(l->bits + y * uint32_t(l->pitch) + x * bytes) = y * 8 + x;
            from(SurfaceUnlockRect);
            Mem<Rect> area{{int(unit), int(2 * unit), int(3 * unit), int(4 * unit)}};
            Mem<Point> at{{int(5 * unit), int(6 * unit)}};
            EXPECT_EQ(g(UpdateSurface, {from, area, level, at}), D3D_OK);
            const Frame& f = last(r, g);
            const auto c = commands(f, CommandType::UpdateTexture);
            ASSERT_EQ(c.size(), 1u);
            EXPECT_EQ(c[0]->region.x, 5 * unit); EXPECT_EQ(c[0]->region.y, 6 * unit); EXPECT_EQ(c[0]->region.width, 2 * unit); EXPECT_EQ(c[0]->region.height, 2 * unit);
            const auto v = payload<uint32_t>(f, *c[0]);
            std::vector<uint32_t> first;
            for (size_t n = 0; n < v.size(); n += bytes / 4) first.push_back(v[n]);
            EXPECT_EQ(first, (std::vector<uint32_t>{17, 18, 25, 26}));
            // Wrong uses: outside of the source, and a source that is not in system memory.
            *area = {0, 0, int(9 * unit), int(unit)};
            EXPECT_EQ(g(UpdateSurface, {from, area, level, 0}), D3DERR_INVALIDCALL);
            EXPECT_EQ(g(UpdateSurface, {level, 0, level, 0}), D3DERR_INVALIDCALL);
            level.release(); to.release(); from.release();
        }
    });
}

TEST(Textures, UpdateTextureSkipsLargerLevels) {
    on_guest([] {
        Recorder r;
        const Game g(r);
        const Com from = g.texture(1, 8, 0, 0, F_A8R8G8B8, POOL_SYSTEMMEM), to = g.texture(1, 4, 0, 0, F_A8R8G8B8, POOL_DEFAULT);
        fill(from, 0, 8, numbers<uint32_t>(8, 100));
        fill(from, 1, 4, numbers<uint32_t>(4, 200));
        fill(from, 2, 2, numbers<uint32_t>(2, 300));
        EXPECT_EQ(g(UpdateTexture, {from, to}), D3D_OK);
        EXPECT_EQ(g(UpdateTexture, {to, from}), D3DERR_INVALIDCALL);
        const Frame& f = last(r, g);
        const auto c = commands(f, CommandType::UpdateTexture);
        ASSERT_EQ(c.size(), 2u);
        EXPECT_EQ(c[0]->region.level, 0u); EXPECT_EQ(payload<uint32_t>(f, *c[0]), numbers<uint32_t>(4, 200));
        EXPECT_EQ(c[1]->region.level, 1u); EXPECT_EQ(payload<uint32_t>(f, *c[1]), numbers<uint32_t>(2, 300));
        from.release(); to.release();
    });
}

TEST(Textures, ReadingBackARenderTarget) {
    on_guest([] {
        Recorder r;
        r.read = [](const Command& c) {
            std::vector<uint32_t> v(size_t(c.region.width) * c.region.height);
            std::iota(v.begin(), v.end(), 0xff000000);
            const auto b = std::as_bytes(std::span(v));
            return std::vector<std::byte>(b.begin(), b.end());
        };
        const Game g(r, 6, 4);
        Mem<addr> back;
        g(GetBackBuffer, {0, 0, 0, back});
        const Com to = g.make(CreateOffscreenPlainSurface, {6, 4, F_X8R8G8B8, POOL_SYSTEMMEM});
        g(Clear, {0, 0, 1, 0, 0, 0});
        const size_t before = r.frames.size();
        EXPECT_EQ(g(GetRenderTargetData, {*back, to}), D3D_OK);
        ASSERT_EQ(r.frames.size(), before + 1);                   // a partial list, so that the renderer can answer
        EXPECT_FALSE(r.frames.back()->presents);
        const auto& list = r.frames.back()->commands;
        ASSERT_GE(list.size(), 2u);
        EXPECT_EQ(list[list.size() - 2].type, CommandType::Clear);
        EXPECT_EQ(list.back().type, CommandType::ReadTexture);
        Mem<LockedRect> l;
        ASSERT_EQ(to(SurfaceLockRect, {l, 0, LOCK_READONLY}), D3D_OK);
        EXPECT_EQ(ref<uint32_t>(l->bits + 2 * uint32_t(l->pitch) + 4), 0xff00000du);
        to(SurfaceUnlockRect);
        to.release();
        Com{*back}.release();
    });
}

TEST(Textures, LockAfterAnOperationOfTheGpuReadsItBack) {
    on_guest([] {
        Recorder r;
        int reads = 0;
        r.read = [&](const Command& c) { ++reads; return std::vector<std::byte>(size_t(c.region.width) * c.region.height * 4, std::byte{9}); };
        const Game g(r);
        const Com s = g.make(CreateOffscreenPlainSurface, {4, 4, F_A8R8G8B8, POOL_DEFAULT});
        Mem<LockedRect> l;
        const auto value = [&] { EXPECT_EQ(s(SurfaceLockRect, {l, 0, 0}), D3D_OK); const uint32_t v = ref<uint32_t>(l->bits); s(SurfaceUnlockRect); return v; };
        EXPECT_EQ(value(), 0u);
        EXPECT_EQ(reads, 0);
        EXPECT_EQ(g(ColorFill, {s, 0, 0x11223344}), D3D_OK);
        EXPECT_EQ(value(), 0x09090909u);
        EXPECT_EQ(value(), 0x09090909u);
        EXPECT_EQ(reads, 1);
        s.release();
    });
}

TEST(Textures, StretchRectChecksItsRectangles) {
    on_guest([] {
        Recorder r;
        const Game g(r);
        const Com a = g.make(CreateRenderTarget, {8, 8, F_A8R8G8B8, 0, 0, 0}), b = g.make(CreateRenderTarget, {4, 4, F_A8R8G8B8, 0, 0, 0});
        Mem<Rect> from{{2, 2, 6, 6}}, outside{{2, 2, 9, 6}}, empty{{2, 2, 2, 6}};
        EXPECT_EQ(g(StretchRect, {a, from, b, 0, 2}), D3D_OK);
        EXPECT_EQ(g(StretchRect, {a, outside, b, 0, 0}), D3DERR_INVALIDCALL);
        EXPECT_EQ(g(StretchRect, {a, empty, b, 0, 0}), D3DERR_INVALIDCALL);
        const Frame& f = last(r, g);
        const auto c = commands(f, CommandType::StretchRect);
        ASSERT_EQ(c.size(), 1u);
        EXPECT_EQ(c[0]->flags, 1u);
        EXPECT_EQ(c[0]->source_region.x, 2u); EXPECT_EQ(c[0]->source_region.width, 4u); EXPECT_EQ(c[0]->region.width, 4u);
        a.release(); b.release();
    });
}

TEST(Textures, GeneratedLevelsFollowTheirSource) {
    on_guest([] {
        Recorder r;
        const Game g(r);
        const Com t = g.texture(8, 8, 0, USAGE_RENDERTARGET | USAGE_AUTOGENMIPMAP, F_A8R8G8B8, POOL_DEFAULT), s = g.surface_of(t);
        EXPECT_EQ(t(TextureGetLevelCount), 1u);
        Mem<addr> back;
        g(GetRenderTarget, {0, back});
        g(SetRenderTarget, {0, s});
        g(Clear, {0, 0, 1, 0, 0, 0});
        g(SetRenderTarget, {0, *back});
        const Frame& f = last(r, g);
        const auto made = commands(f, CommandType::CreateTexture), mips = commands(f, CommandType::GenerateMips);
        EXPECT_EQ(made.back()->texture->desc.levels, 4u);
        ASSERT_EQ(mips.size(), 1u);
        EXPECT_GT(mips[0], commands(f, CommandType::Clear)[0]);   // after the last write
        s.release(); t.release(); Com{*back}.release();
    });
}

TEST(Buffers, UnlockSendsTheLockedRange) {
    on_guest([] {
        Recorder r;
        const Game g(r);
        const Com b = g.vertices(64);
        write(b, 0, numbers<uint32_t>(16));
        write(b, 8, std::vector<uint32_t>{50, 51}, LOCK_DISCARD); // the flag has no meaning for this buffer; the rest must stay
        const Frame& f = last(r, g);
        const auto c = commands(f, CommandType::UpdateBuffer);
        ASSERT_EQ(c.size(), 2u);
        EXPECT_EQ(c[0]->flags, 1u);
        EXPECT_EQ(c[1]->flags, 0u);
        EXPECT_EQ(c[1]->region.x, 8u); EXPECT_EQ(c[1]->bytes, 8u);
        EXPECT_EQ(payload<uint32_t>(f, *c[1]), (std::vector<uint32_t>{50, 51}));
        Mem<addr> at;
        ASSERT_EQ(b(BufferLock, {0, 0, at, LOCK_READONLY}), D3D_OK);
        EXPECT_EQ(ref<uint32_t>(*at + 4), 1u);
        b(BufferUnlock);
        EXPECT_TRUE(commands(last(r, g), CommandType::UpdateBuffer).empty());
        EXPECT_EQ(b(BufferUnlock), D3DERR_INVALIDCALL);
        EXPECT_EQ(b(BufferLock, {65, 0, at, 0}), D3DERR_INVALIDCALL);
        b.release();
    });
}

// The game declares almost every buffer dynamic, also those it never changes. They must not be copied for every picture.
TEST(Buffers, DynamicBuffersThatStayTheSameMoveToTheGpu) {
    on_guest([] {
        Recorder r;
        const Game g(r);
        const Com b = g.vertices(24 * 12, USAGE_DYNAMIC | USAGE_WRITEONLY, POOL_DEFAULT), i = g.indices(6, USAGE_DYNAMIC | USAGE_WRITEONLY, POOL_DEFAULT);
        std::vector<float> v(72);
        std::iota(v.begin(), v.end(), 0.f);
        write(b, 0, v);
        write(i, 0, std::vector<uint16_t>{2, 3, 4});
        g(SetFVF, {2});
        g(SetStreamSource, {0, b, 24, 12});
        g(SetIndices, {i});
        const auto picture = [&]() -> const Frame& { r.clear(); EXPECT_EQ(g(DrawIndexedPrimitive, {TriangleList, 5, 2, 3, 0, 1}), D3D_OK); return last(r, g); };
        const auto copied = [](const Frame& f) { return !f.draws.at(0).streams[0].buffer && !f.draws.at(0).indices.buffer; };
        int pictures = 0;
        while (copied(picture()) && pictures < 20) ++pictures;
        EXPECT_GE(pictures, 2); EXPECT_LT(pictures, 10);
        {
            const Frame& f = *r.frames.back();
            const Draw& d = f.draws[0];
            const auto u = commands(f, CommandType::UpdateBuffer);
            ASSERT_EQ(u.size(), 2u);
            EXPECT_EQ(u[0]->buffer, d.streams[0].buffer); EXPECT_EQ(payload<float>(f, *u[0]), v);
            EXPECT_EQ(u[1]->buffer, d.indices.buffer);
            EXPECT_EQ(d.streams[0].offset, 24u); EXPECT_EQ(d.base_vertex, 5); EXPECT_EQ(d.min_vertex, 2u);
        }
        EXPECT_TRUE(commands(picture(), CommandType::UpdateBuffer).empty());
        write(b, 0, std::vector<float>{-1}, 0);                    // a write brings the copies back at once
        const Frame& f = picture();
        EXPECT_TRUE(commands(f, CommandType::UpdateBuffer).empty());
        EXPECT_EQ(f.draws[0].streams[0].buffer, nullptr);
        EXPECT_NE(f.draws[0].indices.buffer, nullptr);
        float x;
        std::memcpy(&x, f.data.data() + f.draws[0].streams[0].offset + (2 + f.draws[0].base_vertex) * 12, 4);
        EXPECT_EQ(x, v[(2 + 5 + 2) * 3]);
        int again = 0;
        while (!picture().draws[0].streams[0].buffer && again < 50) ++again;
        EXPECT_GT(again, pictures);                                // and it takes longer than the first time
        EXPECT_EQ(payload<float>(*r.frames.back(), *commands(*r.frames.back(), CommandType::UpdateBuffer).at(0))[0], -1.f);
        b.release(); i.release();
    });
}

TEST(Queries, AnswersBelongToTheLastIssue) {
    on_guest([] {
        Recorder r;
        r.answer_queries = false;
        const Game g(r);
        const Com q = g.make(CreateQuery, {9});
        Mem<uint32_t> value;
        q(QueryIssue, {2}); q(QueryIssue, {1});
        g.present();
        QueryResource* first = commands(*r.frames.back(), CommandType::QueryEnd)[0]->query;
        EXPECT_EQ(q(QueryGetData, {value, 4, 0}), S_FALSE);
        q(QueryIssue, {2}); q(QueryIssue, {1});                    // again, before the first answer
        first->samples = 1; first->ready = true;                   // which comes now
        EXPECT_EQ(q(QueryGetData, {value, 4, 0}), S_FALSE);
        const size_t before = r.frames.size();
        EXPECT_EQ(q(QueryGetData, {value, 4, 1}), S_FALSE);        // FLUSH hands over what the renderer needs
        ASSERT_EQ(r.frames.size(), before + 1);
        EXPECT_EQ(q(QueryGetData, {value, 4, 1}), S_FALSE);
        EXPECT_EQ(r.frames.size(), before + 1);                    // but only once
        QueryResource* second = commands(*r.frames.back(), CommandType::QueryEnd)[0]->query;
        EXPECT_NE(second, first);
        second->samples = 7; second->ready = true;
        EXPECT_EQ(q(QueryGetData, {value, 4, 0}), D3D_OK);
        EXPECT_EQ(*value, 7u);
        q.release();
    });
}
