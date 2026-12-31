// Slice 4 (docs/physics.md): joints and ragdolls. The end of the skeleton made for a ragdoll's bodies only frees memory and runs as ours; the rest
// is compared beside Havok's while it steps, when XMN_RAGDOLL_COMPARE names a file.
#include "bodies/body_compare.h"
#include "bodies/own_bindings.h"
#include "bodies/ragdoll_compare.h"
#include "bodies/ragdoll_objects.h"
#include "core/log.h"
#include "zge/bind.h"
#include <cstdlib>

namespace xmn::bodies {
namespace {
const char* report_path() {
    static const char* const path = std::getenv("XMN_RAGDOLL_COMPARE");
    return path && *path ? path : nullptr;
}
constexpr port::Binding kRewrites[] = {port::function<&delete_skeleton>(0x717ac0, "bodies::delete_skeleton")};
} // namespace

bool comparing_ragdolls() { return report_path() && comparing(); }
void install_ragdolls() {
    port::install(kRewrites, port::mode_from_environment());
    if (!report_path()) return;
    if (!comparing()) {
        log::error(log::Cat::App, "XMN_RAGDOLL_COMPARE needs XMN_BODY_COMPARE, whose bodies the joints hold");
        return;
    }
    port::install(ragdolls::bindings(), port::Mode::Native);
    log::info(log::Cat::App, "our joints and ragdolls are compared beside Havok's: {}", report_path());
}
void report_ragdolls() {
    if (comparing_ragdolls()) ragdolls::write(report_path());
}
} // namespace xmn::bodies
