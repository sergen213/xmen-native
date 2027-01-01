// Slice 3 (docs/physics.md): bodies, motions and the world. Until Havok stops stepping, they are only compared beside its own, when
// XMN_BODY_COMPARE names a file.
#include "bodies/body_compare.h"
#include "core/log.h"
#include "image/start.h"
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

// ---- class tables (image/start.h)
namespace xmn::bodies {
namespace {
const image::Type hkBaseObject_type{".?AVhkBaseObject@@"};
const image::Type hkReferencedObject_type{".?AVhkReferencedObject@@", {{&hkBaseObject_type}}};
const image::Type hkAction_type{".?AVhkAction@@", {{&hkReferencedObject_type}}};
const image::Type hkUnaryAction_type{".?AVhkUnaryAction@@", {{&hkAction_type}}};
const image::Table unary_action_table{0x7f2fa8, &hkUnaryAction_type, {image::none, image::bound("world::ignore_one"), image::pure, image::none, image::bound("world::ignore_one"), image::none, image::pure}};
} // namespace
} // namespace xmn::bodies
