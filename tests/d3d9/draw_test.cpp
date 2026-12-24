// Draw calls: which vertices, indices, constants and fixed state arrive in the recorded picture.
#include "guest_d3d.h"
#include <gtest/gtest.h>
using namespace xmn;
using namespace xmn::d3d9;
using namespace xmn::d3d9::test;

namespace {
struct Vertex { float x, y, z; uint32_t color; bool operator==(const Vertex&) const = default; };
constexpr uint32_t kFvf = 0x42;                                    // XYZ | DIFFUSE
std::vector<Vertex> row(uint32_t n, float first = 0) { std::vector<Vertex> v; for (uint32_t i = 0; i < n; ++i) v.push_back({first + float(i), 0, 0, i}); return v; }
std::vector<float> xs(const std::vector<Vertex>& v) { std::vector<float> r; for (const Vertex& e : v) r.push_back(e.x); return r; }
const Frame& last(Recorder& r, const Game& g) { g.present(); return *r.frames.back(); }
constexpr uint32_t kDynamic = USAGE_DYNAMIC | USAGE_WRITEONLY;

// vs_1_1: position + c4 and the colour; ps_1_1: the colour.
const std::vector<uint32_t> kVs{0xfffe0101, 0x0000001f, 0x80000000, 0x900f0000, 0x0000001f, 0x8000000a, 0x900f0001, 0x00000002, 0xc00f0000, 0x90e40000, 0xa0e40004, 0x00000001, 0xd00f0000, 0x90e40001, 0x0000ffff};
const std::vector<uint32_t> kPs{0xffff0101, 0x00000001, 0x800f0000, 0x90e40000, 0x0000ffff};
} // namespace

// The game writes piece after piece into one dynamic buffer, often with flags 0, and draws each piece at once.
TEST(Draws, DynamicBufferPieceByPiece) {
    on_guest([] {
        Recorder r;
        const Game g(r);
        const Com b = g.vertices(64 * sizeof(Vertex), kDynamic, POOL_DEFAULT);
        g(SetFVF, {kFvf});
        g(SetStreamSource, {0, b, 0, sizeof(Vertex)});
        for (uint32_t n = 0; n < 4; ++n) {
            write(b, n * 3 * sizeof(Vertex), row(3, float(100 * n)), n == 0 ? uint32_t{LOCK_DISCARD} : n == 1 ? 0u : uint32_t{LOCK_NOOVERWRITE});
            EXPECT_EQ(g(DrawPrimitive, {TriangleList, n * 3, 1}), D3D_OK);
        }
        write(b, 0, row(3, 1000), LOCK_DISCARD);
        g(DrawPrimitive, {TriangleList, 0, 1});
        g(DrawPrimitive, {TriangleList, 3, 1});                    // still the older piece
        const Frame& f = last(r, g);
        ASSERT_EQ(f.draws.size(), 6u);
        for (uint32_t n = 0; n < 4; ++n) EXPECT_EQ(xs(fetched<Vertex>(f, f.draws[n])), xs(row(3, float(100 * n)))) << n;
        EXPECT_EQ(xs(fetched<Vertex>(f, f.draws[4])), xs(row(3, 1000)));
        EXPECT_EQ(xs(fetched<Vertex>(f, f.draws[5])), xs(row(3, 100)));
        b.release();
    });
}

TEST(Draws, UnchangedDynamicDataIsCopiedOnce) {
    on_guest([] {
        Recorder r;
        const Game g(r);
        const Com b = g.vertices(64 * sizeof(Vertex), kDynamic, POOL_DEFAULT);
        write(b, 0, row(64));
        g(SetFVF, {kFvf});
        g(SetStreamSource, {0, b, 0, sizeof(Vertex)});
        g(DrawPrimitive, {TriangleList, 0, 20});
        g(DrawPrimitive, {TriangleList, 6, 2});
        const Frame& f = last(r, g);
        EXPECT_EQ(f.draws[1].streams[0].offset, f.draws[0].streams[0].offset + 6 * sizeof(Vertex));
        EXPECT_EQ(xs(fetched<Vertex>(f, f.draws[1])), xs(row(6, 6)));
        b.release();
    });
}

