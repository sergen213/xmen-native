#include "zge/mirrors.h"
#include "zge/chunk_file.h"
#include "zge/entity.h"
#include "zge/level.h"
#include "zge/original.h"

namespace xmn::zge {
namespace {
using guest::addr;
using guest::ref;
constexpr addr kMirrors = 0x4aa9a30, kMade = 0x4aaac30, kSeen = 0x4aaac34, kSeenBefore = 0x4aaac38; // bits by number
constexpr addr kReadMirror = 0x4aff70;                  // of the chunk "SDRD", original: nothing to read
constexpr addr kBoxOutOfView = 0x45ca10;           // original: no file has a mirror, so no mission reaches it
constexpr uint32_t kCount = 32, kTaken = 0x80, kPassedOn = 0x40, kChunk = 0x44524453; // "SDRD"
Mirror& mirror(uint32_t i) { return ref<Mirror>(kMirrors + i * sizeof(Mirror)); }
} // namespace

int start_mirrors() {
    for (uint32_t i = 0; i < kCount; ++i) mirror(i).flags = (mirror(i).flags & 0xffffff60) | (i & 0x1f);
    ref<uint32_t>(kSeen) = 0;
    ref<uint32_t>(kMade) = 0;
    add_chunk_handler(kChunk, kReadMirror);
    return 1;
}

void forget_mirrors() {
    for (uint32_t i = 0; i < kCount; ++i) mirror(i).flags &= ~kTaken;
    ref<uint32_t>(kSeen) = 0;
    ref<uint32_t>(kMade) = 0;
}

void visit_due_mirrors(uint32_t group, uint32_t kind, Callback<void(Mirror*)> visit) {
    const uint32_t wanted = ref<uint32_t>(kMade) & ref<uint32_t>(kSeenBefore);
    for (uint32_t i = 0; i < kCount; ++i) {
        Mirror& m = mirror(i);
        if (!(wanted & 1u << i) || m.group != group || m.countdown != 1 || kind != (m.flags >> 6 & 1)) continue;
        if (m.name) {
            if (!m.object) m.object = ptr_to(find_graphic_object(m.name, 0, 0));
            if (const GraphicObject* const o = m.object.get()) {
                const Vector& at = o->world.row[3];
                m.place.x = m.offset.x + at.x;
                m.place.y = m.offset.y + at.y;
                m.place.z = m.offset.z + at.z;
            }
        }
        port::call_at_depth(20);
        visit(&m);
        m.countdown = 0;
    }
}

void remember_seen_mirrors() {
    ref<uint32_t>(kSeenBefore) = ref<uint32_t>(kSeen);
    ref<uint32_t>(kSeen) = 0;
}

void note_mirrors_in_sight(const Camera* c) {
    for (uint32_t i = 0; i < kCount; ++i) {
        const Mirror& m = mirror(i);
        if (!(m.flags & kTaken) || !(m.flags & kPassedOn) || m.group) continue;
        // +60: a box that the test of the original takes, with no turn of its own.
        if (!port::OriginalAt<uint32_t(const void*, addr, const Camera*), port::At::Eax, port::At::Eax, port::At::Edx, port::At::Edi>{kBoxOutOfView}(reinterpret_cast<const char*>(&m) + 0x60, 0, c))
            ref<uint32_t>(kSeen) |= 1u << i;
    }
}

void count_down_mirrors() {
    const uint32_t made = ref<uint32_t>(kMade);
    for (uint32_t i = 0; i < kCount; ++i) {
        if (!(made & 1u << i)) continue;
        Mirror& m = mirror(i);
        if (m.countdown > 1) --m.countdown;
        else if (!m.countdown) m.countdown = m.rate & 0xf;
    }
}
} // namespace xmn::zge
