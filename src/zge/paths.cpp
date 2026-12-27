#include "zge/paths.h"
#include "zge/memory.h"

namespace xmn::zge {
int delete_path(NamedPath* n) {
    const Path* const p = n->path.get();
    if (p->values) engine_heap().release(p->values.get());
    if (p->point_values) engine_heap().release(p->point_values.get());
    if (p->point) engine_heap().release(p->point.get());
    engine_heap().release(n->path.get());
    return 1;
}
} // namespace xmn::zge