// A partial list can come back as the same Frame object with the same number.
TEST(Draws, DynamicDataAfterAPartialList) {
    on_guest([] {
        Recorder r;
        r.reuse = true;
        const Game g(r);
        const Com b = g.vertices(64 * sizeof(Vertex), kDynamic, POOL_DEFAULT), q = g.make(CreateQuery, {9});
        write(b, 0, row(6));
        g(SetFVF, {kFvf});
        g(SetStreamSource, {0, b, 0, sizeof(Vertex)});
        g(DrawPrimitive, {TriangleList, 0, 2});
        r.answer_queries = false;
        q(QueryIssue, {1});
        Mem<uint32_t> v;
        q(QueryGetData, {v, 4, 1});                                // submits
        r.reuse = false;
        g(DrawPrimitive, {TriangleList, 0, 2});
        const Frame& f = last(r, g);
        ASSERT_EQ(f.draws.size(), 1u);
        EXPECT_EQ(xs(fetched<Vertex>(f, f.draws[0])), xs(row(6)));
        q.release(); b.release();
    });
}

TEST(Draws, DrawingWhileTheBufferIsLocked) {
    on_guest([] {
        Recorder r;
        const Game g(r);
        const Com b = g.vertices(3 * sizeof(Vertex), kDynamic, POOL_DEFAULT);
        g(SetFVF, {kFvf});
        g(SetStreamSource, {0, b, 0, sizeof(Vertex)});
        Mem<addr> at;
        b(BufferLock, {0, 0, at, LOCK_NOOVERWRITE});
        ref<float>(*at) = 1;
        g(DrawPrimitive, {TriangleList, 0, 1});
        ref<float>(*at) = 2;
        g(DrawPrimitive, {TriangleList, 0, 1});
        b(BufferUnlock);
        const Frame& f = last(r, g);
        EXPECT_EQ(fetched<Vertex>(f, f.draws[0])[0].x, 1.f);
        EXPECT_EQ(fetched<Vertex>(f, f.draws[1])[0].x, 2.f);
        b.release();
    });
}

TEST(Draws, IndexedWithBaseAndMinimum) {
    on_guest([] {
        Recorder r;
        const Game g(r);
        const std::vector<uint16_t> order{5, 6, 7, 7, 6, 8};
        const Com ib = g.indices(64), dynamic_ib = g.indices(64, kDynamic, POOL_DEFAULT);
        write(ib, 4, order);
        write(dynamic_ib, 4, order);
        g(SetFVF, {kFvf});
        for (const bool dynamic : {false, true}) {
            const Com b = g.vertices(64 * sizeof(Vertex), dynamic ? kDynamic : uint32_t{USAGE_WRITEONLY}, dynamic ? uint32_t(POOL_DEFAULT) : uint32_t(POOL_MANAGED));
            write(b, 0, row(64));
            g(SetStreamSource, {0, b, 2 * sizeof(Vertex), sizeof(Vertex)});
            for (const Com i : {ib, dynamic_ib}) {
                g(SetIndices, {i});
                EXPECT_EQ(g(DrawIndexedPrimitive, {TriangleList, 10, 5, 4, 2, 2}), D3D_OK);
            }
            const Frame& f = last(r, g);
            ASSERT_EQ(f.draws.size(), 2u);
            const Draw &a = f.draws[0], &c = f.draws[1];
            EXPECT_EQ(a.min_vertex, 5u); EXPECT_EQ(a.vertex_count, 4u);
            if (dynamic) EXPECT_EQ(xs(fetched<Vertex>(f, c)), (std::vector<float>{17, 18, 19, 19, 18, 20})); // offset 2, base 10
            else {
                EXPECT_EQ(a.first, 2u); EXPECT_EQ(a.base_vertex, 10); EXPECT_EQ(a.streams[0].offset, 2 * sizeof(Vertex));
                EXPECT_NE(a.streams[0].buffer, nullptr); EXPECT_NE(a.indices.buffer, nullptr);
                EXPECT_EQ(c.first, 0u); EXPECT_EQ(c.indices.buffer, nullptr); EXPECT_EQ(c.base_vertex, 10);
            }
            b.release();
        }
        ib.release(); dynamic_ib.release();
    });
}

