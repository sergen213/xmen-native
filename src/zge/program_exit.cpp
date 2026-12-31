#include "zge/program_exit.h"
#include <algorithm>
#include <mutex>
#include <vector>

namespace xmn::zge {
namespace {
std::mutex g_mutex;                                     // the loading thread registers, too
std::vector<port::addr> g_functions;
} // namespace

int at_exit(port::addr function) {
    const std::lock_guard lock(g_mutex);
    // Each registration is the destructor of one object; check mode may run the function that registers it more than once.
    if (std::ranges::find(g_functions, function) == g_functions.end()) g_functions.push_back(function);
    return 0;
}
void run_exit_functions() {
    for (;;) {
        port::addr function;
        {
            const std::lock_guard lock(g_mutex);
            if (g_functions.empty()) return;
            function = g_functions.back();
            g_functions.pop_back();
        }
        guest::call(function);
    }
}
void exit_program(int32_t code) {
    run_exit_functions();
    guest::request_exit(uint32_t(code));
    guest::exit_thread(uint32_t(code));
}
} // namespace xmn::zge
