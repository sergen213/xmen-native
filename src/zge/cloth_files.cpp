// The descriptions of cloths: chunks ZP.. ("zpointMass"), kept in a pool until the level ends.
#include "zge/chunk_file.h"
#include "zge/cloth.h"
#include "zge/memory.h"
#include "zge/original.h"
#include <cstring>

namespace xmn::zge {
using guest::ptr;
using guest::ref;
namespace {
Pool* pool() { return ptr<Pool>(ref<addr>(original::kClothPool)); }
ClothDescription& current() { return *ptr<ClothDescription>(ref<addr>(original::kClothDescription)); }
ClothDescription* element(Link* l) { return reinterpret_cast<ClothDescription*>(static_cast<PoolLink*>(l) + 1); }
template <class T> T* make() {
    void* const p = engine_heap().allocate(16, sizeof(T));
    std::memset(p, 0, sizeof(T));
    return static_cast<T*>(p);
}
// The first `words` numbers of a record, read one by one.
void read_words(ChunkReader* r, void* to, uint32_t words) {
    for (uint32_t i = 0; i < words; ++i) r->read(static_cast<uint32_t*>(to) + i, 4);
}
// Makes a record from a chunk and puts it in front of a list of the description that is read.
template <class T> void read_record(ChunkReader* r, Ptr<T> ClothDescription::*list, uint32_t words) {
    T* const record = make<T>();
    read_words(r, record, words);
    ClothDescription& d = current();
    record->next = d.*list;
    d.*list = ptr_to(record);
}
// The original reads the next one from the block that it has just freed.
template <class T> void release_records(T* p) {
    while (p) {
        engine_heap().release(p);
        p = p->next.get();
    }
}
} // namespace

int register_cloth_readers() {
    ref<uint32_t>(original::kClothReadersRegistered) = 1;
    add_chunk_handler(chunk_id("ZPDN"), original::kReadClothDescription);
    add_chunk_handler(chunk_id("ZPDF"), original::kReadClothHeader);
    add_chunk_handler(chunk_id("ZPPT"), original::kReadClothPoint);
    add_chunk_handler(chunk_id("ZPLM"), original::kReadClothBone);
    add_chunk_handler(chunk_id("ZPCT"), original::kReadClothConstraint);
    add_chunk_handler(chunk_id("ZPVL"), original::kReadClothHull);
    add_chunk_handler(chunk_id("ZPFT"), original::kReadClothBlock);
    add_chunk_handler(chunk_id("ZPIG"), original::kReadClothExemptions);
    ref<addr>(original::kClothPool) = 0;
    return 1;
}
int forget_cloth_descriptions() {
    if (Pool* const p = pool()) {
        for (Link* l = p->used.first.get(); l; l = l->next.get()) free_cloth_description(element(l));
        destroy(p);
    }
    ref<addr>(original::kClothPool) = 0;
    return 1;
}
void free_cloth_description(ClothDescription* d) {
    if (d->header) engine_heap().release(d->header.get());
    release_records(d->points.get());
    release_records(d->constraints.get());
    release_records(d->bones.get());
    release_records(d->hulls.get());
    if (d->file_block) engine_heap().release(d->file_block.get());
    if (d->exempt) engine_heap().release(d->exempt.get());
    d->file_block = {};
    d->exempt = {};
    d->header = {};
    d->points = {};
    d->constraints = {};
    d->bones = {};
    d->hulls = {};
}
int delete_cloth_description(ClothDescription* d) {
    if (!d) return 0;
    free_cloth_description(d);
    return 1;
}

int read_cloth_description(ChunkReader* r) {
    if (!enter_chunk(r)) return 0;
    if (!ref<addr>(original::kClothPool))
        ref<addr>(original::kClothPool) = guest::to_guest(create_pool(sizeof(ClothDescription), 0, 0, 0, original::kDeleteClothDescription));
    auto* const d = static_cast<ClothDescription*>(take(pool()));
    std::memset(static_cast<void*>(d), 0, sizeof *d);
    ref<addr>(original::kClothDescription) = guest::to_guest(d);
    read_chunks(r, nullptr);
    leave_chunk(r);
    return 1;
}
int read_cloth_header(ChunkReader* r) {
    ClothHeader* const h = make<ClothHeader>();
    read_words(r, h, 2);
    current().header = ptr_to(h);
    return 1;
}
int read_cloth_point(ChunkReader* r) {
    read_record(r, &ClothDescription::points, offsetof(ClothPointRecord, next) / 4);
    return 1;
}
int read_cloth_bone(ChunkReader* r) {
    read_record(r, &ClothDescription::bones, offsetof(ClothBoneRecord, next) / 4);
    return 1;
}
int read_cloth_constraint(ChunkReader* r) {
    read_record(r, &ClothDescription::constraints, offsetof(ClothConstraintRecord, next) / 4);
    return 1;
}
int read_cloth_hull(ChunkReader* r) {
    ClothHullRecord* const h = make<ClothHullRecord>();
    read_words(r, h, 3);
    for (uint32_t i = 0; i < h->planes; ++i) {
        read_words(r, h->normal[i], 3);
        read_words(r, h->point[i], 3);
    }
    ClothDescription& d = current();
    h->next = d.hulls;
    d.hulls = ptr_to(h);
    return 1;
}
int read_cloth_exemptions(ChunkReader* r) {
    const port::Temporary<uint32_t> count;
    r->read(&*count, 4);
    const uint32_t bytes = *count * uint32_t(sizeof(ClothExempt));
    auto* const exempt = bytes ? static_cast<ClothExempt*>(engine_heap().allocate(16, bytes)) : nullptr;
    current().exempt_count = *count;
    current().exempt = ptr_to(exempt);
    if (exempt) for (uint32_t i = 0; i < *count * 2; ++i) r->read(reinterpret_cast<uint32_t*>(exempt) + i, 4);
    return 1;
}
int read_cloth_block(ChunkReader* r) {
    if (enter_chunk(r)) {
        const uint32_t bytes = r->level->child_bytes;
        void* const block = bytes ? engine_heap().allocate(16, bytes) : nullptr;
        r->read_all(block);
        leave_chunk(r);
        current().file_block = {guest::to_guest(block)};
    }
    return 1;
}

ClothDescription* descriptions_of_asset(uint32_t asset) {
    ClothDescription* found = nullptr;
    const Pool* const p = pool();
    if (!p) return nullptr;
    for (Link* l = p->used.first.get(); l; l = l->next.get()) {
        ClothDescription* const d = element(l);
        if (!d->header || d->header->asset != asset) continue;
        d->next_of_asset = ptr_to(found);
        found = d;
    }
    return found;
}
int cloth_by_name(uint32_t asset, uint32_t name) {
    const Pool* const p = pool();
    if (!p) return 0;
    for (Link* l = p->used.first.get(); l; l = l->next.get()) {
        const ClothDescription* const d = element(l);
        if (d->header && d->header->asset == asset && d->header->name == name) return 1;
    }
    return 0;
}
} // namespace xmn::zge
