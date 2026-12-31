#include "core/log.h"
#include "runtime/internal.h"
#include "runtime/sync.h"
#include <array>
#include <asm/ldt.h>
#include <asm/prctl.h>
#include <atomic>
#include <csignal>
#include <cstdlib>
#include <ctime>
#include <mutex>
#include <pthread.h>
#include <sys/auxv.h>
#include <sys/mman.h>
#include <sys/syscall.h>
#include <unistd.h>
#include <utility>
#include <vector>

namespace xmn::guest {
extern "C" { __attribute__((visibility("hidden"))) extern uint32_t xmn_has_fsgsbase; }
namespace {
struct ThunkInfo { const char* name; Handler handler; uint32_t arg_bytes; };
constexpr uint32_t kMaxThunks = 32768;
std::array<ThunkInfo, kMaxThunks> g_thunks;
std::atomic<uint32_t> g_thunk_count{0};
addr g_tramp_thunk = 0, g_return_stub = 0;
thread_local Thread* t_thread = nullptr;
thread_local uint32_t t_host_error = 0;
std::atomic<uint32_t> g_next_id{0x100};
std::mutex g_ldt_mutex;
std::vector<int> g_ldt_free;
int g_ldt_next = 0;
addr g_peb = 0;
bool g_trace = false;

std::atomic<bool> g_exited{false}, g_crashed{false};
std::atomic<uint32_t> g_exit_code{0};
void (*g_crash_hook)(const char*) = nullptr;
bool (*g_write_filter)(uint64_t, ucontext_t*) = nullptr;
bool g_protection_keys = false;
bool (*g_trap_filter)(ucontext_t*) = nullptr;
void (*g_call_observer)(const char*) = nullptr;
std::atomic<std::time_t> g_last_fault_time{0};
Direct g_direct = Direct::Off;
void (*g_unbound)(addr, const char*) = nullptr;
std::atomic<uint64_t> g_entered{0}, g_left{0};

// The thunk that a call of this address ends in, or -1: it lies in the code that make_thunk() wrote, perhaps behind jumps (bound and hooked
// functions) or an import's jump through its table. Everything else is code that only the segment can run.
int32_t thunk_at(addr at) {
    for (int hop = 0; hop < 4; ++hop) {
        const bool own = at - kCodeBase < kCodeSize;
        if (!own && !module_at(at)) break;
        const uint8_t* const p = ptr<uint8_t>(at);
        if (own && p[0] == 0x68 && p[5] == 0xea && ref<uint32_t>(at + 6) == g_tramp_thunk) return int32_t(ref<uint32_t>(at + 1));
        if (p[0] == 0xe9) at += 5 + ref<uint32_t>(at + 1);
        else if (p[0] == 0xff && p[1] == 0x25) at = ref<addr>(ref<addr>(at + 2));
        else break;
    }
    return -1;
}

uint16_t x87_word() { uint16_t word; asm volatile("fnstcw %0" : "=m"(word)); return word; }
void load_x87_word(uint16_t word) { asm volatile("fldcw %0" : : "m"(word)); }

// Runs a host function for the caller whose registers are in the frame, esp at the first argument. Returns what it removes from the stack.
uint32_t dispatch(Thread* t, CpuState* frame, uint32_t index) {
    Regs* const r = &frame->r;
    const ThunkInfo& info = g_thunks[index];
    t->last_call = info.name;
    if (g_exited.load(std::memory_order_relaxed)) { // the process is going away; stop at the next host call
        t->exit_code = g_exit_code;
        exit_thread(t->exit_code);
    }
    CpuState* const outer = std::exchange(t->frame, frame);
    const char* const caller = std::exchange(t->running, info.name);
    Call c{*r, ptr<uint32_t>(r->esp), info.name, frame->xmm};
    if (g_call_observer) [[unlikely]] g_call_observer(info.name);
    if (g_trace) [[unlikely]] {
        const uint32_t from = r->eip;
        std::string args;
        for (uint32_t i = 0; i < std::max(info.arg_bytes / 4, 1u); ++i) args += std::format("{}{:x}", i ? "," : "", c.args[i]);
        info.handler(c);
        std::fprintf(stderr, "%x:%s(%s)=%x from %x\n", t->id, info.name, args.c_str(), r->eax, from);
    } else info.handler(c);
    t->frame = outer;
    t->running = caller;
    return info.arg_bytes;
}

// Into the segment with these registers, until the return stub.
void enter(Thread* t, CpuState& f) {
    g_entered.fetch_add(1, std::memory_order_relaxed);
    CpuState* const frame = t->frame;
    const char* const running = t->running;
    // The way out loads the host's x87 control word. Rewritten functions (src/port) run with that of the game and go on with it.
    const bool as_game = x87_word() == t->guest_cw;
    xmn_enter(t, &f);
    t->frame = frame;
    t->running = running;
    if (as_game) load_x87_word(t->guest_cw);
}

// The same without the segment. f.r.esp: at the return address, as for enter().
void run_direct(Thread* t, CpuState& f, uint32_t index) {
    const uint16_t word = x87_word();
    const bool as_game = word == t->guest_cw;
    load_x87_word(t->host_cw);
    f.r.esp += 4;                                          // the thunk sees the arguments behind the return address
    f.r.eip = g_return_stub;
    f.r.esp += dispatch(t, &f, index);
    load_x87_word(as_game ? t->guest_cw : word);
    if (f.r.eip != g_return_stub) [[unlikely]] enter(t, f); // a hook that goes on somewhere else
}

int set_ldt(int index, addr base) {
    user_desc d{};
    d.entry_number = unsigned(index);
    d.base_addr = base; d.limit = 0xfffff; d.seg_32bit = 1; d.limit_in_pages = 1; d.useable = 1;
    if (syscall(SYS_modify_ldt, 0x11, &d, sizeof d) != 0) return -1;
    return (index << 3) | 7;
}

void emit_far_jump(uint8_t*& p, addr target) {
    *p++ = 0xea; std::memcpy(p, &target, 4); p += 4;
    *p++ = 0x33; *p++ = 0;
}
addr make_long_trampoline(void (*fn)()) { // 64-bit: movabs r11, fn; jmp r11
    const addr a = alloc_code(16);
    uint8_t* p = ptr<uint8_t>(a);
    p[0] = 0x49; p[1] = 0xbb;
    const uint64_t f = uint64_t(reinterpret_cast<uintptr_t>(fn));
    std::memcpy(p + 2, &f, 8);
    p[10] = 0x41; p[11] = 0xff; p[12] = 0xe3;
    return a;
}

bool attach(Thread* t) {
    t->teb = alloc_pages(0x10000);
    t->stack_base = alloc_pages(t->stack_size);
    if (!t->teb || !t->stack_base) return false;
    const addr teb = addr(t->teb);
    int index;
    {
        std::lock_guard lock(g_ldt_mutex);
        if (g_ldt_free.empty()) index = g_ldt_next++;
        else { index = g_ldt_free.back(); g_ldt_free.pop_back(); }
        const int sel = set_ldt(index, teb);
        if (sel < 0) {
            log::error(log::Cat::Compat, "modify_ldt failed ({}). 32-bit segments are required: check that the kernel has "
                       "CONFIG_MODIFY_LDT_SYSCALL and that no sandbox filters it.", std::strerror(errno));
            return false;
        }
        t->selector = uint32_t(sel);
    }
    ref<uint32_t>(teb + 0x00) = 0xffffffff;                      // end of the SEH chain
    ref<uint32_t>(teb + 0x04) = t->stack_base + t->stack_size;
    ref<uint32_t>(teb + 0x08) = t->stack_base;
    ref<uint32_t>(teb + 0x18) = teb;
    ref<uint32_t>(teb + 0x20) = uint32_t(getpid());
    ref<uint32_t>(teb + 0x24) = t->id;
    ref<uint32_t>(teb + 0x2c) = teb + 0x1000;
    ref<uint32_t>(teb + 0x30) = g_peb;
    ref<uint64_t>(teb + kTebThread) = uint64_t(reinterpret_cast<uintptr_t>(t));
    syscall(SYS_arch_prctl, ARCH_GET_FS, &t->host_fs);
    if (!xmn_has_fsgsbase) return true;
    // Load the selector once so its limit and type are valid; afterwards only the base is switched.
    asm volatile("mov %0, %%fs\n wrfsbase %1" : : "r"(t->selector), "r"(t->host_fs));
    return true;
}
void detach(Thread* t) {
    asm volatile("mov %0, %%fs" : : "r"(0));
    syscall(SYS_arch_prctl, ARCH_SET_FS, t->host_fs);
    { std::lock_guard lock(g_ldt_mutex); g_ldt_free.push_back(int(t->selector >> 3)); }
    if (t->stack_base) free_pages(t->stack_base, t->stack_size);
    if (t->teb) free_pages(addr(t->teb), 0x10000);
    if (t->altstack) {
        stack_t off{}; off.ss_flags = SS_DISABLE;
        sigaltstack(&off, nullptr);
        std::free(t->altstack);
    }
}

struct StartArgs { Thread* thread; ThreadObject* object; std::vector<std::pair<addr, addr>> dlls; };
// Where a call_landing() waits.
struct Landing { jmp_buf env; uint64_t host_rsp; CpuState* frame; const char* running; };

// The thread's own function, until it returns or exit_thread() jumps back to here.
void run_thread(Thread* t, const StartArgs& start) {
    jmp_buf root;
    t->root = &root;
    if (_setjmp(root)) {
        asm volatile("fninit");
        return;                                            // t->exit_code is set
    }
    for (auto [base, entry] : start.dlls) call(entry, {base, 1, 1});
    CpuState frame{};
    Regs& r = frame.r;
    r.esp = t->stack_base + t->stack_size - 64;
    ref<uint32_t>(r.esp) = return_stub();
    ref<uint32_t>(r.esp + 4) = t->param;
    r.eflags = 0x202;
    const int32_t index = g_direct != Direct::Off ? thunk_at(t->entry) : -1;
    if (index >= 0) run_direct(t, frame, uint32_t(index));
    else {
        if (g_unbound) g_unbound(t->entry, "thread start");
        r.eip = t->entry;
        enter(t, frame);
    }
    t->exit_code = r.eax;
}

void* thread_main(void* arg) {
    std::unique_ptr<StartArgs> start(static_cast<StartArgs*>(arg));
    Thread* t = start->thread;
    t_thread = t;
    setup_altstack(t);
    const bool ok = attach(t);
    if (!ok) request_exit(3);
    if (ok) {
        start->object->wait_resumed();
        run_thread(t, *start);
    }
    const uint32_t code = t->exit_code;
    const bool main = t->is_main;
    detach(t);
    t_thread = nullptr;
    delete t;
    // Last, because whoever waits for this may end the process and with it the structures that detach() needs.
    if (main) request_exit(code);
    start->object->finish(code);
    start->object->release();
    return nullptr;
}

uint32_t spawn(addr entry, addr param, uint32_t stack, bool suspended, uint32_t* id, bool is_main, std::vector<std::pair<addr, addr>> dlls) {
    if (!init_memory()) return 0;
    init_thunks();
    auto* t = new Thread;
    t->id = g_next_id.fetch_add(4);
    t->entry = entry; t->param = param;
    t->stack_size = std::max<uint32_t>((stack + 0xffff) & ~0xffffu, 0x100000);
    t->is_main = is_main;
    if (id) *id = t->id;
    auto* object = new ThreadObject(suspended);
    t->object = object;
    object->id = t->id;
    const uint32_t handle = handles().add(object);     // takes one reference
    object->retain();                                  // the running thread's reference
    pthread_attr_t attr;
    pthread_attr_init(&attr);
    pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);
    pthread_attr_setstacksize(&attr, 2 << 20);
    pthread_t p;
    const int rc = pthread_create(&p, &attr, thread_main, new StartArgs{t, object, std::move(dlls)});
    pthread_attr_destroy(&attr);
    if (rc) { log::error(log::Cat::Compat, "cannot start guest thread: {}", std::strerror(rc)); handles().close(handle); return 0; }
    return handle;
}

// ---- faults ------------------------------------------------------------------------------------------
constexpr size_t kAltSize = 64 * 1024;
struct sigaction g_previous[65];

// Runs with the guest's FS base when the fault happened in guest code, so nothing here may touch TLS
// (including the stack protector) until the host base is back.
__attribute__((no_stack_protector, no_sanitize("address"))) bool on_signal(int sig, siginfo_t* info, void* uc_void) {
    Thread* t = *reinterpret_cast<Thread**>(reinterpret_cast<uintptr_t>(__builtin_frame_address(0)) & ~(kAltSize - 1));
    asm volatile("syscall" : : "a"(158), "D"(0x1002), "S"(t->host_fs) : "rcx", "r11", "memory");
    auto* uc = static_cast<ucontext_t*>(uc_void);
    const auto& g = uc->uc_mcontext.gregs;
    const uint16_t cs = uint16_t(g[REG_CSGSFS]);
    std::string report = std::format("signal {} ({}) at {:#x}, address {:#x}, thread {:#x}, {} code, last host call {}\n", sig, sigabbrev_np(sig),
        uint64_t(g[REG_RIP]), uint64_t(reinterpret_cast<uintptr_t>(info->si_addr)), t->id, cs == 0x23 ? "guest" : "host", t->last_call);
    addr esp = 0;
    if (cs == 0x23) {
        esp = addr(g[REG_RSP]);
        report += std::format("  eip {}\n  eax {:08x} ebx {:08x} ecx {:08x} edx {:08x} esi {:08x} edi {:08x} ebp {:08x} esp {:08x}\n", describe(addr(g[REG_RIP])),
            uint32_t(g[REG_RAX]), uint32_t(g[REG_RBX]), uint32_t(g[REG_RCX]), uint32_t(g[REG_RDX]), uint32_t(g[REG_RSI]), uint32_t(g[REG_RDI]), uint32_t(g[REG_RBP]), esp);
    }     else if (t->frame) {
        const Regs& r = interrupted_frame(t).r;
        esp = r.esp;
        report += std::format("  called from {}\n", describe(r.eip));
    }
    if (esp >= t->stack_base && esp < t->stack_base + t->stack_size) {
        report += "  stack:";
        int shown = 0;
        for (addr a = esp & ~3u; a < t->stack_base + t->stack_size && shown < 24; a += 4) {
            const addr v = ref<addr>(a);
            const Module* m = module_at(v);
            if (!m || v < m->base + 0x1006) continue;
            const uint8_t* c = ptr<uint8_t>(v);
            if (c[-5] == 0xe8 || c[-6] == 0xff || c[-3] == 0xff || c[-2] == 0xff) { report += " " + describe(v); ++shown; }
        }
        report += '\n';
    }
    if (cs == 0x23 && !g_exited && dispatch_fault(t, sig, info, uc)) { // the game's own handlers may deal with it
        static std::atomic<int> count{0};
        if (count.fetch_add(1) < 50) log::warn(log::Cat::Compat, "the game raised a fault: {}", report);
        g_last_fault_time = std::time(nullptr);
        return true;
    }
    if (g_crashed.exchange(true)) { signal(sig, SIG_DFL); return false; }
    log::error(log::Cat::Compat, "guest process fault: {}", report);
    if (g_crash_hook) g_crash_hook(report.c_str());
    if (cs == 0x23) { // stop this guest thread, keep the host alive to show the message and exit cleanly
        g_exit_code = 0xc0000005;
        g_exited = true;
        sigset_t none; sigemptyset(&none);
        for (;;) sigsuspend(&none);
    }
    sigaction(sig, &g_previous[sig], nullptr); // a host bug: let the default action produce a core
    return false;
}
} // namespace