// A negative base vertex is allowed as long as base + index is not negative.
TEST(Draws, NegativeBaseVertex) {
    on_guest([] {
        Recorder r;
        const Game g(r);
        const Com b = g.vertices(16 * sizeof(Vertex), kDynamic, POOL_DEFAULT), i = g.indices(16, kDynamic, POOL_DEFAULT);
        write(b, 0, row(16));
        write(i, 0, std::vector<uint16_t>{10, 11, 12});
        g(SetFVF, {kFvf});
        g(SetStreamSource, {0, b, 0, sizeof(Vertex)});
        g(SetIndices, {i});
        g(DrawIndexedPrimitive, {TriangleList, uint32_t(-8), 10, 3, 0, 1});
        const Frame& f = last(r, g);
        EXPECT_EQ(xs(fetched<Vertex>(f, f.draws[0])), (std::vector<float>{2, 3, 4}));
        b.release(); i.release();
    });
}

// One stream moves with the data of the picture, so the static one beside it has to move as well.
TEST(Draws, StaticAndDynamicStreamsTogether) {
    on_guest([] {
        Recorder r;
        const Game g(r);
        const Com positions = g.vertices(32 * 12, kDynamic, POOL_DEFAULT), colors = g.vertices(32 * 4);
        write(positions, 0, std::vector<float>(96, 1.f));
        write(colors, 0, std::vector<uint32_t>(32, 2));
        const Com d = g.make(CreateVertexDeclaration, {Mem<VertexElement>{{0, 0, 2, 0, 0, 0}, {1, 0, 4, 0, 10, 0}, {0xff, 0, 17, 0, 0, 0}}});
        g(SetVertexDeclaration, {d});
        g(SetStreamSource, {0, positions, 0, 12});
        g(SetStreamSource, {1, colors, 8, 4});
        g(DrawPrimitive, {TriangleList, 7, 1});
        const Frame& f = last(r, g);
        const Draw& x = f.draws.at(0);
        EXPECT_EQ(x.stream_count, 2u); EXPECT_EQ(x.first, 0u);
        EXPECT_EQ(x.streams[0].buffer, nullptr);
        EXPECT_NE(x.streams[1].buffer, nullptr);
        EXPECT_EQ(x.streams[1].offset, 8u + 7 * 4);
        d.release(); positions.release(); colors.release();
    });
}

TEST(Draws, Fans) {
    on_guest([] {
        Recorder r;
        const Game g(r);
        const Com b = g.vertices(32 * sizeof(Vertex), kDynamic, POOL_DEFAULT), i = g.indices(32);
        write(b, 0, row(32));
        write(i, 0, std::vector<uint16_t>{0, 4, 3, 2, 1});
        g(SetFVF, {kFvf});
        g(SetStreamSource, {0, b, 0, sizeof(Vertex)});
        g(SetIndices, {i});
        g(DrawPrimitive, {TriangleFan, 5, 3});
        g(DrawIndexedPrimitive, {TriangleFan, 20, 1, 4, 1, 2});
        const Mem<Vertex> v(row(4, 50));
        g(DrawPrimitiveUP, {TriangleFan, 2, v, sizeof(Vertex)});
        const Frame& f = last(r, g);
        ASSERT_EQ(f.draws.size(), 3u);
        EXPECT_EQ(xs(fetched<Vertex>(f, f.draws[0])), (std::vector<float>{5, 6, 7, 5, 7, 8, 5, 8, 9}));
        EXPECT_EQ(xs(fetched<Vertex>(f, f.draws[1])), (std::vector<float>{24, 23, 22, 24, 22, 21}));
        EXPECT_EQ(xs(fetched<Vertex>(f, f.draws[2])), (std::vector<float>{50, 51, 52, 50, 52, 53}));
        EXPECT_EQ(f.draws[0].pipeline->desc.topology, gpu::Topology::Triangles);
        b.release(); i.release();
    });
}

