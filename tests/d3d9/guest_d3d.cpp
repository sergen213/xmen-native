#include "guest_d3d.h"
#include "runtime/internal.h"
#include "runtime/sync.h"
#include "win32/host.h"
#include <unistd.h>
#include <bit>
#include <filesystem>
#include <gtest/gtest.h>
#include <mutex>

namespace xmn::d3d9::test {
namespace {
struct NoWindow : win32::Host {
    void set_cursor(uint32_t) override {}
    void warp_mouse(int, int) override {}
    int message_box(std::string_view, std::string_view, uint32_t) override { return 1; }
};
void run_body(std::function<void()>* body) { (*body)(); }

// Frees what a frame destroys and answers what somebody waits for.
void finish(Frame& f) {
    for (Command& c : f.commands) switch (c.type) {
        case CommandType::DestroyTexture: delete c.texture; break;
        case CommandType::DestroyBuffer: delete c.buffer; break;
        case CommandType::DestroyQuery: delete c.query; break;
        default: break;
    }
}
template <size_t... I> uint32_t call_with(addr f, addr self, const uint32_t* a, std::index_sequence<I...>) { return call(f, {self, a[I]...}); }
template <size_t N> uint32_t call_n(addr f, addr self, const uint32_t* a) { return call_with(f, self, a, std::make_index_sequence<N>()); }

void prepare() {
    static std::once_flag once;
    std::call_once(once, [] {
        init_memory(); init_thunks(); install_signal_handlers();
        static NoWindow host;
        win32::Options o;
        o.registry_file = std::filesystem::temp_directory_path() / ("xmn-d3d9-test-" + std::to_string(getpid()) + ".reg");
        win32::install(o, host);
        register_d3d9();
    });
}
} // namespace

uint32_t start_guest(std::function<void()> body) {
    prepare();
    static const addr code = [] {
        const addr f = alloc_code(16), t = stdcall_thunk<run_body>("run_body");
        // The thread parameter is the address of the function object, which start_guest puts into guest memory.
        const uint8_t c[] = {0xff, 0x74, 0x24, 0x04, 0xb8, uint8_t(t), uint8_t(t >> 8), uint8_t(t >> 16), uint8_t(t >> 24), 0xff, 0xd0, 0xc2, 4, 0}; // push [esp+4]; mov eax,t; call eax; ret 4
        std::memcpy(ptr(f), c, sizeof c);
        return f;
    }();
    const addr place = alloc(sizeof body);                     // leaked: the thread uses it until it ends
    new (ptr(place)) std::function<void()>(std::move(body));
    return create_thread(code, place, 0, false, nullptr);
}
void join_guest(uint32_t handle) {
    const uint32_t hs[] = {handle};
    ASSERT_EQ(wait_objects(hs, false, 60000), 0u);
    handles().close(handle);
}
void on_guest(std::function<void()> body) { join_guest(start_guest(std::move(body))); }

uint32_t Com::operator()(int method, std::initializer_list<uint32_t> args) const {
    const addr f = ref<addr>(ref<addr>(o) + 4 * uint32_t(method));
    static constexpr uint32_t (*table[])(addr, addr, const uint32_t*) = {call_n<0>, call_n<1>, call_n<2>, call_n<3>, call_n<4>, call_n<5>, call_n<6>, call_n<7>, call_n<8>, call_n<9>};
    return table[args.size()](f, o, args.begin());
}

void Recorder::submit(std::unique_ptr<Frame> f) {
    for (Command& c : f->commands) {
        if (c.type == CommandType::ReadTexture) c.result->set_value(read ? read(c) : std::vector<std::byte>(size_t(c.region.width) * c.region.height * gpu::block_bytes(c.texture->desc.format)));
        if (c.type == CommandType::QueryEnd && answer_queries) { c.query->samples = 42; c.query->ready = true; }
    }
    frames.push_back(std::move(f));
}
std::unique_ptr<Frame> Recorder::recycle() {
    if (!reuse || frames.empty()) return nullptr;
    auto f = std::move(frames.back());
    frames.pop_back();
    finish(*f);
    return f;
}
void Recorder::clear() {
    for (auto& f : frames) finish(*f);
    frames.clear();
}

void Game::EXPECT_OK(uint32_t hr) { EXPECT_EQ(hr, D3D_OK); }
Game::Game(FrameSink& sink, uint32_t width, uint32_t height, uint32_t depth_format) {
    set_sink(&sink);
    set_options({});
    d3d.o = call(find_export("d3d9", "Direct3DCreate9"), {0x20});
    Mem<PresentParameters> p;
    p->width = width; p->height = height; p->format = F_X8R8G8B8; p->count = p->swap_effect = 1; // guest memory starts as zeros
    p->auto_depth = depth_format != 0; p->depth_format = depth_format;
    Mem<addr> out;
    EXPECT_OK(d3d(16, {0, 1, 0x1234, 0x54, p, out}));
    device.o = *out;
}
Game::~Game() {
    EXPECT_EQ(device.release(), 0u);
    EXPECT_EQ(d3d.release(), 0u);
}
Com Game::make(int method, std::initializer_list<uint32_t> args) const {
    Mem<addr> out;
    std::vector<uint32_t> a(args);
    a.push_back(out);
    a.push_back(0);                                             // the shared handle of most of them
    const addr f = ref<addr>(ref<addr>(device.o) + 4 * uint32_t(method));
    static constexpr uint32_t (*table[])(addr, addr, const uint32_t*) = {call_n<0>, call_n<1>, call_n<2>, call_n<3>, call_n<4>, call_n<5>, call_n<6>, call_n<7>, call_n<8>, call_n<9>};
    EXPECT_EQ(table[a.size()](f, device.o, a.data()), D3D_OK) << "method " << method;
    EXPECT_NE(*out, 0u) << "method " << method;
    return {*out};
}
Com Game::surface_of(Com texture, uint32_t level) const {
    Mem<addr> out;
    EXPECT_OK(texture(TextureGetSurfaceLevel, {level, out}));
    return {*out};
}
void write(Com buffer, uint32_t offset, std::span<const std::byte> data, uint32_t flags) {
    Mem<addr> at;
    ASSERT_EQ(buffer(BufferLock, {offset, uint32_t(data.size()), at, flags}), D3D_OK);
    std::memcpy(ptr(*at), data.data(), data.size());
    ASSERT_EQ(buffer(BufferUnlock), D3D_OK);
}
uint32_t bits(float v) { return std::bit_cast<uint32_t>(v); }
} // namespace xmn::d3d9::test
