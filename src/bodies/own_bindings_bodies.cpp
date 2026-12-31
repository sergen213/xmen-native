// Slice 3 (docs/physics.md): bodies, motions and the world. Until Havok stops stepping, they are only compared beside its own, when
// XMN_BODY_COMPARE names a file.
#include "bodies/body_compare.h"
#include "core/log.h"
#include <cstdlib>

namespace xmn::bodies {
namespace {
const char* report_path() {
    static const char* const path = std::getenv("XMN_BODY_COMPARE");
    return path && *path ? path : nullptr;
}
} // namespace

bool comparing() { return report_path() != nullptr; }
void install_bodies() {
    if (!report_path()) return;
    beside::start();
    port::install(beside::bindings(), port::Mode::Native);
    log::info(log::Cat::App, "our bodies and world are compared beside Havok's: {}", report_path());
}
void report_bodies() {
    if (report_path()) beside::write(report_path());
}
} // namespace xmn::bodies
