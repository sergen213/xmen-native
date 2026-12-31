#include "zge/render_list.h"
#include "zge/entity.h"
#include "zge/memory.h"
#include "zge/original.h"
#include <cstring>

namespace xmn::zge {
using guest::ref;
namespace {
Pool* items() { return guest::ptr<Pool>(ref<addr>(original::kRenderItems)); }
// Calls draw(item) for all of a bucket.
template <class Draw> void draw_all(RenderBucket* bucket, Draw draw) {
    struct Values { uint32_t a; uint16_t b, order; DrawItem draw; };
    const port::Temporary<Values> v;
    while (GraphicObject* const o = port::virtual_call<GraphicObject*>(bucket, 3, &v->a, &v->b, &v->order, &v->draw, 0u)) if (v->draw) draw(o, *v);
}
} // namespace

void RenderBucket::add(GraphicObject* o, uint32_t a, uint32_t b, uint32_t order, DrawItem draw, const uint32_t* extra) {
    auto* const i = static_cast<RenderItem*>(zge::take(items()));
    i->object = ptr_to(o);
    i->order = uint16_t(order);
    i->b = uint16_t(b);
    i->a = a;
    i->draw = draw;
    i->next = first;
    if (extra) std::memcpy(i->extra, extra, RenderItem::kExtraBytes);
    ++count;
    first = ptr_to(i);
}
void RenderBucket::add_last(GraphicObject* o, uint32_t a, uint32_t b, uint32_t order, DrawItem draw, const uint32_t*) {
    auto* const i = static_cast<RenderItem*>(zge::take(items()));
    i->object = ptr_to(o);
    i->order = uint16_t(order);
    i->b = uint16_t(b);
    i->a = a;
    i->draw = draw;
    i->next = {};                                       // the extra words keep what the block held
    if (RenderItem* last = first.get()) {
        while (last->next) last = last->next.get();
        last->next = ptr_to(i);
    } else first = ptr_to(i);
    ++count;
}
GraphicObject* RenderBucket::take(uint32_t* a, uint16_t* b, uint16_t* order, DrawItem* draw, uint32_t* extra) {
    RenderItem* const i = first.get();
    if (!i) return nullptr;
    GraphicObject* const o = i->object.get();
    if (a) *a = i->a;
    if (order) *order = i->order;
    if (b) *b = i->b;
    if (draw) *draw = i->draw;
    if (extra) std::memcpy(extra, i->extra, RenderItem::kExtraBytes);
    first = i->next;
    give_back(items(), i);
    --count;
    return o;
}
void RenderBucket::clear() {
    for (RenderItem* i = first.get(); i;) {
        RenderItem* const next = i->next.get();
        give_back(items(), i);
        i = next;
    }
    first = {};
    count = 0;
}

RenderList* RenderList::create(uint32_t n, addr draw, uint32_t with) {
    table = original::kRenderListTable;
    if (!items()) {
        ref<uint16_t>(original::kRenderExtraBytes) = RenderItem::kExtraBytes;
        ref<Ptr<Pool>>(original::kRenderItems) = ptr_to(create_pool(sizeof(RenderItem), 512, 0, 0, 0));
    }
    const uint16_t wanted = uint16_t(n);
    draw_bucket = {draw};
    context = with;
    auto* const memory = static_cast<uint32_t*>(operator_new(wanted * uint32_t(sizeof(RenderBucket)) + 4)); // of new[]
    *memory = wanted;
    auto* const all = reinterpret_cast<RenderBucket*>(memory + 1);
    for (uint32_t i = 0; i < wanted; ++i) {
        all[i].table = original::kRenderBucketTable;
        all[i].first = {};
        all[i].count = 0;
    }
    buckets = ptr_to(all);
    bucket_count = wanted;
    count = 0;
    orders_of_bucket = uint16_t(0xffff / wanted); // NOLINT(clang-analyzer-core.DivideZero): every caller gives 1 or more
    return this;
}
void RenderList::add(GraphicObject* o, uint32_t a, uint32_t b, uint32_t order, DrawItem draw, uint32_t extra0, uint32_t extra1) {
    const int32_t place = int32_t(uint32_t(bucket_count) * uint16_t(order)) / 0x10000;
    struct Extra { uint32_t word[2]; };
    const port::Temporary<Extra> extra;
    *extra = {{extra0, extra1}};
    port::virtual_call<void>(&buckets.get()[uint16_t(place)], 1, o, a, b, order, draw, extra->word);
    ++count;
}
void RenderList::add_last(GraphicObject* o, uint32_t a, uint32_t b, uint32_t order, DrawItem draw, uint32_t extra0, uint32_t extra1) {
    const int32_t place = int32_t(uint32_t(bucket_count) * uint16_t(order)) / 0x10000;
    struct Extra { uint32_t word[2]; };
    const port::Temporary<Extra> extra;
    *extra = {{extra0, extra1}};
    port::virtual_call<void>(&buckets.get()[uint16_t(place)], 2, o, a, b, order, draw, extra->word);
    ++count;
}
void* destroy_base_bucket(void* b, uint32_t how) {
    ref<addr>(guest::to_guest(b)) = original::kBaseBucketTable;
    if (how & 1) operator_delete(b);
    return b;
}
void* destroy_bucket(RenderBucket* b, uint32_t how) {
    if (!(how & 2)) return destroy_base_bucket(b, how);
    auto* const memory = reinterpret_cast<uint32_t*>(b) - 1; // the count of new[]
    for (int32_t i = int32_t(*memory) - 1; i >= 0; --i) b[i].table = original::kBaseBucketTable;
    if (how & 1) operator_delete(memory);
    return memory;
}
RenderList* destroy_list(RenderList* list, uint32_t how) {
    list->table = original::kRenderListTable;
    if (RenderBucket* const all = list->buckets.get()) {
        auto* const memory = reinterpret_cast<uint32_t*>(all) - 1;
        if (*memory) port::virtual_call<void>(all, 0, 3u);
        else operator_delete(memory);
    }
    if (how & 1) operator_delete(list);
    return list;
}
void RenderList::draw() {
    if (!count) return;
    for (uint32_t i = 0; i < bucket_count; ++i) {
        RenderBucket* const b = &buckets.get()[i];
        if (port::virtual_call<uint32_t>(b, 5)) draw_bucket(b, i, context);
    }
    count = 0;
}
void RenderList::clear() {
    for (uint32_t i = 0; i < bucket_count; ++i) port::virtual_call<void>(&buckets.get()[i], 4);
    count = 0;
}

// ---- how the buckets of a list are drawn ----
void draw_bucket(RenderBucket* b, uint32_t, uint32_t) { draw_all(b, [](GraphicObject* o, const auto& v) { v.draw(o, v.a, v.b, v.order, -1, -1); }); }
void draw_shadowed_bucket(RenderBucket* b, uint32_t, uint32_t) { // everything but one object, which has a shadow of its own
    draw_all(b, [](GraphicObject* o, const auto& v) {
        if (!std::strstr(reinterpret_cast<const char*>(o) + 0x110, "Skin_Object_SSamurai")) v.draw(o, 0, 0, 0, -1, -1);
    });
}
} // namespace xmn::zge