void report_unhandled(uint32_t code, addr where) {
    const std::string report = std::format("unhandled exception {:#x} at {}", code, describe(where));
    log::error(log::Cat::Compat, "{}", report);
    g_exit_code = code; // request_exit() keeps the code of a crash
    g_crashed = true;
    if (g_crash_hook) g_crash_hook(report.c_str());
}
void setup_altstack(Thread* t) {
    t->altstack = std::aligned_alloc(kAltSize, kAltSize);
    *static_cast<Thread**>(t->altstack) = t;
    stack_t ss{};
    ss.ss_sp = static_cast<char*>(t->altstack) + 64;
    ss.ss_size = kAltSize - 64;
    sigaltstack(&ss, nullptr);
}
// Not a lambda: the attributes would not reach the function that the kernel calls, and with a protected stack it begins by reading
// through FS, which may still be the guest's.
__attribute__((no_stack_protector, no_sanitize("address"))) void on_fault(int s, siginfo_t* i, void* u) {
    if (g_protection_keys) asm volatile("wrpkru" : : "a"(0), "c"(0), "d"(0)); // the kernel starts handlers without access to guest memory
    // Error code: 2 a write, 0x20 refused by a protection key.
    if (s == SIGSEGV && g_write_filter && static_cast<ucontext_t*>(u)->uc_mcontext.gregs[REG_ERR] & 0x22 && g_write_filter(uint64_t(reinterpret_cast<uintptr_t>(i->si_addr)), static_cast<ucontext_t*>(u))) return;
    if (s == SIGTRAP && g_trap_filter && g_trap_filter(static_cast<ucontext_t*>(u))) return;
    const auto sp = reinterpret_cast<uintptr_t>(__builtin_frame_address(0));
    stack_t ss;
    long rc;
    asm volatile("syscall" : "=a"(rc) : "0"(131L), "D"(0L), "S"(&ss) : "rcx", "r11", "memory");
    const auto lo = reinterpret_cast<uintptr_t>(ss.ss_sp);
    if (rc == 0 && ss.ss_size == kAltSize - 64 && sp >= lo && sp < lo + ss.ss_size) {
        if (on_signal(s, i, u)) { // after on_signal's locals are gone: their destructors need the host's TLS
            const Thread* t = *reinterpret_cast<Thread**>(sp & ~(kAltSize - 1));
            asm volatile("mov %0, %%fs" : : "r"(t->selector)); // ARCH_SET_FS cleared the selector; the LDT entry has the TEB's base
        }
    }
    else sigaction(s, &g_previous[s], nullptr);
}
void install_signal_handlers() {
    static std::once_flag once;
    std::call_once(once, [] {
        // The handler is only correct on guest threads; others keep the previous disposition through the wrapper.
        struct sigaction sa{};
        sa.sa_sigaction = &on_fault;
        sa.sa_flags = SA_SIGINFO | SA_ONSTACK | SA_NODEFER;
        for (int s : {SIGSEGV, SIGBUS, SIGILL, SIGFPE, SIGTRAP}) sigaction(s, &sa, &g_previous[s]);
    });
}