TEST(Draws, UserPointers) {
    on_guest([] {
        Recorder r;
        const Game g(r);
        const Com b = g.vertices(64 * sizeof(Vertex));
        g(SetFVF, {kFvf});
        g(SetStreamSource, {0, b, 0, sizeof(Vertex)});
        const Mem<Vertex> v(row(8));
        const Mem<uint16_t> i{3, 4, 5};
        EXPECT_EQ(g(DrawPrimitiveUP, {TriangleStrip, 2, v, sizeof(Vertex)}), D3D_OK);
        EXPECT_EQ(g(DrawIndexedPrimitiveUP, {TriangleList, 3, 3, 1, i, F_INDEX16, v, sizeof(Vertex)}), D3D_OK);
        Mem<addr> out;
        Mem<uint32_t> offset, stride;
        g(GetStreamSource, {0, out, offset, stride});              // both calls unset stream 0
        EXPECT_EQ(*out, 0u); EXPECT_EQ(*stride, 0u);
        g(SetStreamSource, {0, b, 0, sizeof(Vertex)});
        EXPECT_EQ(g(DrawPrimitive, {TriangleList, 3, 1}), D3D_OK);
        const Frame& f = last(r, g);
        ASSERT_EQ(f.draws.size(), 3u);
        EXPECT_EQ(xs(fetched<Vertex>(f, f.draws[0])), (std::vector<float>{0, 1, 2, 3}));
        EXPECT_EQ(xs(fetched<Vertex>(f, f.draws[1])), (std::vector<float>{3, 4, 5}));
        EXPECT_NE(f.draws[2].streams[0].buffer, nullptr);
        EXPECT_EQ(f.draws[2].first, 3u);
        b.release();
    });
}

// The declaration names a stream without a buffer, or a second stream in a draw whose vertices come with the call.
TEST(Draws, MissingStreamsReadTheDefault) {
    on_guest([] {
        Recorder r;
        const Game g(r);
        const Com b = g.vertices(32 * 12), c = g.vertices(32 * 4);
        const Com d = g.make(CreateVertexDeclaration, {Mem<VertexElement>{{0, 0, 2, 0, 0, 0}, {1, 0, 4, 0, 10, 0}, {0xff, 0, 17, 0, 0, 0}}});
        g(SetVertexDeclaration, {d});
        g(SetStreamSource, {0, b, 0, 12});
        g(SetStreamSource, {1, c, 0, 4});
        g(DrawPrimitive, {TriangleList, 0, 1});
        g(SetStreamSource, {1, 0, 0, 0});
        EXPECT_EQ(g(DrawPrimitive, {TriangleList, 0, 1}), D3D_OK);
        g(SetStreamSource, {1, c, 0, 4});
        const Mem<float> v(std::vector<float>(9, 1.f));
        EXPECT_EQ(g(DrawPrimitiveUP, {TriangleList, 1, v, 12}), D3D_OK);
        const Frame& f = last(r, g);
        ASSERT_EQ(f.draws.size(), 3u);
        const auto color_stream = [](const Draw& x) { for (const auto& a : x.pipeline->desc.attributes) if (a.location == shader::InColor0) return int(a.stream); return -1; };
        EXPECT_EQ(color_stream(f.draws[0]), 1);
        EXPECT_EQ(f.draws[1].stream_count, 1u); EXPECT_EQ(color_stream(f.draws[1]), int(kDefaultStream));
        EXPECT_EQ(f.draws[2].stream_count, 1u); EXPECT_EQ(color_stream(f.draws[2]), int(kDefaultStream));
        EXPECT_EQ(f.draws[1].streams[1].buffer, nullptr);
        d.release(); b.release(); c.release();
    });
}

TEST(Draws, CallsWithoutWork) {
    on_guest([] {
        Recorder r;
        const Game g(r);
        const Mem<Vertex> v(row(3));
        EXPECT_EQ(g(DrawPrimitiveUP, {TriangleList, 1, v, sizeof(Vertex)}), D3DERR_INVALIDCALL); // no declaration yet
        g(SetFVF, {kFvf});
        EXPECT_EQ(g(DrawPrimitiveUP, {TriangleStrip, 0, v, sizeof(Vertex)}), D3D_OK);
        EXPECT_EQ(g(DrawIndexedPrimitive, {TriangleList, 0, 0, 3, 0, 1}), D3DERR_INVALIDCALL);   // no indices
        EXPECT_TRUE(last(r, g).draws.empty());
    });
}

