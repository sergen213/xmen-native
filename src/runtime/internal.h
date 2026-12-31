#pragma once
#include "runtime/guest.h"
#include <csetjmp>
#include <csignal>
#include <span>
#include <ucontext.h>
#include <vector>

namespace xmn::guest {
// Layout shared with switch.S.
struct Thread {
    uint64_t host_rsp = 0;      // 0   host stack to use when the guest calls out
    uint64_t host_fs = 0;       // 8   glibc's FS base
    uint64_t teb = 0;           // 16  guest FS base
    uint16_t host_cw = 0x37f;   // 24  loaded at every way out of the guest
    uint16_t guest_cw = 0x27f;  // 26  Windows starts threads with 53-bit x87 precision
    uint32_t selector = 0;      // 28  LDT selector for the TEB
    CpuState* frame = nullptr;  // registers of the innermost call of a host function; null: none yet
    const char* running = "thread start"; // name of that function
    jmp_buf* root = nullptr;    // in the thread's first host frame, for exit_thread
    uint32_t id = 0;
    addr entry = 0, param = 0;
    addr stack_base = 0;
    uint32_t stack_size = 0;
    uint32_t exit_code = 0;
    uint32_t call_depth = 0;    // for the next call into the guest: 1 + distance of its arguments below those of the interrupted call, or 0: anywhere
    bool is_main = false;
    const char* last_call = "";
    void* altstack = nullptr;
    class ThreadObject* object = nullptr;
};
static_assert(offsetof(Thread, selector) == 28);

extern "C" {
void xmn_enter(Thread*, CpuState*);         // runs the guest at r.eip until it reaches the return stub; the frame then holds its registers
void xmn_thunk_entry();
void xmn_leave_entry();
uint32_t xmn_dispatch(Thread*, CpuState*, uint32_t index);
extern uint32_t xmn_has_fsgsbase;
}

// Registers of the caller of the innermost host function, whether it came out of the segment or was called directly. Only while one runs.
inline CpuState& interrupted_frame(const Thread* t) { return *t->frame; } // NOLINT(clang-analyzer-core.uninitialized.UndefReturn): not null then

constexpr addr kImageBase = 0x00400000;                          // up to kCodeBase: reserved for the main executable
constexpr addr kCodeBase = 0x08000000, kCodeSize = 0x02000000;   // thunks, hook trampolines
constexpr addr kArenaBase = 0x10000000, kArenaEnd = 0x7f000000;  // heap, stacks, TEBs, relocated DLLs
constexpr addr kDllEnd = 0x11000000;                             // [kArenaBase, kDllEnd) is only given out on request: DLLs prefer 0x10000000
constexpr uint32_t kTebThread = 0xf70;                           // TEB slot holding the Thread*

addr alloc_code(size_t bytes);
addr return_stub();
void init_thunks();
Thread* current();
void install_signal_handlers();
void setup_altstack(Thread*);
void init_seh();                                                 // seh.cpp
void fill_stack_before_call(const Thread&, addr esp);            // stack_fill.cpp; esp: of the call about to be made
bool dispatch_fault(Thread*, int sig, const siginfo_t*, ucontext_t*); // redirects the guest to its exception handlers
void report_unhandled(uint32_t code, addr where);
// In strict mode: a call that enters the segment. caller: name of the host function that makes it.
void set_unbound_observer(void (*)(addr target, const char* caller));

// ---- for the comparison of rewritten functions (src/port) ----
struct Pages { addr first, last; };
std::vector<Pages> executable_pages();                           // given out by alloc_pages with execute permission
constexpr addr arena_end() { return kArenaEnd; }
// Asked first about every write fault or breakpoint, on any thread; true = go on. Must not use thread-local data.
void set_write_filter(bool (*)(uint64_t where, ucontext_t*));    // also sees reads that a protection key refused
void allow_protection_keys();                                    // from now on fault handlers begin with access to all memory
void set_page_watcher(void (*)(Pages, bool executable));         // after pages were mapped anew or became code; must not allocate guest memory
void set_trap_filter(bool (*)(ucontext_t*));
void set_host_call_observer(void (*)(const char* name));         // sees every host call before it runs, and page allocations
void set_host_event_filter(bool (*)(const char* name));          // decides for host_event(); without one everything goes on
struct HeapMark { addr free[64 + 8 * 11], bump, bump_end; };     // what the heap keeps outside guest memory
HeapMark mark_heap();
void restore_heap(const HeapMark&);
void watch_released_blocks(std::vector<Pages>*);                  // while set, collects every block given back to the heap
bool is_released(addr block);
// Runs the function with these registers (esp and eip are set here) and leaves them as it returned. The x87 stack passes through both ways.
void run_guest(addr fn, CpuState&, std::span<const uint32_t> args);
} // namespace xmn::guest