void init_thunks() {
    static std::once_flag once;
    std::call_once(once, [] {
        xmn_has_fsgsbase = (getauxval(AT_HWCAP2) & 2) != 0; // HWCAP2_FSGSBASE
        g_trace = std::getenv("XMN_TRACE") != nullptr;
        g_tramp_thunk = make_long_trampoline(&xmn_thunk_entry);
        const addr leave = make_long_trampoline(&xmn_leave_entry);
        g_return_stub = alloc_code(16);
        uint8_t* p = ptr<uint8_t>(g_return_stub);
        emit_far_jump(p, leave);
        g_peb = alloc_pages(0x10000);
        ref<uint32_t>(g_peb + 0x08) = 0x400000;
    });
}
addr return_stub() { return g_return_stub; }

addr make_thunk(const char* name, Handler h, uint32_t arg_bytes) {
    if (!init_memory()) return 0;
    init_thunks();
    const uint32_t i = g_thunk_count.fetch_add(1);
    if (i >= kMaxThunks) { log::error(log::Cat::Compat, "out of thunks"); return 0; }
    g_thunks[i] = {name, h, arg_bytes};
    const addr a = alloc_code(12);
    uint8_t* p = ptr<uint8_t>(a);
    *p++ = 0x68; std::memcpy(p, &i, 4); p += 4;
    emit_far_jump(p, g_tramp_thunk);
    return a;
}