TEST(Draws, FvfLayouts) {
    on_guest([] {
        Recorder r;
        const Game g(r);
        struct { uint32_t fvf; std::vector<VertexElement> want; } cases[]{
            {0x112, {{0, 0, 2, 0, 0, 0}, {0, 12, 2, 0, 3, 0}, {0, 24, 1, 0, 5, 0}}},                                       // XYZ NORMAL TEX1
            {0x1c4 | 1 << 18, {{0, 0, 3, 0, 9, 0}, {0, 16, 4, 0, 10, 0}, {0, 20, 4, 0, 10, 1}, {0, 24, 1, 0, 5, 0}}},      // XYZRHW DIFFUSE SPECULAR TEX1; bits of set 1 do not count
            {0x202 | 1 << 16 | 3 << 18, {{0, 0, 2, 0, 0, 0}, {0, 12, 2, 0, 5, 0}, {0, 24, 0, 0, 5, 1}}},                   // sets of three and one component
            {0x6 | 0x40, {{0, 0, 2, 0, 0, 0}, {0, 12, 0, 0, 1, 0}, {0, 16, 4, 0, 10, 0}}},                                 // one weight
            {0x1000 | 0xc, {{0, 0, 2, 0, 0, 0}, {0, 12, 2, 0, 1, 0}, {0, 24, 5, 0, 2, 0}}},                                // XYZB4 with indices as the last one
            {0xe | 0x20, {{0, 0, 2, 0, 0, 0}, {0, 12, 3, 0, 1, 0}, {0, 28, 0, 0, 2, 0}, {0, 32, 0, 0, 4, 0}}},             // XYZB5: the fifth is the index
        };
        for (const auto& c : cases) {
            EXPECT_EQ(g(SetFVF, {c.fvf}), D3D_OK);
            Mem<uint32_t> fvf, n;
            g(GetFVF, {fvf});
            EXPECT_EQ(*fvf, c.fvf);
            Mem<addr> out;
            g(GetVertexDeclaration, {out});
            const Com d{*out};
            Mem<VertexElement> e(32);
            EXPECT_EQ(d(4, {e, n}), D3D_OK);
            ASSERT_EQ(*n, c.want.size() + 1) << std::hex << c.fvf;
            EXPECT_EQ(e[c.want.size()].stream, 0xff);
            for (size_t i = 0; i < c.want.size(); ++i) {
                EXPECT_EQ(e[i].offset, c.want[i].offset) << std::hex << c.fvf << " element " << i;
                EXPECT_EQ(e[i].type, c.want[i].type) << std::hex << c.fvf << " element " << i;
                EXPECT_EQ(e[i].usage, c.want[i].usage) << std::hex << c.fvf << " element " << i;
                EXPECT_EQ(e[i].index, c.want[i].index) << std::hex << c.fvf << " element " << i;
            }
            d.release();
        }
    });
}

TEST(Draws, ConstantsAreThoseOfTheirDraw) {
    on_guest([] {
        Recorder r;
        const Game g(r);
        const Mem<uint32_t> vs(kVs), ps(kPs);
        const Com v = g.make(CreateVertexShader, {vs}), p = g.make(CreatePixelShader, {ps});
        Mem<addr> out;
        EXPECT_EQ(g(CreatePixelShader, {vs, out}), D3DERR_INVALIDCALL);
        const Mem<Vertex> three(row(3));
        g(SetFVF, {kFvf});
        const auto draw = [&] { EXPECT_EQ(g(DrawPrimitiveUP, {TriangleList, 1, three, sizeof(Vertex)}), D3D_OK); };
        const auto constant = [&](float x) { const Mem<float> c{x, 0, 0, 0}; g(SetVertexShaderConstantF, {4, c, 1}); };
        constant(1);
        draw();                                                    // fixed function
        g(SetVertexShader, {v}); g(SetPixelShader, {p});
        draw();
        constant(2);
        draw();
        draw();
        g(SetVertexShader, {0});
        constant(3);
        draw();
        g(SetVertexShader, {v});
        draw();
        const Frame& f = last(r, g);
        ASSERT_EQ(f.draws.size(), 6u);
        const auto c4 = [&](int n) { return f.at<float>(f.draws[size_t(n)].vs_float)[16]; };
        EXPECT_EQ(f.draws[0].vs_float, kNone); EXPECT_NE(f.draws[0].fixed_vertex, kNone);
        EXPECT_EQ(f.draws[1].vs_float_bytes, 5u * 16);
        EXPECT_EQ(c4(1), 1.f); EXPECT_EQ(c4(2), 2.f); EXPECT_EQ(c4(3), 2.f);
        EXPECT_EQ(f.draws[2].vs_float, f.draws[3].vs_float);       // unchanged blocks are shared
        EXPECT_EQ(f.draws[4].vs, nullptr); EXPECT_EQ(f.draws[4].vs_float, kNone);
        EXPECT_EQ(c4(5), 3.f);
        EXPECT_EQ(f.draws[1].pipeline, f.draws[5].pipeline);
        const auto& a = f.draws[1].pipeline->desc.attributes;
        EXPECT_EQ(a[0].location, 0u); EXPECT_EQ(a[1].location, 1u); EXPECT_EQ(a[1].format, gpu::VertexFormat::Color); EXPECT_EQ(a[1].offset, 12u);
        v.release(); p.release();
    });
}

