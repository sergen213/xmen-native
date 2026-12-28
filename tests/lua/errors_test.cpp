// An error inside a protected call, raised below code of the program: the code here is written by hand and stands for it.
#include "lua/errors.h"
#include "lua/object.h"
#include "runtime/guest.h"
#include "runtime/internal.h"
#include "runtime/sync.h"
#include <gtest/gtest.h>
#include <vector>

using namespace xmn;
using guest::addr;

namespace {
addr g_state, g_function, g_nested;
int32_t g_status[3];
bool g_went_on;

// What a function of the program calls: lua_error, as far as the path of the error goes.
void raise_call(guest::Call& c) { lua::throw_status(guest::ptr<lua::State>(c.args[0]), int32_t(c.args[1])); }

void run_calls(guest::Call& c) {
    lua::State* l = guest::ptr<lua::State>(g_state);
    g_status[0] = lua::run_protected(l, g_nested, nullptr); // an outer protected call with an inner one that fails
    g_status[1] = lua::run_protected(l, g_function, guest::ptr(5));
    g_status[2] = lua::run_protected(l, g_nested, nullptr);
    c.r.eax = 7;
}
void nested_call(guest::Call&) {
    lua::State* l = guest::ptr<lua::State>(g_state);
    const int32_t inner = lua::run_protected(l, g_function, guest::ptr(3));
    g_went_on = inner == 3 && l->error_jump == 1;          // still protected by the outer one
}

void put(std::vector<uint8_t>& v, uint32_t x) {
    for (int i = 0; i < 4; ++i) v.push_back(uint8_t(x >> (8 * i)));
}
addr code(const std::vector<uint8_t>& bytes) {
    const addr f = guest::alloc_code(bytes.size());
    std::copy(bytes.begin(), bytes.end(), guest::ptr<uint8_t>(f));
    return f;
}
} // namespace

TEST(LuaErrors, LeaveAProtectedCallThroughCodeOfTheProgram) {
    guest::init_memory();
    guest::init_thunks();
    guest::install_signal_handlers();
    guest::init_seh();
    g_state = guest::alloc(sizeof(lua::State));
    const addr raise = guest::make_thunk("raise", &lua::caught<raise_call>, 0);
    g_nested = guest::make_thunk("nested", &lua::caught<nested_call>, 0);
    // A function (state, status) with an exception handler and a saved register, as compiled code has them:
    //   push ebp; mov ebp,esp; push ebx; push handler; push fs:[0]; mov fs:[0],esp; push [ebp+12]; push [ebp+8];
    //   mov eax,raise; call eax; ud2
    std::vector<uint8_t> f{0x55, 0x89, 0xe5, 0x53, 0x68};
    put(f, code({0xb8, 1, 0, 0, 0, 0xc3}));                // a handler that only passes on (ExceptionContinueSearch)
    f.insert(f.end(), {0x64, 0xff, 0x35, 0, 0, 0, 0, 0x64, 0x89, 0x25, 0, 0, 0, 0, 0xff, 0x75, 12, 0xff, 0x75, 8, 0xb8});
    put(f, raise);
    f.insert(f.end(), {0xff, 0xd0, 0x0f, 0x0b});
    g_function = code(f);
    // mov eax,run_calls; call eax; mov ebx,fs:[0]; cmp ebx,-1; je +2; xor eax,eax; ret 4
    std::vector<uint8_t> start{0xb8};
    put(start, guest::make_thunk("run_calls", &run_calls, 0));
    start.insert(start.end(), {0xff, 0xd0, 0x64, 0x8b, 0x1d, 0, 0, 0, 0, 0x83, 0xfb, 0xff, 0x74, 2, 0x31, 0xc0, 0xc2, 4, 0});
    const uint32_t thread = guest::create_thread(code(start), 0, 0, false, nullptr);
    const uint32_t threads[] = {thread};
    ASSERT_EQ(guest::wait_objects(threads, false, 5000), 0u);
    EXPECT_EQ(guest::handles().as<guest::ThreadObject>(thread)->exit_code(), 7u); // the chain of handlers is empty again
    EXPECT_EQ(g_status[0], 0);
    EXPECT_EQ(g_status[1], 5);
    EXPECT_EQ(g_status[2], 0);
    EXPECT_TRUE(g_went_on);
    EXPECT_EQ(guest::ref<lua::State>(g_state).error_jump, 0u);
}
