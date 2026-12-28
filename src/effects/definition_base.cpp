#include "effects/effect.h"

namespace xmn::effects {
namespace old = original;
Definition* Definition::construct(Definition* d, uint32_t name) {
    d->table = old::kDefinitionTable;
    d->reach = 1;
    d->delay = d->lifetime = 0;
    d->flags = Endless;
    d->users = 0;
    d->moved = {};
    d->entry = {};
    d->entry.key = name;
    zge::insert(&*old::definitions, &d->entry);
    return d;
}
void Definition::destruct(Definition* d) {
    d->table = old::kDefinitionTable;
    zge::remove(&*old::definitions, &d->entry);
    for (zge::Link* l = d->moved.first.get(); l;) {
        zge::Link* const next = l->next.get();
        zge::engine_heap().release(l);
        l = next;
    }
}
Definition* Definition::find(uint32_t name) {
    for (const zge::HashEntry* n = zge::find(&*old::definitions, name); n; n = zge::find_next(n)) {
        auto* const d = guest::ptr<Definition>(guest::to_guest(n) - offsetof(Definition, entry));
        if (d->users) return d;
    }
    return nullptr;
}
void Definition::note_whether_endless(Definition* d) {
    if (d->lifetime <= 0) d->flags |= Endless;
    else d->flags &= ~Endless;
}
Part* Definition::make_plain_part(Definition* d, EffectOfElement* e, uint32_t) { return construct_part(static_cast<Part*>(old::parts->take()), reinterpret_cast<Effect*>(e), d); }
} // namespace xmn::effects
