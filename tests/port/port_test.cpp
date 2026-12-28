// The comparison itself: it must accept equal functions and catch every kind of difference. The 32-bit code is written for these tests.
#include "port/frame.h"
#include "port/device_calls.h"
#include "port/sound_calls.h"
#include "port/port.h"
#include "runtime/internal.h"
#include "runtime/sync.h"
#include "zge/math.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <format>
#include <fstream>
#include <functional>
#include <gtest/gtest.h>
#include <unistd.h>
using namespace xmn;
using namespace xmn::guest;
using port::Convention;

namespace {
std::function<void()> g_body;
uint32_t body(uint32_t) { g_body(); return 0; }
void on_guest(std::function<void()> f) {
    g_body = std::move(f);
    static const addr entry = stdcall_thunk<body>("test body");
    const uint32_t threads[] = {create_thread(entry, 0, 0, false, nullptr)};
    ASSERT_EQ(wait_objects(threads, false, 20000), 0u);
}
addr code(std::initializer_list<uint8_t> bytes) {
    const addr a = alloc_code(32);
    std::memset(ptr(a), 0x90, 32);
    std::memcpy(ptr(a), bytes.begin(), bytes.size());
    return a;
}
class Compare : public testing::Test {
protected:
    static void SetUpTestSuite() { init_memory(); init_thunks(); install_signal_handlers(); }
};
struct Counts { uint32_t compared, different; };
template <auto Fn, Convention C = Convention::Thiscall> Counts compare(addr original, std::function<void(addr)> use) {
    const port::Total before = port::report();
    const port::Binding b[] = {port::bind<Fn, C>(nullptr, original, "test function")};
    port::install(b, port::Mode::Check);
    on_guest([&] { use(original); });
    const port::Total after = port::report();
    return {after.compared - before.compared, after.different - before.different};
}

addr adder() { return code({0x8b, 0x44, 0x24, 0x04, 0x01, 0x01, 0x8b, 0x01, 0xc2, 0x04, 0x00}); } // int add(int n) { return value += n; }
int add(int* self, int n) { return *self += n; }
int add_wrong_result(int* self, int n) { return (*self += n) + 1; }
int add_wrong_state(int* self, int n) { *self += n + 1; return *self - 1; }
int add_stray(int* self, int n) { self[5000] = 7; return *self += n; }
int add_nothing(int* self, int n) { return *self + n; }

TEST_F(Compare, EqualFunctionsKeepTheStateOfOneCall) {
    const addr object = alloc(64);
    const Counts c = compare<&add>(adder(), [&](addr f) { for (uint32_t i = 1; i <= 1000; ++i) EXPECT_EQ(thiscall(f, object, {i}), i * (i + 1) / 2); });
    EXPECT_EQ(ref<int>(object), 500500);
    EXPECT_EQ(c.compared, 1u);
    EXPECT_EQ(c.different, 0u);
}
template <auto Fn> void expect_caught() {
    const addr object = alloc(40000);
    const Counts c = compare<Fn>(adder(), [&](addr f) { EXPECT_EQ(thiscall(f, object, {5}), 5u); });
    EXPECT_EQ(c.different, 1u);
    EXPECT_EQ(ref<int>(object), 5);                       // the game goes on with what the original did
    EXPECT_EQ(ref<int>(object + 20000), 0);
}
TEST_F(Compare, CatchesWrongResult) { expect_caught<&add_wrong_result>(); }
TEST_F(Compare, CatchesWrongState) { expect_caught<&add_wrong_state>(); }
TEST_F(Compare, CatchesWriteElsewhere) { expect_caught<&add_stray>(); }
TEST_F(Compare, CatchesMissingWrite) { expect_caught<&add_nothing>(); }

float twice(float v) { return v + v; }
float twice_nearly(float v) { return v * 2.0000002f; }
TEST_F(Compare, FloatResults) {
    const auto original = [] { return code({0xd9, 0x44, 0x24, 0x04, 0xd8, 0x44, 0x24, 0x04, 0xc3}); }; // fld [esp+4]; fadd [esp+4]; ret
    const auto use = [](addr f) { EXPECT_EQ((port::Original<float(float)>::call(f, Convention::Cdecl, 1.375f)), 2.75f); };
    EXPECT_EQ((compare<&twice, Convention::Cdecl>(original(), use).different), 0u);
    EXPECT_EQ((compare<&twice_nearly, Convention::Cdecl>(original(), use).different), 1u);
}

uint32_t block(uint32_t n) { return alloc(n, false); }
uint32_t block_twice(uint32_t n) { alloc(n, false); return alloc(n, false); }
TEST_F(Compare, HeapBlocksAreTakenOnlyOnce) {
    static const addr allocate = stdcall_thunk<block>("HeapAlloc");
    const auto original = [] {                             // push [esp+4]; mov eax, allocate; call eax; ret
        const addr a = code({0xff, 0x74, 0x24, 0x04, 0xb8, 0, 0, 0, 0, 0xff, 0xd0, 0xc3});
        std::memcpy(ptr(a + 5), &allocate, 4);
        return a;
    };
    addr first = 0, second = 0;
    const Counts good = compare<&block, Convention::Cdecl>(original(), [&](addr f) { first = call(f, {48}); second = call(f, {48}); });
    EXPECT_EQ(good.different, 0u);
    EXPECT_NE(first, second);
    EXPECT_EQ((compare<&block_twice, Convention::Cdecl>(original(), [&](addr f) { call(f, {48}); }).different), 1u);
}

int g_beeps = 0;
void beep() { ++g_beeps; }
int beep_native() { ADD_FAILURE() << "a call that reaches the outside must not run twice"; return 0; }
TEST_F(Compare, OutsideEffectsHappenOnceAndAreNotCountedAsCompared) {
    const addr outside = cdecl_thunk<beep>("Beep");
    const addr f = code({0xb8, 0, 0, 0, 0, 0xff, 0xd0, 0xc3});
    std::memcpy(ptr(f + 1), &outside, 4);
    const Counts c = compare<&beep_native, Convention::Cdecl>(f, [](addr at) { call(at); });
    EXPECT_EQ(g_beeps, 1);
    EXPECT_EQ(c.compared, 0u);
}

struct Local { int value[4]; };
int add_through_local(int* self, int n) {
    static const addr original = adder();
    port::Temporary<Local> first, second;
    first->value[0] = *self;
    first->value[3] = second->value[1] = 99;
    const int sum = port::Original<int(int*, int)>::call(original, Convention::Thiscall, first->value, n);
    EXPECT_EQ(first->value[3], 99);                       // the call did not run over it
    return *self = sum;
}
TEST_F(Compare, LocalsForOriginalFunctionsAreNotADifference) {
    const addr object = alloc(64);
    const Counts c = compare<&add_through_local>(adder(), [&](addr f) { for (uint32_t i = 1; i <= 400; ++i) EXPECT_EQ(thiscall(f, object, {i}), i * (i + 1) / 2); });
    EXPECT_EQ(c.compared, 1u);
    EXPECT_EQ(c.different, 0u);
}

void keeps_number(int* self) { *self = 0x55; }
TEST_F(Compare, StackIsLeftAsTheOriginalLeftIt) {
    // mov dword [esp-0x1800], 7; mov eax, [esp-0x2000]; mov [ecx], eax; ret: hands on an unset word, so the comparison runs both again
    const addr writer = code({0xc7, 0x84, 0x24, 0x00, 0xe8, 0xff, 0xff, 7, 0, 0, 0, 0x8b, 0x84, 0x24, 0x00, 0xe0, 0xff, 0xff, 0x89, 0x01, 0xc3});
    const addr reader = code({0x8b, 0x84, 0x24, 0x00, 0xe8, 0xff, 0xff, 0xc3}); // mov eax, [esp-0x1800]; ret: a later function that reads what lies there
    const addr object = alloc(64);
    const Counts c = compare<&keeps_number>(writer, [&](addr f) {
        thiscall(f, object, {});
        EXPECT_EQ(thiscall(reader, object, {}), 7u);
    });
    EXPECT_EQ(c.different, 0u);
}

TEST_F(Compare, BoolOfAnOriginalFunctionIsOneByte) {
    const addr no = code({0xb8, 0x00, 0x34, 0x12, 0x00, 0xc3}), yes = code({0xb8, 0x01, 0x34, 0x12, 0x00, 0xc3}); // mov eax, 0x123400 / 0x123401; ret
    on_guest([&] {
        EXPECT_FALSE(port::Original<bool()>::call(no, Convention::Cdecl));
        EXPECT_TRUE(port::Original<bool()>::call(yes, Convention::Cdecl));
    });
}

TEST_F(Compare, OriginalThatBeginsWithAJump) {
    const addr target = adder(), f = code({0xe9, 0, 0, 0, 0});
    ref<uint32_t>(f + 1) = target - (f + 5);
    const addr object = alloc(64);
    const Counts c = compare<&add>(f, [&](addr at) { for (uint32_t i = 1; i <= 300; ++i) EXPECT_EQ(thiscall(at, object, {i}), i * (i + 1) / 2); });
    EXPECT_EQ(c.compared, 1u);
    EXPECT_EQ(c.different, 0u);
}
void never_called() { ADD_FAILURE() << "XMN_PORT_SKIP leaves this function out"; }
TEST_F(Compare, BindingTwiceKeepsTheFirst) {
    const addr f = adder(), object = alloc(64);
    const port::Binding b[] = {port::bind<&add>(nullptr, f, "first"), port::bind<&add_wrong_result>(nullptr, f, "second")};
    port::install(b, port::Mode::Native);
    on_guest([&] { EXPECT_EQ(thiscall(f, object, {5}), 5u); });
}

TEST_F(Compare, SkippedFunctionsReturnAtOnce) {
    const addr skipped = code({0xc7, 0x05, 0, 0, 0, 0, 7, 0, 0, 0, 0xc3}), number = alloc(4); // mov dword [number], 7; ret
    ref<uint32_t>(skipped + 2) = number;
    const port::Binding b[] = {port::bind<&never_called, Convention::Cdecl>(nullptr, skipped, "draws")};
    setenv("XMN_PORT", "check", 1);
    setenv("XMN_PORT_SKIP", "other,draws", 1);
    EXPECT_TRUE(port::skipped("draws"));
    EXPECT_FALSE(port::skipped("draw"));
    port::install(b, port::Mode::Check);
    setenv("XMN_PORT", "native", 1);
    EXPECT_FALSE(port::skipped("draws"));              // only in comparisons
    unsetenv("XMN_PORT");
    unsetenv("XMN_PORT_SKIP");
    on_guest([&] { port::Original<void()>::call(skipped, Convention::Cdecl); });
    EXPECT_EQ(ref<uint32_t>(number), 0u);
}

TEST_F(Compare, SelectionKeepsLibraryFunctions) {
    const addr chosen = adder(), left_out = adder(), library = adder(), object = alloc(64);
    const port::Binding b[] = {port::bind<&add_wrong_result>(nullptr, chosen, "chosen"), port::bind<&add_wrong_result>(nullptr, left_out, "left out"),
                               port::bind_library<&add_wrong_result, Convention::Thiscall>(nullptr, library, "library")};
    setenv("XMN_PORT_ONLY", "chosen", 1);
    port::install(b, port::Mode::Native);
    unsetenv("XMN_PORT_ONLY");
    on_guest([&] {
        EXPECT_EQ(thiscall(chosen, object, {1}), 2u);     // replaced: one more than the value
        EXPECT_EQ(thiscall(left_out, object, {1}), 2u);   // original
        EXPECT_EQ(thiscall(library, object, {1}), 4u);
    });
}

// A function that reaches the outside ends its own comparison only: what it calls afterwards is compared.
int g_knocks = 0;
void knock() { ++g_knocks; }
addr knocking(addr then) { // call knock; mov ecx, [esp+4]; push 5; call then; ret
    static const addr outside = cdecl_thunk<knock>("Knock");
    const addr f = code({0xb8, 0, 0, 0, 0, 0xff, 0xd0, 0x8b, 0x4c, 0x24, 0x04, 0x6a, 0x05, 0xb8, 0, 0, 0, 0, 0xff, 0xd0, 0xc3});
    std::memcpy(ptr(f + 1), &outside, 4);
    std::memcpy(ptr(f + 14), &then, 4);
    return f;
}
int never_run(int*) { ADD_FAILURE() << "the original has already reached the outside"; return 0; }
template <auto Inner> Counts inside_of_long_function() {
    const addr inner = adder(), outer = knocking(inner), object = alloc(64);
    const port::Total before = port::report();
    const port::Binding b[] = {port::bind<Inner>(nullptr, inner, "inner"), port::bind<&never_run, Convention::Cdecl>(nullptr, outer, "outer")};
    port::install(b, port::Mode::Check);
    g_knocks = 0;
    on_guest([&] { EXPECT_EQ(call(outer, {object}), 5u); });
    EXPECT_EQ(g_knocks, 1);
    EXPECT_EQ(ref<int>(object), 5);
    const port::Total after = port::report();
    return {after.compared - before.compared, after.different - before.different};
}
TEST_F(Compare, FunctionsInsideALongOneAreCompared) {
    const Counts good = inside_of_long_function<&add>();
    EXPECT_EQ(good.compared, 1u);
    EXPECT_EQ(good.different, 0u);
    EXPECT_EQ(inside_of_long_function<&add_wrong_state>().different, 1u);
}
int add_and_knock(int* self, int n) {
    static const addr outside = cdecl_thunk<knock>("Knock");
    call(outside);
    return *self += n;
}
TEST_F(Compare, CatchesHostCallOfTheNewFunctionOnly) { expect_caught<&add_and_knock>(); }

TEST_F(Compare, FewerSamples) {
    const auto compared = [](const char* samples) {
        const addr f = adder(), object = alloc(64);
        if (samples) setenv("XMN_PORT_SAMPLES", samples, 1);
        const port::Binding b[] = {port::bind<&add>(nullptr, f, "sampled")};
        const std::string file = testing::TempDir() + "samples" + std::to_string(getpid());
        setenv("XMN_PORT_REPORT", file.c_str(), 1);
        port::install(b, port::Mode::Check);
        on_guest([&] { for (int i = 0; i < 1000; ++i) thiscall(f, object, {1}); });
        port::report();
        unsetenv("XMN_PORT_REPORT"); unsetenv("XMN_PORT_SAMPLES");
        std::ifstream in(file);
        std::string line, last;
        while (std::getline(in, line)) if (line.contains(" sampled ")) last = line;
        return std::stoi(last.substr(last.find("compared=") + 9));
    };
    EXPECT_EQ(compared("64"), 256 + 64 + 61);            // up to 256, every 4th up to 511, every 8th up to 1000
    EXPECT_EQ(compared("4"), 16 + 4 * 5 + 3);
}

void ignores_answer(int* self) { *self += 1; }
TEST_F(Compare, NoticesAnAnswerThatWasNotDeclared) {
    // inc dword [ecx]; mov eax, [ecx]; and eax, 1; or eax, 0x5500; ret: al is 0 or 1, the rest garbage
    const auto original = [] { return code({0xff, 0x01, 0x8b, 0x01, 0x83, 0xe0, 0x01, 0x0d, 0x00, 0x55, 0x00, 0x00, 0xc3}); };
    const auto garbage = [] { return code({0xff, 0x01, 0x8b, 0x01, 0xc3}); }; // inc dword [ecx]; mov eax, [ecx]; ret
    const auto undeclared = [](addr f) {
        const uint32_t before = port::report().undeclared;
        const Counts c = compare<&ignores_answer>(f, [](addr at) { const addr object = alloc(64); for (int i = 0; i < 20; ++i) thiscall(at, object); });
        EXPECT_EQ(c.different, 0u);
        return port::report().undeclared - before;
    };
    EXPECT_EQ(undeclared(original()), 1u);
    EXPECT_EQ(undeclared(garbage()), 0u);
}

// A forgotten parameter that nobody uses would break every caller, although all results are equal.
TEST_F(Compare, NoticesAnotherNumberOfArguments) {
    const auto original = [] { return code({0x8b, 0x44, 0x24, 0x04, 0x01, 0x01, 0x8b, 0x01, 0xc2, 0x08, 0x00}); }; // adder() with ret 8
    const addr object = alloc(64);
    EXPECT_EQ(compare<&add>(original(), [&](addr f) { for (uint32_t i = 0; i < 3; ++i) thiscall(f, object, {1}); }).different, 1u);
}

uint32_t factorial(uint32_t n) { return n <= 1 ? 1 : n * factorial(n - 1); }
TEST_F(Compare, RecursiveOriginal) {
    const addr f = code({0x8b, 0x44, 0x24, 0x04, 0x83, 0xf8, 0x01, 0x76, 0x12, 0x48, 0x50, 0xb8, 0, 0, 0, 0, 0xff, 0xd0, 0x83, 0xc4, 0x04, 0x0f, 0xaf, 0x44, 0x24, 0x04, 0xc3, 0x6a, 0x01, 0x58, 0xc3});
    std::memcpy(ptr(f + 12), &f, 4);
    EXPECT_EQ((compare<&factorial, Convention::Cdecl>(f, [](addr at) { for (int i = 0; i < 3; ++i) EXPECT_EQ(call(at, {6}), 720u); }).different), 0u);
}

// ---- registers -------------------------------------------------------------------------------------------
using port::At;
template <auto Fn, At Out, At... In> port::Binding places(addr f, const char* name = "with registers") { return port::detail::Glue<Fn, Convention::Cdecl, Out, In...>::binding(nullptr, f, name); }
Counts compare(port::Binding binding, std::function<void(addr)> use) {
    const port::Total before = port::report();
    port::install({&binding, 1}, port::Mode::Check);
    on_guest([&] { use(binding.at); });
    const port::Total after = port::report();
    return {after.compared - before.compared, after.different - before.different};
}
CpuState numbered() { // every register has a value of its own
    CpuState f{};
    for (uint32_t i = 0; i < 7; ++i) (&f.r.eax)[i] = 0x1000 * (i + 1);
    for (int i = 0; i < 8; ++i) for (int k = 0; k < 4; ++k) f.xmm[i][k] = float(i * 10 + k + 1);
    return f;
}
// Everything but the named places is as before the call.
void expect_kept(const CpuState& f, std::initializer_list<At> results) {
    const CpuState was = numbered();
    const auto declared = [&](At p) { return std::ranges::find(results, p) != results.end(); };
    for (uint32_t i = 0; i < 7; ++i) { if (!declared(At(i))) { EXPECT_EQ((&f.r.eax)[i], (&was.r.eax)[i]) << "general register " << i; } }
    for (uint32_t i = 0; i < 8; ++i) { if (!declared(At(uint32_t(At::Xmm0) + i))) { EXPECT_EQ(std::memcmp(f.xmm[i], was.xmm[i], 16), 0) << "xmm" << i; } }
}

uint32_t digits(uint32_t a, uint32_t b, uint32_t c, uint32_t d, uint32_t e, uint32_t f, uint32_t g, uint32_t h) {
    volatile float work = 1.5f;                            // uses xmm registers, and std::sin all the volatile ones
    work = std::sin(work);
    return a + b * 2 + c * 3 + d * 4 + e * 5 + f * 6 + g * 7 + h * 8;
}
TEST_F(Compare, EveryGeneralRegisterAsParameter) {
    // imul ecx,ecx,2; add eax,ecx; ... the last parameter is on the stack
    const auto original = [] { return code({0x6b, 0xc9, 0x02, 0x01, 0xc8, 0x6b, 0xd2, 0x03, 0x01, 0xd0, 0x8d, 0x04, 0x98, 0x8d, 0x04, 0xb0, 0x01, 0xf0, 0x8d, 0x04, 0x78, 0x8d, 0x04, 0xb8,}); }; // up to 6 * edi
    const auto whole = [&] { // jmp to a second half: code() gives 32 bytes
        const addr a = original(), b = code({0x6b, 0xcd, 0x07, 0x01, 0xc8, 0x8b, 0x4c, 0x24, 0x04, 0x8d, 0x04, 0xc8, 0xc3}); // 7 * ebp, 8 * [esp+4]
        ref<uint8_t>(a + 24) = 0xe9;
        ref<uint32_t>(a + 25) = b - (a + 29);
        return a;
    };
    const uint32_t expected = 0x1000 * (1 + 2 * 2 + 3 * 3 + 4 * 4 + 5 * 5 + 6 * 6 + 7 * 7) + 8 * 9;
    const auto use = [&](addr f) {
        for (int i = 0; i < 300; ++i) {                    // compared, then only the new one
            CpuState r = numbered();
            const uint32_t stack[] = {9};
            run_guest(f, r, stack);
            ASSERT_EQ(r.r.eax, expected);
            expect_kept(r, {At::Eax});
        }
        EXPECT_EQ((port::OriginalAt<uint32_t(uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t), At::Eax, At::Eax, At::Ecx, At::Edx, At::Ebx, At::Esi, At::Edi, At::Ebp>::call(
            f, 0x1000, 0x2000, 0x3000, 0x4000, 0x5000, 0x6000, 0x7000, 9)), expected);
    };
    const Counts right = compare(places<&digits, At::Eax, At::Eax, At::Ecx, At::Edx, At::Ebx, At::Esi, At::Edi, At::Ebp>(whole()), use);
    EXPECT_EQ(right.compared, 1u);
    EXPECT_EQ(right.different, 0u);
    // two parameters mixed up
    const Counts wrong = compare(places<&digits, At::Eax, At::Ecx, At::Eax, At::Edx, At::Ebx, At::Esi, At::Edi, At::Ebp>(whole()), [&](addr f) { CpuState r = numbered(); const uint32_t stack[] = {9}; run_guest(f, r, stack); EXPECT_EQ(r.r.eax, expected); });
    EXPECT_EQ(wrong.different, 1u);
}

float sum_of_vectors(float a, float b) { return a + b; }
TEST_F(Compare, VectorRegisters) {
    const auto original = [] { return code({0xf3, 0x0f, 0x58, 0xf9, 0xf3, 0x0f, 0x10, 0xc7, 0xc3}); }; // addss xmm7, xmm1; movss xmm0, xmm7; ret
    const auto use = [](addr f) {
        for (int i = 0; i < 300; ++i) {
            CpuState r = numbered();
            run_guest(f, r, {});
            ASSERT_EQ(r.xmm[0][0], 82.0f);
            expect_kept(r, {At::Xmm0});
        }
        EXPECT_EQ((port::OriginalAt<float(float, float), At::Xmm0, At::Xmm7, At::Xmm1>::call(f, 2.5f, 0.25f)), 2.75f);
    };
    EXPECT_EQ(compare(places<&sum_of_vectors, At::Xmm0, At::Xmm7, At::Xmm1>(original()), use).different, 0u);
    const auto once = [](addr f) { CpuState r = numbered(); run_guest(f, r, {}); };
    EXPECT_EQ(compare(places<&sum_of_vectors, At::Xmm0, At::Xmm7, At::Xmm2>(original()), once).different, 1u);
    EXPECT_EQ(compare(places<&sum_of_vectors, At::Xmm1, At::Xmm7, At::Xmm1>(original()), once).different, 1u); // result in the wrong place
}

int whole_part(long double v) { return int(v); }
int whole_part_wrong(long double v) { return int(v) + 1; }
long double root(long double v) { return zge::square_root(v); }
TEST_F(Compare, TopOfTheX87Stack) {
    // sub esp,4; fstp dword [esp]; cvttss2si eax,[esp]; add esp,4; ret
    const auto to_whole = [] { return code({0x83, 0xec, 0x04, 0xd9, 0x1c, 0x24, 0xf3, 0x0f, 0x2c, 0x04, 0x24, 0x83, 0xc4, 0x04, 0xc3}); };
    const auto use = [](addr f) { for (int i = 0; i < 300; ++i) ASSERT_EQ((port::OriginalAt<int(double), At::Eax, At::St0>::call(f, i + 0.75)), i); };
    const Counts c = compare(places<&whole_part, At::Eax, At::St0>(to_whole()), use);
    EXPECT_EQ(c.compared, 1u);
    EXPECT_EQ(c.different, 0u);
    EXPECT_EQ(compare(places<&whole_part_wrong, At::Eax, At::St0>(to_whole()), [](addr f) { port::OriginalAt<int(double), At::Eax, At::St0>::call(f, 1.5); }).different, 1u);
    const auto in_and_out = [](addr f) { for (int i = 0; i < 300; ++i) ASSERT_EQ((port::OriginalAt<double(double), At::St0, At::St0>::call(f, i * i)), i); }; // the stack neither grows nor empties
    EXPECT_EQ(compare(places<&root, At::St0, At::St0>(code({0xd9, 0xfa, 0xc3})), in_and_out).different, 0u);
}

uint64_t product(uint32_t a, uint32_t b) { return uint64_t(a) * b; }
uint64_t product_low(uint32_t a, uint32_t b) { return a * b; }
int* next_of(int* p) { return p + 1; }
TEST_F(Compare, OtherResults) {
    const auto multiply = [] { return code({0xf7, 0xe1, 0xc3}); }; // mul ecx; ret
    const auto use = [](addr f) { for (int i = 0; i < 300; ++i) EXPECT_EQ((port::OriginalAt<uint64_t(uint32_t, uint32_t), At::Eax, At::Eax, At::Ecx>::call(f, 0x80000000, 6)), 0x300000000u); };
    EXPECT_EQ(compare(places<&product, At::Eax, At::Eax, At::Ecx>(multiply()), use).different, 0u);
    EXPECT_EQ(compare(places<&product_low, At::Eax, At::Eax, At::Ecx>(multiply()), [](addr f) { port::OriginalAt<uint64_t(uint32_t, uint32_t), At::Eax, At::Eax, At::Ecx>::call(f, 0x80000000, 6); }).different, 1u);
    const auto pointer = [](addr f) { // lea esi, [edi+4]; ret
        for (int i = 0; i < 300; ++i) { CpuState r = numbered(); run_guest(f, r, {}); ASSERT_EQ(r.r.esi, r.r.edi + 4); expect_kept(r, {At::Esi}); }
    };
    EXPECT_EQ(compare(places<&next_of, At::Esi, At::Edi>(code({0x8d, 0x77, 0x04, 0xc3})), pointer).different, 0u);
}

std::string report_line(const std::string& name) {
    const std::string file = testing::TempDir() + "report" + std::to_string(getpid());
    setenv("XMN_PORT_REPORT", file.c_str(), 1);
    port::report();
    unsetenv("XMN_PORT_REPORT");
    std::ifstream in(file);
    std::string line;
    while (std::getline(in, line) && !line.contains(" " + name + " ")) {}
    return line;
}
void set_sum(int* self, int n) { self[1] = self[0] + n; }
TEST_F(Compare, TellsWhichRegistersTheOriginalChanged) {
    // mov ecx,[eax]; add ecx,edx; mov [eax+4],ecx; xorps xmm3,xmm3; ret
    const addr f = code({0x8b, 0x08, 0x01, 0xd1, 0x89, 0x48, 0x04, 0x0f, 0x57, 0xdb, 0xc3});
    const uint32_t before = port::report().changing;
    compare(places<&set_sum, At::None, At::Eax, At::Edx>(f, "changes two"), [](addr at) {
        const addr object = alloc(64);
        ref<int>(object) = 3;
        CpuState r = numbered();
        r.r.eax = object; r.r.edx = 4;
        run_guest(at, r, {});
        EXPECT_EQ(ref<int>(object + 4), 7);
        EXPECT_EQ(r.r.ecx, 0x2000u);                       // the hint does not change what the caller gets
        EXPECT_EQ(r.xmm[3][0], 31.0f);
    });
    EXPECT_EQ(port::report().changing, before + 1);
    const std::string line = report_line("changes_two");
    EXPECT_NE(line.find(" changed=ecx,xmm3 "), std::string::npos) << line;
}

// A Windows call between: it may use every register, and the guest still finds its own.
double noisy(double v) { return std::exp(v) + std::pow(v, 1.7); }
TEST_F(Compare, WindowsCallsKeepTheRegisters) {
    static const addr outside = cdecl_thunk<knock>("Knock");
    static const addr loud = make_thunk("Noisy", [](Call& c) { std::memcpy(&c.args[0], std::array{float(noisy(c.args[0]))}.data(), 4); }, 0);
    on_guest([&] { for (const addr f : {outside, loud}) { CpuState r = numbered(); const uint32_t stack[] = {3}; run_guest(f, r, stack); expect_kept(r, {}); } });
}

// ---- x87 precision ---------------------------------------------------------------------------------------
double quotient(float a, float b) { return double(zge::x87(a) / b * b); }
double through_original(float a, float b) { // the word is still that of the game after a call of original code
    static const addr divide = code({0xd9, 0x44, 0x24, 0x04, 0xd8, 0x74, 0x24, 0x08, 0xc3}); // fld [esp+4]; fdiv [esp+8]; ret
    const zge::x87 first = port::Original<long double(float, float)>::call(divide, Convention::Cdecl, a, b);
    return double(first * b);
}
uint16_t control_word() { uint16_t w; asm volatile("fnstcw %0" : "=m"(w)); return w; }
uint16_t g_word;
void remember_word() { g_word = control_word(); }
uint32_t calls_windows(uint32_t) { static const addr f = cdecl_thunk<remember_word>("Word"); call(f); return control_word(); }
TEST_F(Compare, RoundsAsTheOriginalAtBothPrecisions) {
    // fld [esp+4]; fdiv [esp+8]; fmul [esp+8]; ret
    const auto original = [] { return code({0xd9, 0x44, 0x24, 0x04, 0xd8, 0x74, 0x24, 0x08, 0xd8, 0x4c, 0x24, 0x08, 0xc3}); };
    static addr set_word;                                  // fldcw [esp+4]; ret
    set_word = code({0xd9, 0x6c, 0x24, 0x04, 0xc3});
    double results[2][8];
    for (const bool nested : {false, true}) {
        const auto use = [&](addr f) {
            for (int p = 0; p < 2; ++p) {
                call(set_word, {p ? 0x27fu : 0x7fu});
                for (int i = 0; i < 300; ++i) {
                    const double v = port::Original<double(float, float)>::call(f, Convention::Cdecl, 1.0f + float(i % 8), 3.1f);
                    if (i < 8) results[p][i] = v;
                    else ASSERT_EQ(v, results[p][i % 8]) << p << " " << i;
                }
            }
            EXPECT_EQ(call(cdecl_thunk<calls_windows>("Calls"), {1}), 0x37fu); // host code that is no rewritten function
        };
        const Counts c = nested ? compare<&through_original, Convention::Cdecl>(original(), use) : compare<&quotient, Convention::Cdecl>(original(), use);
        EXPECT_EQ(c.compared, 1u);
        EXPECT_EQ(c.different, 0u);
        EXPECT_NE(std::memcmp(results[0], results[1], sizeof results[0]), 0); // the test can tell them apart
    }
    const addr f = code({0xc3});
    const port::Binding b[] = {port::bind<&calls_windows, Convention::Cdecl>(nullptr, f, "word")};
    port::install(b, port::Mode::Native);
    on_guest([&] {
        call(set_word, {0x7f});
        EXPECT_EQ(call(f, {1}), 0x7fu);
        EXPECT_EQ(g_word, 0x37fu);                         // Windows calls round as the rest of the host
    });
}

// A callback finds the stack as in the original: same place, same old contents.
addr g_callback;
int calls_back(int* self) { port::call_at_depth(8); port::Original<void(int*)>::call(g_callback, Convention::Cdecl, self); return 1; }
TEST_F(Compare, CallbackAtTheDepthOfTheOriginal) {
    g_callback = code({0x8b, 0x44, 0x24, 0x04, 0x89, 0x20, 0x8b, 0x4c, 0x24, 0xc0, 0x89, 0x48, 0x04, 0x89, 0x44, 0x24, 0xc0, 0xc3}); // mov eax,[esp+4]; mov [eax],esp; mov ecx,[esp-64]; mov [eax+4],ecx; mov [esp-64],eax; ret
    const addr f = code({0x51, 0xb8, 0, 0, 0, 0, 0xff, 0xd0, 0x59, 0xb8, 1, 0, 0, 0, 0xc3}); // push ecx; mov eax, callback; call eax; pop ecx; mov eax,1; ret
    std::memcpy(ptr(f + 2), &g_callback, 4);
    EXPECT_EQ(compare(places<&calls_back, At::Eax, At::Ecx>(f, "calls back"), [](addr at) { const addr object = alloc(64); for (int i = 0; i < 3; ++i) thiscall(at, object); }).different, 0u);
    EXPECT_NE(report_line("calls_back").find(" garbage=0 "), std::string::npos); // equal at once, without an excuse
}

// The same with a frame, and for a rewritten function that another one calls.
addr g_inner;
int aligned_frame(int* self) {
    const port::Frame frame = port::Frame::aligned(0x1c);
    frame.next_call(1);
    port::Original<void(int*)>::call(g_callback, Convention::Cdecl, self);
    return 1;
}
int plain_frame(int* self) {
    int result = 0;
    port::Frame::plain(4).inside(0, [&] { result = aligned_frame(self); });
    return result;
}
TEST_F(Compare, FramesOfTheOriginal) {
    g_callback = code({0x8b, 0x44, 0x24, 0x04, 0x89, 0x20, 0x8b, 0x4c, 0x24, 0xc0, 0x89, 0x48, 0x04, 0x89, 0x44, 0x24, 0xc0, 0xc3}); // as above
    g_inner = code({0x55, 0x8b, 0xec, 0x83, 0xe4, 0xf0, 0x83, 0xec, 0x1c, 0x51, 0xb8, 0, 0, 0, 0, 0xff, 0xd0, 0x8b, 0xe5, 0x5d, 0xb8, 1, 0, 0, 0, 0xc3});
    std::memcpy(ptr(g_inner + 11), &g_callback, 4);        // push ebp; mov ebp,esp; and esp,-16; sub esp,0x1c; push ecx; mov eax,callback; call eax; mov esp,ebp; pop ebp; mov eax,1; ret
    const addr outer = code({0x53, 0xb8, 0, 0, 0, 0, 0xff, 0xd0, 0x5b, 0xc3}); // push ebx; mov eax,inner; call eax; pop ebx; ret
    std::memcpy(ptr(outer + 2), &g_inner, 4);
    const auto use = [](addr at) { const addr object = alloc(64); for (int i = 0; i < 3; ++i) thiscall(at, object); };
    EXPECT_EQ(compare(places<&plain_frame, At::Eax, At::Ecx>(outer, "plain frame"), use).different, 0u);
    EXPECT_EQ(compare(places<&aligned_frame, At::Eax, At::Ecx>(g_inner, "aligned frame"), use).different, 0u);
    for (const char* const name : {"plain_frame", "aligned_frame"}) EXPECT_NE(report_line(name).find(" garbage=0 "), std::string::npos) << name;
}

// ---- garbage ---------------------------------------------------------------------------------------------
int fill(int* self) { self[0] = 5; self[1] = 0; port::garbage(&self[1], 4); return 1; }
int fill_and_hide_nothing(int* self) { self[0] = 5; self[1] = 0; return 1; }
TEST_F(Compare, GarbageIsNotCompared) {
    // mov dword [ecx],5; mov dword [ecx+4],7; mov eax,1; ret
    const auto original = [] { return code({0xc7, 0x01, 0x05, 0, 0, 0, 0xc7, 0x41, 0x04, 0x07, 0, 0, 0, 0xb8, 0x01, 0, 0, 0, 0xc3}); };
    const auto use = [](addr f) { const addr object = alloc(64); thiscall(f, object); EXPECT_NE(ref<uint32_t>(object + 4), 0u); };
    EXPECT_EQ(compare<&fill>(original(), use).different, 0u);
    EXPECT_EQ(compare<&fill_and_hide_nothing>(original(), use).different, 1u);
}
int fill_from_guest_stack(int* self) { // garbage where the original writes a constant
    port::push_stack(256);
    const guest::addr place = port::push_stack(0);
    self[0] = 5;
    self[1] = int(~guest::ref<uint32_t>(place)) | 0x100;
    port::pop_stack(256);
    return 1;
}
TEST_F(Compare, GarbageOfTheNewFunctionIsNoExcuse) {
    // mov dword [ecx],5; mov dword [ecx+4],7; mov eax,1; ret
    const addr f = code({0xc7, 0x01, 0x05, 0, 0, 0, 0xc7, 0x41, 0x04, 0x07, 0, 0, 0, 0xb8, 0x01, 0, 0, 0, 0xc3});
    EXPECT_EQ(compare<&fill_from_guest_stack>(f, [](addr at) { thiscall(at, alloc(64)); }).different, 1u);
}
int fill_wrong(int* self) { self[0] = 6; self[1] = 0; return 1; }
TEST_F(Compare, WhatTheOriginalDoesNotRepeatIsGarbage) {
    const auto use = [](addr f) { const addr object = alloc(64); for (int i = 0; i < 3; ++i) { thiscall(f, object); EXPECT_EQ(ref<int>(object), 5); EXPECT_NE(ref<uint32_t>(object + 4), 0u); } };
    // mov dword [ecx],5; mov [ecx+4],esp; mov eax,1; ret
    const auto address = [] { return code({0xc7, 0x01, 0x05, 0, 0, 0, 0x89, 0x61, 0x04, 0xb8, 0x01, 0, 0, 0, 0xc3}); };
    EXPECT_EQ(compare<&fill_and_hide_nothing>(address(), use).different, 0u);
    EXPECT_EQ(compare<&fill_wrong>(address(), use).different, 1u);
    // mov eax,[esp-64]; not eax; mov [ecx+4],eax; mov dword [ecx],5; mov eax,1; ret
    const auto old_stack = [] { return code({0x8b, 0x44, 0x24, 0xc0, 0xf7, 0xd0, 0x89, 0x41, 0x04, 0xc7, 0x01, 0x05, 0, 0, 0, 0xb8, 0x01, 0, 0, 0, 0xc3}); };
    EXPECT_EQ(compare<&fill_and_hide_nothing>(old_stack(), use).different, 0u);
    EXPECT_EQ(compare<&fill_wrong>(old_stack(), use).different, 1u);
}

// The original finds a positive number in an unset word and keeps the 0. Called from the C++ function it finds a negative one.
addr g_leave_negative, g_keep_smaller;
int calls_keep_smaller(int* self) {
    thiscall(g_leave_negative, to_guest(self));
    return int(thiscall(g_keep_smaller, to_guest(self)));
}
int calls_keep_smaller_wrong(int* self) { self[0] = 6; return calls_keep_smaller(self); }
TEST_F(Compare, TheSmallerOneOfANumberAndGarbageIsGarbage) {
    g_leave_negative = code({0xc7, 0x44, 0x24, 0xc0, 0, 0, 0x80, 0xbf, 0xc3}); // mov dword [esp-64],-1.0f; ret
    const addr leave_positive = code({0xc7, 0x44, 0x24, 0xc0, 0, 0, 0x80, 0x3f, 0xc3});
    // movss xmm0,[esp-64]; minss xmm0,[ecx+4]; movss [ecx+4],xmm0; mov eax,1; ret
    const auto keep_smaller = [] { return code({0xf3, 0x0f, 0x10, 0x44, 0x24, 0xc0, 0xf3, 0x0f, 0x5d, 0x41, 0x04, 0xf3, 0x0f, 0x11, 0x41, 0x04, 0xb8, 0x01, 0, 0, 0, 0xc3}); };
    g_keep_smaller = keep_smaller();
    const auto use = [&](addr f) {
        const addr object = alloc(64);
        ref<int>(object) = 5;
        ref<float>(object + 4) = 0;
        thiscall(leave_positive, object);
        thiscall(f, object);
        EXPECT_EQ(ref<float>(object + 4), 0.0f);           // that of the original
        calls_keep_smaller(ptr<int>(object));
        EXPECT_EQ(ref<float>(object + 4), -1.0f);          // the C++ function does get another one
    };
    EXPECT_EQ(compare<&calls_keep_smaller>(keep_smaller(), use).different, 0u);
    EXPECT_EQ(compare<&calls_keep_smaller_wrong>(keep_smaller(), use).different, 1u);
}

// The original looks for one particular number in an unset word. The C++ function acts as if it ran 0x40 bytes deeper, where that number lies.
template <int First, int Second> int finds_number(int* self) { self[0] = First; self[1] = Second; return 1; }
TEST_F(Compare, OneLeftoverIsAnExcuseOnlyForWhatTheOriginalWritesWithIt) {
    const addr leave = code({0xc7, 0x44, 0x24, 0x80, 0x78, 0x56, 0x34, 0x12, 0xc3}); // mov dword [esp-0x80],0x12345678; ret
    const auto original = [] { // mov dword [ecx],5; xor eax,eax; cmp dword [esp-0x40],0x12345678; setne al; inc eax; mov [ecx+4],eax; mov eax,1; ret
        return code({0xc7, 0x01, 0x05, 0, 0, 0, 0x33, 0xc0, 0x81, 0x7c, 0x24, 0xc0, 0x78, 0x56, 0x34, 0x12, 0x0f, 0x95, 0xc0, 0x40, 0x89, 0x41, 0x04, 0xb8, 0x01, 0, 0, 0, 0xc3});
    };
    const auto use = [&](addr f) {
        const addr object = alloc(64);
        thiscall(leave, object);
        thiscall(f, object);
        EXPECT_EQ(ref<int>(object), 5);
        EXPECT_EQ(ref<int>(object + 4), 2);
    };
    const addr equal = original();
    EXPECT_EQ((compare<&finds_number<5, 1>>(equal, use).different), 0u); // the number is found
    const std::string line = report_line(std::format("{:08x} test_function", equal));
    EXPECT_TRUE(line.contains(" garbage=0 ") && line.contains(" depth=1 ")) << line;
    EXPECT_EQ((compare<&finds_number<5, 3>>(original(), use).different), 1u); // no run of the original writes this
    EXPECT_EQ((compare<&finds_number<6, 1>>(original(), use).different), 1u); // one word excused, the other wrong
    EXPECT_EQ((compare<&finds_number<5, 1>>(original(), [](addr f) { thiscall(f, alloc(64)); }).different), 1u); // nobody has left the number
}

int fill_undefined(int* self) { self[0] = 5; ref<float>(to_guest(self + 1)) = port::undefined_number() * 2.0f + 1.0f; return 1; }
int set_always(int* self) { self[0] = 5; return 1; }
int add_nothing_at_all(int*) { return 1; }
int set_wrong(int* self) { self[0] = 6; return 1; }
TEST_F(Compare, WhatOnlyHappensWithAnEmptyStackIsGarbage) {
    // sub esp,64; cmp dword [esp+16],0; jne end; mov dword [ecx],5; end: add esp,64; mov eax,1; ret
    const auto original = [] { return code({0x83, 0xec, 0x40, 0x83, 0x7c, 0x24, 0x10, 0x00, 0x75, 0x06, 0xc7, 0x01, 0x05, 0, 0, 0, 0x83, 0xc4, 0x40, 0xb8, 0x01, 0, 0, 0, 0xc3}); };
    const auto use = [](uint8_t old) {
        return [old](addr f) {
            const addr object = alloc(64), end = port::push_stack(0);
            std::memset(ptr(end - 256), old, 256);         // what earlier calls left
            thiscall(f, object);
        };
    };
    EXPECT_EQ(compare<&set_always>(original(), use(0x11)).different, 0u);
    EXPECT_EQ(compare<&set_always>(original(), use(0)).different, 0u);
    EXPECT_EQ(compare<&add_nothing_at_all>(original(), use(0)).different, 0u); // nobody can say which of both is meant
    const auto never = code({0xb8, 0x01, 0, 0, 0, 0xc3});  // mov eax,1; ret
    EXPECT_EQ(compare<&set_wrong>(never, use(0)).different, 1u);
}
TEST_F(Compare, UndefinedNumbersAreGarbage) {
    // mov dword [ecx],5; mov dword [ecx+4],7; mov eax,1; ret
    const auto original = [] { return code({0xc7, 0x01, 0x05, 0, 0, 0, 0xc7, 0x41, 0x04, 0x07, 0, 0, 0, 0xb8, 0x01, 0, 0, 0, 0xc3}); };
    EXPECT_EQ(compare<&fill_undefined>(original(), [](addr f) { const addr object = alloc(64); thiscall(f, object); EXPECT_EQ(ref<int>(object + 4), 7); }).different, 0u);
    EXPECT_EQ(port::undefined_number(), 0.0f);
}
// A nested function leaves something on the stack, and the next one takes it for a variable of its own.
addr g_leaves, g_takes;
void leaves(int*) {}
int calls_both(int* self) {
    port::Original<void(int*)>::call(g_leaves, Convention::Cdecl, self);
    port::call_at_depth(8);
    port::Original<void(int*)>::call(g_takes, Convention::Cdecl, self);
    return 1;
}
TEST_F(Compare, GarbageOfANestedFunctionIsGarbage) {
    g_leaves = code({0xc7, 0x44, 0x24, 0xc0, 0x07, 0, 0, 0, 0xc3}); // mov dword [esp-64],7; ret
    g_takes = code({0x8b, 0x44, 0x24, 0x04, 0x8b, 0x4c, 0x24, 0xc0, 0x89, 0x48, 0x04, 0xc3}); // mov eax,[esp+4]; mov ecx,[esp-64]; mov [eax+4],ecx; ret
    const port::Binding b[] = {port::bind<&leaves, Convention::Cdecl>(nullptr, g_leaves, "leaves")};
    port::install(b, port::Mode::Check);
    // push ecx; call leaves; call takes; pop ecx; mov eax,1; ret. The C++ function calls the first one from another depth.
    const addr f = code({0x51, 0xb8, 0, 0, 0, 0, 0xff, 0xd0, 0xb8, 0, 0, 0, 0, 0xff, 0xd0, 0x59, 0xb8, 1, 0, 0, 0, 0xc3});
    std::memcpy(ptr(f + 2), &g_leaves, 4);
    std::memcpy(ptr(f + 9), &g_takes, 4);
    EXPECT_EQ(compare<&calls_both>(f, [](addr at) { thiscall(at, alloc(64)); }).different, 0u);
}

// ---- memory that the game gave back ---------------------------------------------------------------------
int fill_and_release(int* self) { self[0] = 5; self[1] = 0; port::block_released(to_guest(self + 1), 4); return 1; }
int fill_and_take_again(int* self) { fill_and_release(self); port::block_taken(to_guest(self), 8); return 1; }
int fill_and_release_too_little(int* self) { self[0] = 5; self[1] = 0; port::block_released(to_guest(self + 1), 3); return 1; }
int fill_and_take_part_again(int* self) { fill_and_release(self); port::block_taken(to_guest(self + 1), 1); return 1; }
addr g_release;
void release_nothing(int*) {}
int fill_and_release_by_the_original(int* self) { self[0] = 5; self[1] = 0; port::Original<void(int*)>::call(g_release, Convention::Cdecl, self + 1); return 1; }
TEST_F(Compare, FreeMemoryIsNotCompared) {
    // mov dword [ecx],5; mov dword [ecx+4],0x07000007; mov eax,1; ret
    const auto original = [] { return code({0xc7, 0x01, 0x05, 0, 0, 0, 0xc7, 0x41, 0x04, 0x07, 0, 0, 0x07, 0xb8, 0x01, 0, 0, 0, 0xc3}); };
    const auto use = [](addr f) { thiscall(f, alloc(64)); };
    EXPECT_EQ(compare<&fill_and_release>(original(), use).different, 0u);
    EXPECT_EQ(compare<&fill_and_take_again>(original(), use).different, 1u);
    EXPECT_EQ(compare<&fill_and_release_too_little>(original(), use).different, 1u);
    EXPECT_EQ(compare<&fill_and_take_part_again>(original(), use).different, 1u);
    g_release = code({0xc3, 0x90, 0x90, 0x90, 0x90});
    port::watch(g_release, [](const Call& c, bool after) { if (after) port::block_released(c.args[0], 4); });
    const port::Binding b[] = {port::bind<&release_nothing, Convention::Cdecl>(nullptr, g_release, "release")};
    port::install(b, port::Mode::Check);
    EXPECT_EQ(compare<&fill_and_release_by_the_original>(original(), use).different, 0u);
}

// ---- watched functions that XMN_PORT_ONLY leaves out ----------------------------------------------------------
addr g_left_out;
int g_heard = 0;
int never_entered(int*) { ADD_FAILURE() << "XMN_PORT_ONLY leaves this function out"; return 0; }
void install_left_out(const char* name, port::Mode mode, port::Watch watch) {
    g_left_out = code({0xb8, 0x2a, 0, 0, 0, 0xc3});       // mov eax,42; ret
    port::watch(g_left_out, watch);
    const port::Binding b[] = {port::bind<&never_entered, Convention::Cdecl>(nullptr, g_left_out, name)};
    setenv("XMN_PORT_ONLY", "something else", 1);
    port::install(b, mode);
    unsetenv("XMN_PORT_ONLY");
}
int fill_and_call_left_out(int* self) { self[0] = 5; self[1] = 0; port::Original<int(int*)>::call(g_left_out, Convention::Cdecl, self + 1); return 1; }
TEST_F(Compare, WatchOfAFunctionThatIsLeftOutStillMarks) {
    // mov dword [ecx],5; mov dword [ecx+4],0x07000007; mov eax,1; ret
    const auto original = [] { return code({0xc7, 0x01, 0x05, 0, 0, 0, 0xc7, 0x41, 0x04, 0x07, 0, 0, 0x07, 0xb8, 0x01, 0, 0, 0, 0xc3}); };
    const auto use = [](addr f) { thiscall(f, alloc(64)); };
    install_left_out("marks_nothing", port::Mode::Check, [](const Call&, bool) {});
    EXPECT_EQ(compare<&fill_and_call_left_out>(original(), use).different, 1u);
    install_left_out("marks_garbage", port::Mode::Check, [](const Call& c, bool after) { if (after) port::garbage(ptr(c.args[0]), 4); });
    EXPECT_EQ(compare<&fill_and_call_left_out>(original(), use).different, 0u);
    install_left_out("marks_released", port::Mode::Check, [](const Call& c, bool after) { if (after) port::block_released(c.args[0], 4); });
    EXPECT_EQ(compare<&fill_and_call_left_out>(original(), use).different, 0u);
}
TEST_F(Compare, OnlyTheOriginalOfAFunctionThatIsLeftOutRuns) {
    for (const port::Mode mode : {port::Mode::Native, port::Mode::Check}) {
        const port::Total before = port::report();
        install_left_out("left_out_and_watched", mode, [](const Call&, bool) { ++g_heard; });
        g_heard = 0;
        on_guest([] { for (int i = 0; i < 3; ++i) EXPECT_EQ(call(g_left_out, {alloc(64)}), 42u); });
        EXPECT_EQ(g_heard, 6);                             // before and after each call
        const port::Total after = port::report();
        EXPECT_EQ(after.functions, before.functions);
        EXPECT_EQ(after.never_called, before.never_called);
        EXPECT_EQ(after.compared, before.compared);
        EXPECT_TRUE(report_line("left_out_and_watched").empty());
    }
}

// ---- calls of DirectSound ------------------------------------------------------------------------------------------------------------
std::vector<std::string> g_reached_sound;                          // what DirectSound really got
uint32_t g_cursor;
template <uint32_t Arguments> void heard(Call& c) {
    std::string s = c.name;
    for (uint32_t i = 1; i <= Arguments; ++i) s += " " + std::to_string(c.args[i]);
    g_reached_sound.push_back(s);
    c.r.eax = 0;
}
void cursor_now(Call& c) {
    g_reached_sound.push_back("cursor");
    ref<uint32_t>(c.args[1]) = g_cursor += 10;             // goes on between two questions
    c.r.eax = 0;
}
addr g_samples_under_lock;
void lock_all(Call& c) {
    g_reached_sound.push_back("lock");
    ref<addr>(c.args[3]) = g_samples_under_lock;
    ref<uint32_t>(c.args[4]) = 16;
    c.r.eax = 0;
}
addr g_sound;                                              // the object
struct FakeSound {
    static inline addr table = 0;
    FakeSound() {
        if (!table) {
            table = alloc(24 * 4);
            for (uint32_t i = 0; i < 24; ++i) ref<addr>(table + i * 4) = make_thunk("other", &heard<0>, 4);
            ref<addr>(table + 9 * 4) = make_thunk("status", &cursor_now, 8);
            ref<addr>(table + 11 * 4) = make_thunk("lock", &lock_all, 32);
            ref<addr>(table + 19 * 4) = make_thunk("unlock", &heard<4>, 20);
            ref<addr>(table + 12 * 4) = make_thunk("play", &heard<3>, 16);
            ref<addr>(table + 15 * 4) = make_thunk("volume", &heard<1>, 8);
        }
        g_sound = alloc(16);
        ref<addr>(g_sound) = table;
        static addr others = alloc(24 * 4);
        port::compare_sound_calls([] { return port::SoundTables{table, others, others, others}; });
        g_reached_sound.clear();
        g_cursor = 0;
    }
    ~FakeSound() { port::compare_sound_calls(nullptr); }
};
struct Said { uint32_t slot; std::vector<uint32_t> arguments; };
addr says(const std::vector<Said>& calls, const std::vector<uint8_t>& then = {}) { // as tells(), `then`, mov eax,1; ret
    std::vector<uint8_t> b;
    const auto word = [&](uint32_t v) { for (int i = 0; i < 4; ++i) b.push_back(uint8_t(v >> i * 8)); };
    for (const Said& t : calls) {
        for (size_t i = t.arguments.size(); i-- > 0;) { b.push_back(0x68); word(t.arguments[i]); }
        b.push_back(0xb8); word(g_sound);
        for (const uint8_t v : {0x50, 0x8b, 0x08, 0xff, 0x91}) b.push_back(v);
        word(t.slot * 4);
    }
    b.insert(b.end(), then.begin(), then.end());
    for (const uint8_t v : {0xb8, 1, 0, 0, 0, 0xc3}) b.push_back(v);
    const addr a = alloc_code(b.size());
    std::memcpy(ptr(a), b.data(), b.size());
    return a;
}
template <class... A> void say(uint32_t slot, A... a) { port::Original<uint32_t(addr, A...)>::call(ref<addr>(ref<addr>(g_sound) + slot * 4), Convention::Stdcall, g_sound, a...); }
addr g_answer;
int says_the_same(int*) { say(9, g_answer); say(15, 5u); say(12, 0u, 0u, 1u); return 1; }
int says_too_little(int*) { say(9, g_answer); say(15, 5u); return 1; }
int says_in_another_order(int*) { say(9, g_answer); say(12, 0u, 0u, 1u); say(15, 5u); return 1; }
int says_another_number(int*) { say(9, g_answer); say(15, 6u); say(12, 0u, 0u, 1u); return 1; }
template <auto F> void expect_unheard(addr original, const std::vector<std::string>& once) {
    g_reached_sound.clear();
    EXPECT_EQ(compare<F>(original, [](addr f) { thiscall(f, alloc(64)); }).different, 1u);
    EXPECT_EQ(g_reached_sound, once);                              // the mistake does not reach DirectSound
}
TEST_F(Compare, CallsOfDirectSound) {
    const FakeSound d;
    g_answer = alloc(16);
    const auto original = [] { return says({{9, {g_answer}}, {15, {5}}, {12, {0, 0, 1}}}); };
    const std::vector<std::string> once{"cursor", "volume 5", "play 0 0 1"};
    const uint64_t before = port::report().sound_calls;
    const Counts c = compare<&says_the_same>(original(), [](addr f) { thiscall(f, alloc(64)); });
    EXPECT_EQ(c.compared, 1u);
    EXPECT_EQ(c.different, 0u);                            // a second question would have got another answer
    EXPECT_EQ(g_reached_sound, once);
    EXPECT_EQ(ref<uint32_t>(g_answer), 10u);
    EXPECT_EQ(port::report().sound_calls, before + 3);
    expect_unheard<&says_too_little>(original(), once);
    expect_unheard<&says_in_another_order>(original(), once);
    expect_unheard<&says_another_number>(original(), once);
}
void fill_under_lock(uint8_t last) {
    say(11, 0u, 16u, g_answer, g_answer + 4, 0u, 0u, 0u);
    std::memset(ptr(ref<addr>(g_answer)), 7, 15);
    ref<uint8_t>(ref<addr>(g_answer) + 15) = last;
    say(19, ref<addr>(g_answer), 16u, 0u, 0u);
}
int fills_the_same(int*) { fill_under_lock(7); return 1; }
int fills_one_byte_wrong(int*) { fill_under_lock(8); return 1; }
TEST_F(Compare, BytesUnderALockOfDirectSoundAreCompared) {
    const FakeSound d;
    g_answer = alloc(16);
    g_samples_under_lock = alloc(16);
    const addr at = g_samples_under_lock;
    std::vector<uint8_t> fill;                             // mov dword [at+i],07070707h
    for (uint32_t i = 0; i < 4; ++i) {
        fill.insert(fill.end(), {0xc7, 0x05});
        for (uint32_t k = 0; k < 4; ++k) fill.push_back(uint8_t((at + i * 4) >> (k * 8)));
        fill.insert(fill.end(), 4, 7);
    }
    const auto original = [&] { return says({{11, {0, 16, g_answer, g_answer + 4, 0, 0, 0}}, {19, {at, 16, 0, 0}}}, fill); };
    const auto use = [&](addr f) { std::memset(ptr(at), 0, 16); thiscall(f, alloc(64)); };
    const Counts same = compare<&fills_the_same>(original(), use);
    EXPECT_EQ(same.compared, 1u);
    EXPECT_EQ(same.different, 0u);
    EXPECT_EQ(compare<&fills_one_byte_wrong>(original(), use).different, 1u);
    EXPECT_EQ(ref<uint8_t>(at + 15), 7u);                  // the buffer keeps the bytes of the original
}
int plays_and_asks(int*) { say(12, 0u, 0u, 1u); say(9, g_answer); return 1; }
TEST_F(Compare, AnswerThatDependsOnAWrittenCallEndsTheComparison) {
    const FakeSound d;
    g_answer = alloc(16);
    const Counts c = compare<&plays_and_asks>(says({{12, {0, 0, 1}}, {9, {g_answer}}}), [](addr f) { thiscall(f, alloc(64)); });
    EXPECT_EQ(c.compared, 0u);
    EXPECT_EQ(g_reached_sound, (std::vector<std::string>{"play 0 0 1", "cursor"}));
}

// ---- calls of the Direct3D device ------------------------------------------------------------------------------------------------
struct Reached { std::string name; std::vector<uint32_t> words; bool operator==(const Reached&) const = default; };
std::vector<Reached> g_reached;                            // what the device really got
template <uint32_t Arguments, uint32_t Pointer = 99> void real_call(Call& c) {
    Reached r{c.name, {c.args + 1, c.args + 1 + Arguments}};
    if constexpr (Pointer < Arguments) {
        const uint32_t* const data = ptr<uint32_t>(r.words[Pointer]);
        r.words[Pointer] = 0;
        r.words.insert(r.words.end(), data, data + c.args[3] * 4);
    }
    g_reached.push_back(r);
    c.r.eax = 0;
}
struct Device {
    addr table = alloc(119 * 4), object = alloc(16), place = alloc(4);
    Device() {
        for (uint32_t i = 0; i < 119; ++i) ref<addr>(table + i * 4) = make_thunk("Unexpected", &real_call<0>, 4);
        ref<addr>(table + 17 * 4) = make_thunk("Present", &real_call<4>, 20);
        ref<addr>(table + 57 * 4) = make_thunk("SetRenderState", &real_call<2>, 12);
        ref<addr>(table + 81 * 4) = make_thunk("DrawPrimitive", &real_call<3>, 16);
        ref<addr>(table + 94 * 4) = make_thunk("SetVertexShaderConstantF", &real_call<3, 1>, 16);
        ref<addr>(object) = table;
        ref<addr>(place) = object;
        port::compare_device_calls(place);
        g_reached.clear();
    }
    ~Device() { port::compare_device_calls(0); }
};
struct Told { uint32_t slot; std::vector<uint32_t> arguments; };
addr g_device_place;
// push the arguments; mov eax,[place]; push eax; mov ecx,[eax]; call [ecx+slot*4] for each; then mov eax,1; ret
addr tells(const Device& d, const std::vector<Told>& calls) {
    std::vector<uint8_t> b;
    const auto word = [&](uint32_t v) { for (int i = 0; i < 4; ++i) b.push_back(uint8_t(v >> i * 8)); };
    for (const Told& t : calls) {
        for (size_t i = t.arguments.size(); i-- > 0;) { b.push_back(0x68); word(t.arguments[i]); }
        b.push_back(0xa1); word(d.place);
        for (const uint8_t v : {0x50, 0x8b, 0x08, 0xff, 0x91}) b.push_back(v);
        word(t.slot * 4);
    }
    for (const uint8_t v : {0xb8, 1, 0, 0, 0, 0xc3}) b.push_back(v);
    const addr a = alloc_code(b.size());
    std::memcpy(ptr(a), b.data(), b.size());
    g_device_place = d.place;
    return a;
}
template <class... A> void tell_device(uint32_t slot, A... a) {
    const addr device = ref<addr>(g_device_place);
    port::Original<uint32_t(addr, A...)>::call(ref<addr>(ref<addr>(device) + slot * 4), Convention::Stdcall, device, a...);
}
addr g_numbers;                                            // four floats, and the same ones at another place
int tells_the_same(int*) { tell_device(57, 7u, 1u); tell_device(94, 4u, g_numbers + 16, 1u); tell_device(81, 4u, 0u, 2u); return 1; }
int tells_wrong_value(int*) { tell_device(57, 7u, 2u); tell_device(94, 4u, g_numbers, 1u); tell_device(81, 4u, 0u, 2u); return 1; }
int tells_too_little(int*) { tell_device(57, 7u, 1u); tell_device(94, 4u, g_numbers, 1u); return 1; }
int tells_too_much(int*) { tells_the_same(nullptr); tell_device(57, 7u, 1u); return 1; }
int tells_in_wrong_order(int*) { tell_device(94, 4u, g_numbers, 1u); tell_device(57, 7u, 1u); tell_device(81, 4u, 0u, 2u); return 1; }
int tells_wrong_constant(int*) { tell_device(57, 7u, 1u); tell_device(94, 4u, g_numbers + 4, 1u); tell_device(81, 4u, 0u, 2u); return 1; }
TEST_F(Compare, CallsOfTheDevice) {
    const Device d;
    g_numbers = alloc(32);
    for (uint32_t i = 0; i < 8; ++i) ref<uint32_t>(g_numbers + i * 4) = 100 + i % 4;
    const auto original = [&] { return tells(d, {{57, {7, 1}}, {94, {4, g_numbers, 1}}, {81, {4, 0, 2}}}); };
    const auto use = [](addr f) { thiscall(f, alloc(64)); };
    const std::vector<Reached> once{{"SetRenderState", {7, 1}}, {"SetVertexShaderConstantF", {4, 0, 1, 100, 101, 102, 103}}, {"DrawPrimitive", {4, 0, 2}}};
    const uint64_t before = port::report().device_calls;
    const Counts c = compare<&tells_the_same>(original(), use); // the constants lie at another place
    EXPECT_EQ(c.compared, 1u);
    EXPECT_EQ(c.different, 0u);
    EXPECT_EQ(g_reached, once);                            // the calls of the original, once
    EXPECT_EQ(port::report().device_calls, before + 3);
    EXPECT_EQ(ref<addr>(d.object), d.table);
    for (const auto& wrong : {+[](addr f, const std::function<void(addr)>& u) { return compare<&tells_wrong_value>(f, u); }, +[](addr f, const std::function<void(addr)>& u) { return compare<&tells_too_little>(f, u); },
             +[](addr f, const std::function<void(addr)>& u) { return compare<&tells_too_much>(f, u); }, +[](addr f, const std::function<void(addr)>& u) { return compare<&tells_in_wrong_order>(f, u); },
             +[](addr f, const std::function<void(addr)>& u) { return compare<&tells_wrong_constant>(f, u); }}) {
        g_reached.clear();
        EXPECT_EQ(wrong(original(), use).different, 1u);
        EXPECT_EQ(g_reached, once);                        // the mistake does not reach the device
    }
}
int tells_and_shows(int*) { tell_device(57, 7u, 1u); tell_device(17, 0u, 0u, 0u, 0u); tell_device(57, 8u, 1u); return 1; }
TEST_F(Compare, OtherCallsOfTheDeviceEndTheComparison) {
    const Device d;
    const Counts c = compare<&tells_and_shows>(tells(d, {{57, {7, 1}}, {17, {0, 0, 0, 0}}, {57, {8, 1}}}), [](addr f) { thiscall(f, alloc(64)); });
    EXPECT_EQ(c.compared, 0u);
    EXPECT_EQ(g_reached, (std::vector<Reached>{{"SetRenderState", {7, 1}}, {"Present", {0, 0, 0, 0}}, {"SetRenderState", {8, 1}}})); // nothing lost, nothing twice
}
int tells_a_set_word(int*) { tell_device(57, 7u, 0u); return 1; }
int tells_a_wrong_state(int*) { tell_device(57, 9u, 0u); return 1; }
TEST_F(Compare, GarbageInCallsOfTheDevice) {
    const Device d;
    // push dword [esp-64]; push 7; mov eax,[place]; push eax; mov ecx,[eax]; call [ecx+57*4]; mov eax,1; ret: the value is what the stack holds
    const auto original = [&] {
        const addr f = alloc_code(64);
        const uint8_t b[] = {0xff, 0x74, 0x24, 0xc0, 0x6a, 0x07, 0xa1, 0, 0, 0, 0, 0x50, 0x8b, 0x08, 0xff, 0x91, 0xe4, 0, 0, 0, 0xb8, 1, 0, 0, 0, 0xc3};
        std::memcpy(ptr(f), b, sizeof b);
        std::memcpy(ptr(f + 7), &d.place, 4);
        g_device_place = d.place;
        return f;
    };
    const addr leave = code({0xc7, 0x44, 0x24, 0xc0, 0x2a, 0, 0, 0, 0xc3}); // mov dword [esp-64],42; ret
    const auto use = [&](addr f) { const addr object = alloc(64); thiscall(leave, object); thiscall(f, object); };
    EXPECT_EQ(compare<&tells_a_set_word>(original(), use).different, 0u);
    EXPECT_EQ(compare<&tells_a_wrong_state>(original(), use).different, 1u);
}

// ---- buffers ---------------------------------------------------------------------------------------------------------------------
struct Buffer { addr memory; uint32_t size, locks = 0, dirty = 0, ends = 0; std::vector<uint8_t> uploaded{}; };
int g_alive = 0, g_made = 0;                               // buffers
std::vector<std::string> g_buffer_calls;                   // that the device really got
template <class F> addr buffer_method(const char* name, uint32_t bytes, F) { return make_thunk(name, +[](Call& c) { F{}(c, *host_of<Buffer>(c.args[0])); }, bytes); }
addr buffer_table() {
    static const addr table = [] {
        std::array<addr, 14> t;
        t.fill(make_thunk("Unexpected", &real_call<0>, 4));
        t[1] = buffer_method("AddRef", 4, [](Call& c, Buffer&) { c.r.eax = ++ref<ComObject>(c.args[0]).refs; });
        t[2] = buffer_method("Release", 4, [](Call& c, Buffer& b) {
            g_buffer_calls.push_back("Release");
            if ((c.r.eax = --ref<ComObject>(c.args[0]).refs)) return;
            free(b.memory); delete &b; free(c.args[0]); --g_alive;
        });
        t[11] = buffer_method("Lock", 20, [](Call& c, Buffer& b) {
            ++b.locks;
            if (!(c.args[4] & 0x10)) { b.dirty = 1; b.ends = c.args[2] ? c.args[1] + c.args[2] : b.size; g_buffer_calls.push_back("Lock"); }
            ref<addr>(c.args[3]) = b.memory + c.args[1]; c.r.eax = 0;
        });
        t[12] = buffer_method("Unlock", 4, [](Call& c, Buffer& b) {
            c.r.eax = b.locks ? 0 : 0x8876086c;
            if (!b.locks || --b.locks || !b.dirty) return;
            b.dirty = 0; b.uploaded = {ptr<uint8_t>(b.memory), ptr<uint8_t>(b.memory) + b.ends}; g_buffer_calls.push_back("Unlock");
        });
        t[13] = buffer_method("GetDesc", 8, [](Call& c, Buffer& b) { const uint32_t d[] = {100, 6, 0, 1, b.size, 0}; std::memcpy(ptr(c.args[1]), d, sizeof d); c.r.eax = 0; });
        return make_vtable(t);
    }();
    return table;
}
void create_buffer(Call& c) {
    ++g_made;
    if (c.args[1] == 13) { ref<addr>(c.args[5]) = 0; c.r.eax = 0x8007000e; return; } // no memory
    ++g_alive;
    const addr o = make_com_object(buffer_table(), nullptr);
    auto* const b = new Buffer{alloc(c.args[1]), c.args[1]};
    ref<ComObject>(o).host = uint64_t(reinterpret_cast<uintptr_t>(b));
    ref<addr>(c.args[5]) = o;
    c.r.eax = 0;
}
struct Buffers : Device { Buffers() { ref<addr>(table + 26 * 4) = make_thunk("RealCreate", &create_buffer, 28); g_device_place = place; g_buffer_calls.clear(); } };
// The original of these tests is C++ as well, with code of the program in front: mov eax,thunk; jmp eax. Its name is one of the calls that a
// comparison takes for harmless.
template <void (*F)(int*)> addr as_original() {
    const addr thunk = make_thunk("GetACP", +[](Call& c) { F(ptr<int>(c.r.ecx)); c.r.eax = 1; }, 0), f = code({0xb8, 0, 0, 0, 0, 0xff, 0xe0});
    ref<addr>(f + 1) = thunk;
    return f;
}
uint32_t of_buffer(addr b, uint32_t slot) { return port::Original<uint32_t(addr)>::call(ref<addr>(ref<addr>(b) + slot * 4), Convention::Stdcall, b); }
addr locked(int* place, addr b, uint32_t flags = 0, uint32_t bytes = 0) {
    port::Original<uint32_t(addr, uint32_t, uint32_t, addr, uint32_t)>::call(ref<addr>(ref<addr>(b) + 11 * 4), Convention::Stdcall, b, 0u, bytes, to_guest(place), flags);
    const addr a = addr(*place);
    *place = 0;
    return a;
}
struct Plan { uint32_t size = 64, vertex = 7, flags = 0; bool unlocks = true; int creates = 1, releases = 0; };
template <Plan P> int makes(int* o) {
    for (int i = 0; i < P.creates; ++i) {
        const addr device = ref<addr>(g_device_place);
        o[i + 1] = int(port::Original<uint32_t(addr, uint32_t, uint32_t, uint32_t, uint32_t, addr, uint32_t)>::call(ref<addr>(ref<addr>(device) + 26 * 4), Convention::Stdcall, device, P.size, 0u, 0u, 1u, to_guest(o + 4 + i), 0u));
    }
    const addr b = addr(o[4]);
    if (!b) return 1;
    const addr m = locked(o, b, P.flags);
    for (uint32_t i = 0; i < 16; ++i) ref<uint32_t>(m + i * 4) = i;
    ref<uint32_t>(m + 20) = P.vertex;
    if (P.unlocks) of_buffer(b, 12);
    of_buffer(b, 1);
    o[8] = int(of_buffer(b, 2));
    for (int i = 0; i < P.releases; ++i) of_buffer(b, 2);
    return 1;
}
template <Plan P> void makes_only(int* o) { makes<P>(o); }
template <Plan P, Plan Q = Plan{}> Counts made() { // P: the new function, Q: the original
    return compare<&makes<P>>(as_original<&makes_only<Q>>(), [](addr f) { thiscall(f, alloc(64)); });
}
TEST_F(Compare, BuffersOfTheDevice) {
    const Buffers d;
    made<Plan{}>();                                        // the first ones only show where the methods of buffers are
    g_made = g_alive = 0;
    g_buffer_calls.clear();
    addr object = 0;
    const Counts c = compare<&makes<Plan{}>>(as_original<&makes_only<Plan{}>>(), [&](addr f) { thiscall(f, object = alloc(64)); });
    EXPECT_EQ(c.compared, 1u);
    EXPECT_EQ(c.different, 0u);
    EXPECT_EQ(g_made, 1);
    EXPECT_EQ(g_alive, 1);
    EXPECT_EQ(g_buffer_calls, (std::vector<std::string>{"Lock", "Unlock"}));
    const addr b = ref<addr>(object + 16);
    EXPECT_EQ(ref<ComObject>(b).refs, 1u);
    EXPECT_EQ(ref<uint32_t>(object + 32), 1u);             // the count that Release gave back
    const Buffer& host = *host_of<Buffer>(b);
    EXPECT_EQ(host.locks, 0u);
    ASSERT_EQ(host.uploaded.size(), 64u);
    EXPECT_EQ(host.uploaded[20], 7);
    EXPECT_EQ(host.uploaded[24], 6);
    on_guest([&] { EXPECT_EQ(of_buffer(b, 2), 0u); });
    EXPECT_EQ(g_alive, 0);
}
template <Plan P> void finds(const char* what) {
    SCOPED_TRACE(what);
    const int alive = g_alive, made_before = g_made;
    g_buffer_calls.clear();
    const Counts c = made<P>();
    EXPECT_EQ(c.compared, 1u);
    EXPECT_EQ(c.different, 1u);
    EXPECT_EQ(g_made, made_before + 1);                    // nothing twice, nothing lost: the device has what the original did
    EXPECT_EQ(g_alive, alive + 1);
    EXPECT_EQ(g_buffer_calls, (std::vector<std::string>{"Lock", "Unlock"}));
}
TEST_F(Compare, MistakesWithBuffers) {
    const Buffers d;
    made<Plan{}>();
    finds<Plan{.vertex = 8}>("a wrong vertex");
    finds<Plan{.unlocks = false}>("Unlock is missing");
    finds<Plan{.flags = 0x2000}>("other flags");
    finds<Plan{.creates = 2}>("one too many");
    finds<Plan{.size = 128}>("another description");
    finds<Plan{.releases = 1}>("released once too often");
}
TEST_F(Compare, BuffersThatCannotBeMade) {
    const Buffers d;
    made<Plan{}>();
    g_made = g_alive = 0;
    const Counts c = made<Plan{.size = 13}, Plan{.size = 13}>();
    EXPECT_EQ(c.compared, 1u);
    EXPECT_EQ(c.different, 0u);
    EXPECT_EQ(g_made, 1);
    EXPECT_EQ(g_alive, 0);
}
TEST_F(Compare, ReleasedBuffers) {                         // goes at the end, once
    const Buffers d;
    made<Plan{}>();
    g_made = g_alive = 0;
    const Counts c = made<Plan{.releases = 1}, Plan{.releases = 1}>();
    EXPECT_EQ(c.compared, 1u);
    EXPECT_EQ(c.different, 0u);
    EXPECT_EQ(g_made, 1);
    EXPECT_EQ(g_alive, 0);
}
int locks_only(int* o) { ref<uint32_t>(locked(o, addr(o[1])) + 8) = 5; return 1; }
void locks_only_original(int* o) { locks_only(o); }
int unlocks_only(int* o) { of_buffer(addr(o[1]), 12); return 1; }
void unlocks_only_original(int* o) { unlocks_only(o); }
TEST_F(Compare, LocksThatStayOpen) {
    const Buffers d;
    made<Plan{}>();
    const addr place = alloc(64), object = alloc(64), device = ref<addr>(d.place);
    on_guest([&] { port::Original<uint32_t(addr, uint32_t, uint32_t, uint32_t, uint32_t, addr, uint32_t)>::call(ref<addr>(d.table + 26 * 4), Convention::Stdcall, device, 32u, 0u, 0u, 1u, place, 0u); });
    const addr b = ref<addr>(object + 4) = ref<addr>(place);
    const Counts first = compare<&locks_only>(as_original<&locks_only_original>(), [&](addr f) { thiscall(f, object); });
    EXPECT_EQ(first.compared, 1u);
    EXPECT_EQ(first.different, 0u);
    EXPECT_EQ(host_of<Buffer>(b)->locks, 1u);              // as the original left it
    const Counts then = compare<&unlocks_only>(as_original<&unlocks_only_original>(), [&](addr f) { thiscall(f, object); });
    EXPECT_EQ(then.compared, 1u);
    EXPECT_EQ(then.different, 0u);
    EXPECT_EQ(host_of<Buffer>(b)->locks, 0u);
    ASSERT_EQ(host_of<Buffer>(b)->uploaded.size(), 32u);
    EXPECT_EQ(host_of<Buffer>(b)->uploaded[8], 5);
}

// ---- shaders and the viewport ------------------------------------------------------------------------------------------------------
int g_shaders = 0;
struct Shaders : Device {
    Shaders() {
        for (const uint32_t slot : {86u, 91u}) ref<addr>(table + slot * 4) = make_thunk("RealCreate", +[](Call& c) { ++g_shaders; ref<addr>(c.args[2]) = make_com_object(table_of_nothing(), nullptr); c.r.eax = 0; }, 12);
        ref<addr>(table + 47 * 4) = make_thunk("RealSetViewport", +[](Call& c) { viewport = ref<std::array<uint32_t, 6>>(c.args[1]); c.r.eax = 0; }, 8);
        ref<addr>(table + 48 * 4) = make_thunk("RealGetViewport", +[](Call& c) { ref<std::array<uint32_t, 6>>(c.args[1]) = viewport; c.r.eax = 0; }, 8);
        g_device_place = place;
        g_shaders = 0;
        viewport = {1, 2, 3, 4, 5, 6};
    }
    static addr table_of_nothing() { static const addr t = make_vtable(std::array{make_thunk("Unexpected", &real_call<0>, 4)}); return t; }
    static inline std::array<uint32_t, 6> viewport;
};
template <uint32_t Token, bool AfterEnd = false> int makes_shader(int* o) { // version, a comment that holds the end mark, one token, the end
    const uint32_t code[] = {0xfffe0101, 0x0001fffe, 0x0000ffff, AfterEnd ? 7u : Token, 0x0000ffff, AfterEnd ? Token : 0u};
    std::memcpy(o + 4, code, sizeof code);
    tell_device(91, to_guest(o + 4), to_guest(o + 1));
    std::memset(o + 4, 0, sizeof code);
    return 1;
}
template <uint32_t Token> void shader_original(int* o) { makes_shader<Token>(o); }
TEST_F(Compare, NewShaders) {
    const Shaders d;
    const auto use = [](addr f) { thiscall(f, alloc(64)); };
    const Counts same = compare<&makes_shader<7>>(as_original<&shader_original<7>>(), use);
    EXPECT_EQ(same.compared, 1u);
    EXPECT_EQ(same.different, 0u);
    EXPECT_EQ(g_shaders, 1);
    EXPECT_EQ(compare<&makes_shader<8>>(as_original<&shader_original<7>>(), use).different, 1u); // another token
    EXPECT_EQ((compare<&makes_shader<9, true>>(as_original<&shader_original<7>>(), use).different), 0u); // behind the end nobody looks
    EXPECT_EQ(g_shaders, 3);
}
template <uint32_t Offset> int makes_declaration(int* o) {
    const uint32_t elements[] = {0u, 2u, Offset << 16, 5u, 0xffu, 17u};
    std::memcpy(o + 4, elements, sizeof elements);
    tell_device(86, to_guest(o + 4), to_guest(o + 1));
    std::memset(o + 4, 0, sizeof elements);
    return 1;
}
template <uint32_t Offset> void declaration_original(int* o) { makes_declaration<Offset>(o); }
TEST_F(Compare, NewVertexDeclarations) {
    const Shaders d;
    const auto use = [](addr f) { thiscall(f, alloc(64)); };
    const Counts same = compare<&makes_declaration<12>>(as_original<&declaration_original<12>>(), use);
    EXPECT_EQ(same.compared, 1u);
    EXPECT_EQ(same.different, 0u);
    EXPECT_EQ(compare<&makes_declaration<16>>(as_original<&declaration_original<12>>(), use).different, 1u);
    EXPECT_EQ(g_shaders, 2);
}
template <uint32_t X> int asks_for_viewport(int* o) {
    tell_device(48, to_guest(o));                          // the device's own
    o[8] = int(X);
    tell_device(47, to_guest(o + 8));
    tell_device(48, to_guest(o + 16));                     // the one just set, although the device does not have it yet
    return o[16];
}
template <uint32_t X> void viewport_original(int* o) { asks_for_viewport<X>(o); }
TEST_F(Compare, Viewport) {
    const Shaders d;
    addr object = 0;
    const auto use = [&](addr f) { thiscall(f, object = alloc(128)); };
    Shaders::viewport = {1, 2, 3, 4, 5, 6};
    const Counts same = compare<&asks_for_viewport<1>>(as_original<&viewport_original<1>>(), use);
    EXPECT_EQ(same.compared, 1u);
    EXPECT_EQ(same.different, 0u);
    EXPECT_EQ(ref<uint32_t>(object + 4), 2u);
    EXPECT_EQ(ref<uint32_t>(object + 64), 1u);
    EXPECT_EQ(Shaders::viewport, (std::array<uint32_t, 6>{1, 0, 0, 0, 0, 0}));
    EXPECT_EQ(compare<&asks_for_viewport<9>>(as_original<&viewport_original<1>>(), use).different, 1u);
}

int g_page_calls[2];
addr g_import;                                             // of VirtualAlloc, then VirtualFree
template <uint32_t Value, uint32_t Bytes = 0x10000> int uses_pages(int* o) {
    const addr p = port::Original<addr(addr, uint32_t, uint32_t, uint32_t)>::call(ref<addr>(g_import), Convention::Stdcall, 0u, Bytes, 0x3000u, 4u);
    o[1] = int(p);
    o[2] = ref<int>(p + 0x8000);                           // empty for both
    ref<uint32_t>(p + 0x8000) = Value;
    o[3] = ref<int>(p + 0x8000);
    port::Original<uint32_t(addr, uint32_t, uint32_t)>::call(ref<addr>(g_import + 4), Convention::Stdcall, p, 0u, 0x8000u);
    return 1;
}
template <uint32_t Value> void pages_original(int* o) { uses_pages<Value>(o); }
TEST_F(Compare, PagesOfMemory) {
    const Shaders d;
    static bool once = false;
    if (!std::exchange(once, true)) {
        g_import = alloc(8);
        ref<addr>(g_import) = make_thunk("RealVirtualAlloc", +[](Call& c) { ++g_page_calls[0]; c.r.eax = alloc_pages(c.args[1]); }, 16);
        ref<addr>(g_import + 4) = make_thunk("RealVirtualFree", +[](Call& c) { ++g_page_calls[1]; free_pages(c.args[0], 0x10000); c.r.eax = 1; }, 12);
        export_symbol("kernel32", "VirtualAlloc", ref<addr>(g_import));
        export_symbol("kernel32", "VirtualFree", ref<addr>(g_import + 4));
        port::compare_page_calls(0, g_import);
        port::compare_page_calls(1, g_import + 4);
    }
    const auto use = [](addr f) { thiscall(f, alloc(64)); };
    g_page_calls[0] = g_page_calls[1] = 0;
    const Counts same = compare<&uses_pages<7>>(as_original<&pages_original<7>>(), use);
    EXPECT_EQ(same.compared, 1u);
    EXPECT_EQ(same.different, 0u);
    EXPECT_EQ(g_page_calls[0], 1);
    EXPECT_EQ(g_page_calls[1], 1);
    EXPECT_EQ(compare<&uses_pages<8>>(as_original<&pages_original<7>>(), use).different, 1u);
    EXPECT_EQ((compare<&uses_pages<7, 0x20000>>(as_original<&pages_original<7>>(), use).different), 1u);
    EXPECT_EQ(g_page_calls[0], 3);
    EXPECT_EQ(g_page_calls[1], 3);
}

// ---- objects of the device: their users are counted in guest memory, the object itself stands outside ----
bool g_object_lives;
addr releases() {
    static const addr t = make_thunk("obj_release", +[](Call& c) {
        c.r.eax = --ref<uint32_t>(c.args[0]);
        if (!c.r.eax && host_event("last release")) g_object_lives = false;
    }, 4);
    return t;
}
template <uint32_t Times> int leaves_object(int* o) {
    for (uint32_t i = 0; i < Times; ++i) o[1] = port::Original<int(addr)>::call(releases(), Convention::Stdcall, addr(o[0]));
    return 1;
}
template <uint32_t Times> void leaves_original(int* o) { leaves_object<Times>(o); }
struct ObjectWithUsers {
    addr users = alloc(4), user = alloc(64);
    explicit ObjectWithUsers(uint32_t n) { ref<uint32_t>(users) = n; ref<addr>(user) = users; g_object_lives = true; }
    auto use() const { return [at = user](addr f) { thiscall(f, at); }; }
};
TEST_F(Compare, UsersOfAnObject) {
    const ObjectWithUsers o(3);
    const Counts n = compare<&leaves_object<1>>(as_original<&leaves_original<1>>(), o.use());
    EXPECT_EQ(n.compared, 1u);
    EXPECT_EQ(n.different, 0u);
    EXPECT_EQ(ref<uint32_t>(o.users), 2u);                 // counted once, not twice
    EXPECT_TRUE(g_object_lives);
}
TEST_F(Compare, LastUserOfAnObjectEndsTheComparison) {
    const ObjectWithUsers o(1);
    const Counts n = compare<&leaves_object<1>>(as_original<&leaves_original<1>>(), o.use());
    EXPECT_EQ(n.compared, 0u);
    EXPECT_EQ(ref<uint32_t>(o.users), 0u);
    EXPECT_FALSE(g_object_lives);
}
TEST_F(Compare, OnlyTheNewFunctionIsTheLastUser) {
    const ObjectWithUsers o(2);
    const Counts n = compare<&leaves_object<2>>(as_original<&leaves_original<1>>(), o.use());
    EXPECT_EQ(n.compared, 1u);
    EXPECT_EQ(n.different, 1u);
    EXPECT_EQ(ref<uint32_t>(o.users), 1u);                 // as the original left it
    EXPECT_TRUE(g_object_lives);
}
addr make_surface() {
    static const addr table = make_vtable(std::array{make_thunk("Unexpected", &real_call<0>, 4), make_thunk("obj_add_ref", +[](Call& c) { c.r.eax = ++ref<ComObject>(c.args[0]).refs; }, 4)});
    return make_com_object(table, nullptr);
}
template <uint32_t Which> int draws_into(int* o) {         // o[0], o[1]: surfaces
    tell_device(37, 0u, uint32_t(o[Which]));
    tell_device(38, 0u, to_guest(o + 4));
    return 1;
}
template <uint32_t Which> void into_original(int* o) { draws_into<Which>(o); }
TEST_F(Compare, RenderTargets) {
    const Shaders d;
    static uint32_t targets;
    targets = 0;
    ref<addr>(d.table + 37 * 4) = make_thunk("RealSetRenderTarget", +[](Call& c) { ++targets; c.r.eax = 0; }, 12);
    const addr o = alloc(64), first = make_surface(), second = make_surface();
    ref<addr>(o) = first;
    ref<addr>(o + 4) = second;
    const auto use = [o](addr f) { thiscall(f, o); };
    const Counts same = compare<&draws_into<0>>(as_original<&into_original<0>>(), use);
    EXPECT_EQ(same.compared, 1u);
    EXPECT_EQ(same.different, 0u);
    EXPECT_EQ(ref<addr>(o + 16), first);                   // what was set a moment ago, though the device has not heard of it
    EXPECT_EQ(ref<ComObject>(first).refs, 2u);
    EXPECT_EQ(compare<&draws_into<1>>(as_original<&into_original<0>>(), use).different, 1u);
    EXPECT_EQ(ref<ComObject>(first).refs, 3u);
    EXPECT_EQ(ref<ComObject>(second).refs, 1u);
    EXPECT_EQ(targets, 2u);                                // once for each comparison
}
} // namespace