TEST(Draws, ViewportScissorAndDepthState) {
    on_guest([] {
        Recorder r;
        const Game g(r);
        const Mem<Vertex> v(row(3));
        g(SetFVF, {kFvf});
        const Mem<Viewport> vp{{8, 4, 40, 30, 0.25f, 0.75f}};
        const Mem<Rect> s{{0, 10, 20, 100}};
        g(SetViewport, {vp});
        g(SetScissorRect, {s});
        const auto draw = [&] { g(DrawPrimitiveUP, {TriangleList, 1, v, sizeof(Vertex)}); };
        draw();
        g(SetRenderState, {RS_SCISSORTESTENABLE, 1});
        g(SetRenderState, {RS_DEPTHBIAS, bits(-0.001f)});
        g(SetRenderState, {RS_ZWRITEENABLE, 0});
        draw();
        g(SetRenderState, {RS_ZWRITEENABLE, 1});
        g(SetRenderState, {RS_ZENABLE, 0});
        draw();
        const Frame& f = last(r, g);
        const Draw& a = f.draws.at(0);
        EXPECT_EQ(a.viewport.x, 8.5f); EXPECT_EQ(a.viewport.y, 4.5f); EXPECT_EQ(a.viewport.width, 40.f); EXPECT_EQ(a.viewport.max_depth, 0.75f);
        EXPECT_EQ(a.scissor.x, 8); EXPECT_EQ(a.scissor.y, 4); EXPECT_EQ(a.scissor.width, 40); EXPECT_EQ(a.scissor.height, 30);
        EXPECT_TRUE(a.pipeline->desc.depth_test); EXPECT_TRUE(a.pipeline->desc.depth_write);
        const Draw& b = f.draws.at(1);
        EXPECT_EQ(b.scissor.x, 8); EXPECT_EQ(b.scissor.y, 10); EXPECT_EQ(b.scissor.width, 12); EXPECT_EQ(b.scissor.height, 24);
        EXPECT_EQ(b.depth_bias, -0.001f);
        EXPECT_TRUE(b.pipeline->desc.depth_test); EXPECT_FALSE(b.pipeline->desc.depth_write);
        EXPECT_FALSE(f.draws.at(2).pipeline->desc.depth_test); EXPECT_FALSE(f.draws.at(2).pipeline->desc.depth_write);
    });
}

// X8R8G8B8 has no alpha: it counts as one in blend factors, whatever the memory of the gpu format holds.
TEST(Draws, DestinationAlphaOfTargetsWithoutAlpha) {
    on_guest([] {
        Recorder r;
        const Game g(r);
        const Mem<Vertex> v(row(3));
        g(SetFVF, {kFvf});
        g(SetRenderState, {RS_ALPHABLENDENABLE, 1});
        g(SetRenderState, {RS_SRCBLEND, 7});                       // DESTALPHA
        g(SetRenderState, {RS_DESTBLEND, 8});                      // INVDESTALPHA
        g(DrawPrimitiveUP, {TriangleList, 1, v, sizeof(Vertex)});
        const Com t = g.make(CreateRenderTarget, {64, 48, F_A8R8G8B8, 0, 0, 0});
        g(SetRenderTarget, {0, t});
        g(DrawPrimitiveUP, {TriangleList, 1, v, sizeof(Vertex)});
        const Frame& f = last(r, g);
        const auto &x = f.draws.at(0).pipeline->desc.blend[0], &a = f.draws.at(1).pipeline->desc.blend[0];
        EXPECT_EQ(x.src, gpu::Blend::One); EXPECT_EQ(x.dst, gpu::Blend::Zero);
        EXPECT_EQ(a.src, gpu::Blend::DstAlpha); EXPECT_EQ(a.dst, gpu::Blend::InvDstAlpha);
        Mem<addr> back;
        g(GetBackBuffer, {0, 0, 0, back});
        g(SetRenderTarget, {0, *back});
        Com{*back}.release(); t.release();
    });
}

