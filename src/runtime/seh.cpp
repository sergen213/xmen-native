// Structured exceptions. The game's compiler wraps most functions in catch blocks, and its catch-all blocks also see
// hardware faults, so both kinds must reach the guest's handler chain.
#include "core/log.h"
#include "runtime/internal.h"
#include <csignal>
#include <sys/syscall.h>
#include <unistd.h>

extern "C" {
extern const uint8_t xmn_seh32_begin[], xmn_seh32_raise[], xmn_seh32_unwind[], xmn_seh32_fault[], xmn_seh32_unhandled_slot[], xmn_seh32_end[];
}
namespace xmn::guest {
namespace {
addr g_code = 0;
void unhandled(Call& c) {
    const uint32_t* record = ptr<uint32_t>(c.args[0]);
    report_unhandled(record[0], record[3]);
    request_exit(record[0]);
    exit_thread(record[0]);
}
// NOLINTNEXTLINE(clang-analyzer-security.PointerSub): all labels stand in one block of assembler code
addr at(const uint8_t* label) { return g_code + addr(label - xmn_seh32_begin); }
} // namespace

void init_seh() {
    const size_t size = size_t(xmn_seh32_end - xmn_seh32_begin); // NOLINT(clang-analyzer-security.PointerSub): as above
    g_code = alloc_code(size);
    std::memcpy(ptr(g_code), xmn_seh32_begin, size);
    ref<addr>(at(xmn_seh32_unhandled_slot)) = make_thunk("unhandled exception", &unhandled, 0);
    export_symbol("kernel32", "RaiseException", at(xmn_seh32_raise));
    export_symbol("kernel32", "RtlUnwind", at(xmn_seh32_unwind));
}

// Runs on the signal stack with the host's FS base.
bool dispatch_fault(Thread* t, int sig, const siginfo_t* info, ucontext_t* uc) {
    auto& g = uc->uc_mcontext.gregs;
    const addr esp = addr(g[REG_RSP]);
    const addr low = t->stack_base + 0x2000;
    if (!g_code || esp < low || esp > t->stack_base + t->stack_size || ref<addr>(addr(t->teb)) == 0xffffffff) return false;
    uint32_t code = 0xc0000005;
    if (sig == SIGFPE) {
        switch (info->si_code) {
        case FPE_INTDIV: code = 0xc0000094; break;
        case FPE_FLTDIV: code = 0xc000008e; break;
        case FPE_FLTOVF: code = 0xc0000091; break;
        case FPE_FLTUND: code = 0xc0000093; break;
        case FPE_FLTRES: code = 0xc000008f; break;
        default: code = 0xc0000090;
        }
        uc->uc_mcontext.fpregs->swd &= uint16_t(~0x80ff); // still pending, it would fault again at the next x87 instruction, even in the host
    }
    else if (sig == SIGILL) code = 0xc000001d;
    else if (sig == SIGTRAP) return false;
    constexpr uint32_t record_bytes = 80, context_bytes = 716;
    const addr context = (esp - 64 - context_bytes) & ~15u, record = context - record_bytes;
    std::memset(ptr(record), 0, record_bytes + context_bytes);
    uint32_t* r = ptr<uint32_t>(record);
    r[0] = code; r[3] = addr(g[REG_RIP]);
    if (code == 0xc0000005) { r[4] = 2; r[5] = uint32_t(g[REG_ERR] >> 1 & 1); r[6] = uint32_t(reinterpret_cast<uintptr_t>(info->si_addr)); }
    const auto put = [&](uint32_t offset, uint32_t v) { ref<uint32_t>(context + offset) = v; };
    put(0, 0x10007);
    put(0x9c, uint32_t(g[REG_RDI])); put(0xa0, uint32_t(g[REG_RSI])); put(0xa4, uint32_t(g[REG_RBX])); put(0xa8, uint32_t(g[REG_RDX]));
    put(0xac, uint32_t(g[REG_RCX])); put(0xb0, uint32_t(g[REG_RAX])); put(0xb4, uint32_t(g[REG_RBP])); put(0xb8, uint32_t(g[REG_RIP]));
    put(0xc0, uint32_t(g[REG_EFL])); put(0xc4, esp);
    const addr sp = record - 8;
    ref<addr>(sp) = record;
    ref<addr>(sp + 4) = context;
    g[REG_RSP] = sp;
    g[REG_RIP] = at(xmn_seh32_fault);
    g[REG_EFL] &= ~0x500; // no single step, forward direction
    return true;
}
} // namespace xmn::guest