extern "C" uint32_t xmn_dispatch(Thread* t, CpuState* frame, uint32_t index) { // from xmn_thunk_entry: out of the segment
    g_left.fetch_add(1, std::memory_order_relaxed);
    return dispatch(t, frame, index);
}

void set_direct(Direct mode) { g_direct = mode; }
Direct direct_mode() { return g_direct; }
Crossings crossings() { return {g_entered.load(std::memory_order_relaxed), g_left.load(std::memory_order_relaxed)}; }
void set_unbound_observer(void (*o)(addr, const char*)) { g_unbound = o; }

Thread* current() { return t_thread; }
addr current_teb() { return t_thread ? addr(t_thread->teb) : 0; }
uint32_t open_current_thread() { if (!t_thread) return 0; t_thread->object->retain(); return handles().add(t_thread->object); }
void set_x87_control(uint16_t word) { if (t_thread) t_thread->guest_cw = word; }
void set_page_observer(void (*)(const char*)); // memory.cpp
void set_host_call_observer(void (*o)(const char*)) { g_call_observer = o; set_page_observer(o); }
bool (*g_event_filter)(const char*) = nullptr;
void set_host_event_filter(bool (*f)(const char*)) { g_event_filter = f; }
bool host_event(const char* name) { return !g_event_filter || g_event_filter(name); }
void set_write_filter(bool (*f)(uint64_t, ucontext_t*)) { g_write_filter = f; }
void allow_protection_keys() { g_protection_keys = true; }
void set_trap_filter(bool (*f)(ucontext_t*)) { g_trap_filter = f; }
bool on_guest_thread() { return t_thread != nullptr; }
addr caller_address() { return t_thread && t_thread->frame ? interrupted_frame(t_thread).r.eip : 0; }
uint32_t current_thread_id() { return t_thread ? t_thread->id : 0; }
uint32_t last_error() { return t_thread ? ref<uint32_t>(addr(t_thread->teb) + 0x34) : t_host_error; }
void set_last_error(uint32_t e) { (t_thread ? ref<uint32_t>(addr(t_thread->teb) + 0x34) : t_host_error) = e; }

