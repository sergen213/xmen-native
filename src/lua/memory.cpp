// lmem.c
#include "lua/errors.h"
#include "lua/lua.h"
#include "lua/original.h"
#include "sidecar/script.h"

namespace xmn::lua {
void* reallocate(State* l, void* block, uint32_t old_size, uint32_t size) {
    if (size == 0) {
        if (!block) return nullptr;
        sidecar::script_free(block);
        block = nullptr;
    } else if (size >= 0xfffffffdu) {
        run_error(l, original::kBlockTooBig);
    } else {
        block = sidecar::script_resize(block, size);
        if (!block) {
            if (!l) return nullptr;
            throw_status(l, kMemoryError);
        }
    }
    if (l) {
        Global* g = l->global.get();
        g->bytes -= old_size;
        g->bytes += size;
    }
    return block;
}

void* grow_array(State* l, void* block, int32_t* size, int32_t element, int32_t limit, const char* too_big) {
    int32_t wanted = int32_t(uint32_t(*size) * 2);
    if (wanted < 4) wanted = 4;                            // MINSIZEARRAY
    else if (*size >= limit / 2) {
        if (*size < limit - 4) wanted = limit;
        else run_error(l, guest::to_guest(too_big));
    }
    void* to = reallocate(l, block, uint32_t(*size) * uint32_t(element), uint32_t(wanted) * uint32_t(element));
    *size = wanted;                                        // only when everything else went well
    return to;
}
}