// The first programs in every tutorial draw coloured triangles without a texture and leave the stages at MODULATE(TEXTURE, CURRENT).
TEST(Draws, StagesWithoutATexturePassTheColourOn) {
    on_guest([] {
        Recorder r;
        const Game g(r);
        const Mem<Vertex> v(row(3));
        g(SetFVF, {kFvf});
        const auto stage = [&](uint32_t op, uint32_t arg1, uint32_t arg2) {
            r.clear();
            g(SetTextureStageState, {0, TSS_COLOROP, op}); g(SetTextureStageState, {0, TSS_COLORARG1, arg1}); g(SetTextureStageState, {0, TSS_COLORARG2, arg2});
            g(DrawPrimitiveUP, {TriangleList, 1, v, sizeof(Vertex)});
            return last(r, g).draws.at(0).pipeline->fixed_pixel.stages[0];
        };
        auto s = stage(4, 2, 1);                                   // MODULATE(TEXTURE, CURRENT)
        EXPECT_EQ(s.color_op, 2u); EXPECT_EQ(s.color_arg1, 1u);
        EXPECT_EQ(s.alpha_op, 2u); EXPECT_EQ(s.alpha_arg1, 1u);
        s = stage(3, 2, 0);                                        // SELECTARG2(DIFFUSE) does not look at the texture
        EXPECT_EQ(s.color_op, 3u); EXPECT_EQ(s.color_arg2, 0u);
        s = stage(7, 3, 0x12);                                     // ADD(TFACTOR, 1 - TEXTURE)
        EXPECT_EQ(s.color_op, 2u);
    });
}

TEST(Draws, TexturesAndSamplers) {
    on_guest([] {
        Recorder r;
        const Game g(r);
        const Com t = g.texture(8, 8, 0), c = g.make(CreateCubeTexture, {4, 1, 0, F_A8R8G8B8, POOL_MANAGED});
        const Mem<Vertex> v(row(3));
        g(SetFVF, {kFvf});
        const auto draw = [&] { EXPECT_EQ(g(DrawPrimitiveUP, {TriangleList, 1, v, sizeof(Vertex)}), D3D_OK); };
        g(SetTexture, {0, t});
        g(SetTexture, {1, c});                                     // stage 1 is off
        g(SetSamplerState, {0, SS_MIPFILTER, 2});
        g(SetSamplerState, {0, SS_MAXMIPLEVEL, 1});
        g(SetSamplerState, {0, SS_ADDRESSU, 3});
        draw();
        g(SetTextureStageState, {1, TSS_COLOROP, 4});
        g(SetTextureStageState, {1, TSS_COLORARG1, 2});
        draw();
        g(SetTexture, {0, 0});
        draw();
        const Frame& f = last(r, g);
        const Draw &a = f.draws.at(0), &b = f.draws.at(1), &d = f.draws.at(2);
        EXPECT_EQ(a.texture_count, 1u);
        EXPECT_EQ(a.textures[0].sampler.mip, gpu::MipFilter::Linear); EXPECT_EQ(a.textures[0].sampler.max_level, 1u);
        EXPECT_EQ(a.textures[0].sampler.u, gpu::Address::Clamp); EXPECT_EQ(a.textures[0].sampler.v, gpu::Address::Wrap);
        EXPECT_EQ(b.texture_count, 2u); EXPECT_EQ(b.pipeline->pixel_key.dims, 1u << 2);
        EXPECT_EQ(b.textures[1].sampler.v, gpu::Address::Clamp);   // cubes have no wrapping
        EXPECT_EQ(d.textures[0].texture, nullptr); EXPECT_FALSE(d.pipeline->fixed_pixel.stages[0].texture_bound);
        t.release(); c.release();
    });
}