void run_guest(addr fn, CpuState& f, std::span<const uint32_t> args) {
    Thread* t = t_thread;
    // Below the caller's part of the guest stack, or at the top of one that has not run yet.
    const addr top = t->frame ? interrupted_frame(t).r.esp - 8 : t->stack_base + t->stack_size - 64;
    addr sp = ((top - 64) & ~3u) - addr(args.size() * 4); // the callers in the game do not align more either
    if (t->call_depth) sp = interrupted_frame(t).r.esp - (std::exchange(t->call_depth, 0) - 1);
    uint32_t* a = ptr<uint32_t>(sp);
    for (uint32_t v : args) *a++ = v;
    sp -= 4;
    ref<uint32_t>(sp) = g_return_stub;
    f.r.esp = sp; f.r.eip = fn;
    fill_stack_before_call(*t, sp);
    if (g_direct != Direct::Off) {
        if (const int32_t index = thunk_at(fn); index >= 0) return run_direct(t, f, uint32_t(index));
        if (g_unbound) g_unbound(fn, t->running);
    }
    enter(t, f);
}
uint32_t call_landing(addr fn, std::initializer_list<uint32_t> args, uint64_t& level) {
    Thread* const t = t_thread;
    Landing landing{.env = {}, .host_rsp = t->host_rsp, .frame = t->frame, .running = t->running};
    const uint16_t word = x87_word();
    const bool as_game = word == t->guest_cw;
    level = uint64_t(reinterpret_cast<uintptr_t>(&landing));
    if (_setjmp(landing.env)) {                            // end_host_level(): the frames above are gone
        t->host_rsp = landing.host_rsp;
        t->frame = landing.frame;
        t->running = landing.running;
        asm volatile("fninit");                            // whatever they left on the x87 stack
        load_x87_word(as_game ? t->guest_cw : word);
        return 0;
    }
    return call(fn, args);
}
void end_host_level(uint64_t level) { _longjmp(reinterpret_cast<Landing*>(uintptr_t(level))->env, 1); }
uint32_t thiscall(addr fn, uint32_t ecx, std::initializer_list<uint32_t> args) {
    CpuState f{};
    f.r.ecx = ecx;
    run_guest(fn, f, {args.begin(), args.size()});
    return f.r.eax;
}
uint32_t call(addr fn, std::initializer_list<uint32_t> args) { return thiscall(fn, 0, args); }

