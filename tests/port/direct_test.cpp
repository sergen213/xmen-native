// Direct calls (XMN_DIRECT): a call of a bound address runs the C++ function at once. The "originals" here are ud2: they must never run.
#include "port/port.h"
#include "runtime/internal.h"
#include "runtime/sync.h"
#include <cstring>
#include <functional>
#include <gtest/gtest.h>
#include <string>
#include <vector>

using namespace xmn;
using namespace xmn::guest;
using port::At;
using port::Convention;

namespace {
std::function<void()> g_body;
uint32_t direct_body(uint32_t) { g_body(); return 7; }
class DirectCalls : public testing::Test {
protected:
    static void SetUpTestSuite() { init_memory(); init_thunks(); install_signal_handlers(); }
    void SetUp() override { set_direct(Direct::On); }
    void TearDown() override { set_direct(Direct::Off); set_unbound_observer(nullptr); }
    // On a thread of the game whose start is a host function, so that nothing of it needs the segment.
    static void on_guest(std::function<void()> f) {
        g_body = std::move(f);
        static const addr entry = stdcall_thunk<direct_body>("direct test body");
        const uint32_t thread = create_thread(entry, 0, 0, false, nullptr);
        const uint32_t threads[] = {thread};
        ASSERT_EQ(wait_objects(threads, false, 20000), 0u);
        EXPECT_EQ(handles().as<ThreadObject>(thread)->exit_code(), 7u);
        handles().close(thread);
    }
};
addr code(std::initializer_list<uint8_t> bytes) {
    const addr a = alloc_code(32);
    std::memset(ptr(a), 0x90, 32);
    std::memcpy(ptr(a), bytes.begin(), bytes.size());
    return a;
}
addr bound(port::Binding b) {
    b.at = code({0x0f, 0x0b});
    port::install({&b, 1}, port::Mode::Native);
    return b.at;
}
template <auto Fn, At Out, At... In> addr at_places(const char* name) { return bound(port::detail::Glue<Fn, Convention::Cdecl, Out, In...>::binding(nullptr, 0, name)); }
template <auto Fn, Convention C> addr as(const char* name) { return bound(port::bind<Fn, C>(nullptr, 0, name)); }

uint32_t digits(uint32_t a, uint32_t b, uint32_t c, uint32_t d, uint32_t e, uint32_t f, uint32_t g, uint32_t h) { return a + b * 2 + c * 3 + d * 4 + e * 5 + f * 6 + g * 7 + h * 8; }
float sum(float a, float b) { return a + b; }
long double halve(long double v) { return v / 2; }
uint64_t wide(uint64_t a, double b, uint32_t c) { return a + uint64_t(b) + c; }
int* next_of(int* p) { return p + 1; }
bool is_odd(uint32_t v) { return v & 1; }
float third(int* object, float v) { return float(*object) + v / 3; }

TEST_F(DirectCalls, EveryPlaceOfAnArgumentAndOfAResult) {
    const addr registers = at_places<&digits, At::Eax, At::Eax, At::Ecx, At::Edx, At::Ebx, At::Esi, At::Edi, At::Ebp>("digits");
    const addr vectors = at_places<&sum, At::Xmm0, At::Xmm7, At::Xmm1>("sum");
    const addr x87 = at_places<&halve, At::St0, At::St0>("halve");
    const addr stack = as<&wide, Convention::Stdcall>("wide");
    const addr pointer = at_places<&next_of, At::Esi, At::Edi>("next_of");
    const addr byte = as<&is_odd, Convention::Cdecl>("is_odd");
    const addr method = as<&third, Convention::Thiscall>("third");
    on_guest([&] {
        const uint64_t before = crossings().entered;
        for (int i = 0; i < 100; ++i) { // the x87 stack neither fills nor empties
            EXPECT_EQ((port::OriginalAt<uint32_t(uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t), At::Eax, At::Eax, At::Ecx, At::Edx, At::Ebx, At::Esi, At::Edi, At::Ebp>::call(registers, 1, 2, 3, 4, 5, 6, 7, 8)), 204u);
            EXPECT_EQ((port::OriginalAt<float(float, float), At::Xmm0, At::Xmm7, At::Xmm1>::call(vectors, 2.5f, 0.25f)), 2.75f);
            EXPECT_EQ((port::OriginalAt<double(double), At::St0, At::St0>::call(x87, 7.0)), 3.5);
            EXPECT_EQ((port::Original<uint64_t(uint64_t, double, uint32_t)>::call(stack, Convention::Stdcall, 0x300000000u, 5.0, 1u)), 0x300000006u);
            EXPECT_EQ((port::OriginalAt<int*(int*), At::Esi, At::Edi>::call(pointer, ptr<int>(0x1000))), ptr<int>(0x1004));
            EXPECT_TRUE(port::Original<bool(uint32_t)>::call(byte, Convention::Cdecl, 3));
            port::Temporary<int> object;
            *object = 10;
            EXPECT_EQ((port::Original<float(int*, float)>::call(method, Convention::Thiscall, &*object, 6.0f)), 12.0f);
        }
        EXPECT_EQ(crossings().entered, before);
    });
}

uint32_t three(uint32_t a, uint32_t b, uint32_t c) { return a + b + c; }
TEST_F(DirectCalls, TheCalleeRemovesItsArgumentsAsThroughTheSegment) {
    const addr removes = as<&three, Convention::Stdcall>("removes");
    const addr keeps = as<&three, Convention::Cdecl>("keeps");
    on_guest([&] {
        const uint32_t words[] = {1, 2, 3};
        for (const auto& [function, bytes] : {std::pair{removes, 12u}, std::pair{keeps, 0u}}) {
            CpuState f{};
            current()->call_depth = 1;                         // the arguments where the caller's part of the stack ends
            run_guest(function, f, words);
            EXPECT_EQ(f.r.eax, 6u);
            EXPECT_EQ(f.r.esp - port::push_stack(0), bytes);
        }
    });
}

// outer -> middle (C++) -> guest code, which only the segment runs -> inner (bound) -> leaf (bound): host, segment and direct calls nested.
addr g_middle, g_guest, g_inner, g_leaf;
uint32_t leaf(uint32_t v) { port::Temporary<uint32_t> own; *own = v * 3; return *own; }
uint32_t inner(uint32_t v) { port::Temporary<uint32_t> own; *own = v + 1; const uint32_t r = port::Original<uint32_t(uint32_t)>::call(g_leaf, Convention::Cdecl, *own); return r + *own; }
uint32_t middle(uint32_t v) { port::Temporary<uint32_t> own; *own = v; return call(g_guest, {v}) + *own; }
void nested_calls_body(uint64_t entered_by_call) {
    const addr top = port::push_stack(0);
    const uint64_t before = crossings().entered;
    EXPECT_EQ(port::Original<uint32_t(uint32_t)>::call(g_middle, Convention::Cdecl, 10), 11u * 3 + 11 + 1 + 10);
    EXPECT_EQ(crossings().entered, before + entered_by_call);
    EXPECT_EQ(port::push_stack(0), top);
}
TEST_F(DirectCalls, NestedCallsKeepTheGuestStack) {
    g_leaf = as<&leaf, Convention::Cdecl>("leaf");
    g_inner = as<&inner, Convention::Cdecl>("inner");
    g_middle = as<&middle, Convention::Cdecl>("middle");
    g_guest = code({0xff, 0x74, 0x24, 0x04, 0xb8, 0, 0, 0, 0, 0xff, 0xd0, 0x59, 0x40, 0xc3}); // push [esp+4]; mov eax,inner; call eax; pop ecx; inc eax; ret
    ref<uint32_t>(g_guest + 5) = g_inner;
    on_guest([] { nested_calls_body(1); });
}

std::vector<std::pair<addr, std::string>> g_told;
TEST_F(DirectCalls, StrictTellsWhatStillEntersTheSegment) {
    g_leaf = as<&leaf, Convention::Cdecl>("leaf");
    g_inner = as<&inner, Convention::Cdecl>("inner");
    g_middle = as<&middle, Convention::Cdecl>("middle");
    g_guest = code({0xff, 0x74, 0x24, 0x04, 0xb8, 0, 0, 0, 0, 0xff, 0xd0, 0x59, 0x40, 0xc3});
    ref<uint32_t>(g_guest + 5) = g_inner;
    set_direct(Direct::Strict);
    set_unbound_observer([](addr target, const char* caller) { g_told.emplace_back(target, caller); });
    on_guest([] { nested_calls_body(1); });
    ASSERT_EQ(g_told.size(), 1u);
    EXPECT_EQ(g_told[0].first, g_guest);
    EXPECT_EQ(g_told[0].second, "middle");
}

// Lua's long jump through direct calls: from a function that guest code calls, out of the direct call that the outermost function made.
uint64_t g_level;
addr g_thrower, g_passes;
void thrower() { port::detail::push_x87(1); end_host_level(g_level); }
uint32_t passes() { port::Temporary<uint32_t> own; port::Original<void()>::call(g_thrower, Convention::Cdecl); ADD_FAILURE() << "not reached"; return 1; }
uint16_t x87_word() { uint16_t w; asm volatile("fnstcw %0" : "=m"(w)); return w; }
TEST_F(DirectCalls, EndingACallThroughDirectAndSegmentFrames) {
    const addr thrower_at = as<&thrower, Convention::Cdecl>("thrower");
    g_thrower = code({0xb8, 0, 0, 0, 0, 0xff, 0xd0, 0xc3}); // mov eax,thrower; call eax; ret
    ref<uint32_t>(g_thrower + 1) = thrower_at;
    g_passes = as<&passes, Convention::Cdecl>("passes");
    on_guest([] {
        const addr top = port::push_stack(0);
        const uint16_t word = x87_word();
        for (int i = 0; i < 20; ++i) EXPECT_EQ(call_landing(g_passes, {}, g_level), 0u);
        EXPECT_EQ(x87_word(), word);
        EXPECT_EQ(port::push_stack(0), top);
        long double one;
        asm volatile("fld1; fstpt %0" : "=m"(one));       // nothing left on the stack: this does not overflow into a NaN
        EXPECT_EQ(one, 1.0L);
    });
}
} // namespace
