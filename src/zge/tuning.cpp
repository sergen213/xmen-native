#include "zge/tuning.h"
#include "zge/original.h"

namespace xmn::zge {
TuningVariable* create(TuningVariable* v, TuningKind kind, const char* name, const TuningRange& range, TuningTable* table) {
    v->table = original::kTuningTables[int(kind)];
    v->name = {guest::to_guest(name)};
    if (kind == TuningKind::Bool) reinterpret_cast<uint8_t&>(v->number) = uint8_t(range.value.bits);
    else v->number = range;
    if (table) original::register_tuning(table, v);
    return v;
}
void forget(TuningVariable* v) {
    v->table = original::kTuningBaseTable;
    v->name = {};
}
} // namespace xmn::zge