uint32_t create_thread(addr entry, addr param, uint32_t stack, bool suspended, uint32_t* id) { return spawn(entry, param, stack, suspended, id, false, {}); }

void exit_thread(uint32_t code) {
    Thread* t = t_thread;
    t->exit_code = code;
    _longjmp(*t->root, 1);
}

void check_terminated() { if (t_thread && t_thread->object && t_thread->object->terminated.load(std::memory_order_relaxed)) exit_thread(0); }

bool start_main(const Module& m, uint32_t stack, std::string& error) {
    install_signal_handlers();
    std::vector<std::pair<addr, addr>> dlls;
    extern void collect_dll_entries(std::vector<std::pair<addr, addr>>&);
    collect_dll_entries(dlls);
    if (!spawn(m.entry, 0, stack, false, nullptr, true, std::move(dlls))) { error = "cannot start the game's main thread"; return false; }
    return true;
}
void request_exit(uint32_t code) {
    static std::atomic<bool> claimed{false};
    if (claimed.exchange(true)) return;
    if (!g_crashed) g_exit_code = code;               // before the flag: has_exited() reads both
    g_exited = true;
    wake_all_waiters();
}
bool has_exited(uint32_t* code) {
    if (!g_exited) return false;
    if (code) *code = g_exit_code;
    return true;
}
bool crashed() { return g_crashed; }
void set_crash_hook(void (*h)(const char*)) { g_crash_hook = h; }
} // namespace xmn::guest
