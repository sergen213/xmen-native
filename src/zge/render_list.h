#pragma once
// What waits to be drawn, in a coarse order ("CDrawList"): every list has a number of buckets, and the order of an item picks one.
#include "zge/callback.h"

namespace xmn::zge {
struct GraphicObject;
using DrawItem = Callback<void(GraphicObject*, uint32_t a, uint32_t b, uint32_t order, int32_t, int32_t)>;
struct RenderItem {
    static constexpr uint32_t kExtraBytes = 8;
    Ptr<RenderItem> next;
    Ptr<GraphicObject> object;
    uint32_t a;
    DrawItem draw;
    uint16_t order, b;
    uint32_t extra[2];
};
static_assert(sizeof(RenderItem) == 0x1c);
struct RenderBucket {                                   // "CFreeListBucket"; the newest item comes first
    addr table;
    Ptr<RenderItem> first;
    uint16_t count, unknown_0a;

    void add(GraphicObject*, uint32_t a, uint32_t b, uint32_t order, DrawItem, const uint32_t* extra); // extra may be 0
    void add_last(GraphicObject*, uint32_t a, uint32_t b, uint32_t order, DrawItem, const uint32_t* extra); // behind all others; extra is not looked at
    GraphicObject* take(uint32_t* a, uint16_t* b, uint16_t* order, DrawItem* draw, uint32_t* extra); // each may be 0
    void clear();
    uint32_t size() const { return count; }
};
static_assert(sizeof(RenderBucket) == 12);
struct RenderList {
    addr table;
    Callback<void(RenderBucket*, uint32_t number, uint32_t context)> draw_bucket;
    uint32_t context;
    Ptr<RenderBucket> buckets;
    uint16_t bucket_count, orders_of_bucket;
    uint32_t count;
    // Of the lists that are known. Plain: sorted by material there; Jointed: solid objects with bones; SeeThrough: objects that let through.
    enum Number : uint32_t { Plain = 0, Jointed = 1, Bright = 2, Mixed = 3, SeeThrough = 4, Single = 5, Shadows = 6, Flat = 10, Late = 11, MixedLater = 12, Last = 13 };

    RenderList* create(uint32_t bucket_count, addr draw_bucket, uint32_t context);
    void add(GraphicObject*, uint32_t a, uint32_t b, uint32_t order, DrawItem, uint32_t extra0, uint32_t extra1);
    void add_last(GraphicObject*, uint32_t a, uint32_t b, uint32_t order, DrawItem, uint32_t extra0, uint32_t extra1);
    void draw();                                        // the functions for buckets also empty them
    void clear();
};
static_assert(sizeof(RenderList) == 0x18);
// The destructors. how: 1 gives the memory back; 2 (buckets only) takes down the whole array that new[] made.
void* destroy_bucket(RenderBucket*, uint32_t how);
void* destroy_base_bucket(void*, uint32_t how);
RenderList* destroy_list(RenderList*, uint32_t how);
} // namespace xmn::zge
