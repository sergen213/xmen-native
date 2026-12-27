#include "world/animation_names.h"
#include "zge/files.h"

namespace xmn::world {
namespace { namespace old = original; }
addr numbered_animation(uint32_t number) {
    old::NumberedAnimation& a = old::numbered_animations()[number];
    if (!a.found) a.found = old::animation_of_name(a.name.get());
    return a.found;
}
void forget_numbered_animations() { for (uint32_t i = 0; i < kNumberedAnimations; ++i) old::numbered_animations()[i].found = 0; }
void play_animation_of_kind(void* hero, uint32_t kind, float blend, uint32_t a, uint32_t b, uint32_t c, uint32_t d) {
    constexpr uint32_t kOfEach = 12;
    static constexpr uint8_t kPlaces[] = {0, 3, 1, 0, 0, 0, 0, 2}; // by the kind of the hero
    const uint32_t who = guest::ref<uint32_t>(guest::to_guest(hero) + 0xc0), place = who < std::size(kPlaces) ? kPlaces[who] : 0;
    port::virtual_call<void>(hero, 27, numbered_animation(old::animations_of_heroes()[place * kOfEach + kind]), blend, a, b, c, d, 0);
}

AnimationTimes* AnimationTimes::construct(AnimationTimes* t, const char* path) {
    constexpr uint32_t kKind = 0x10000;                    // of memory
    t->table = old::kAnimationTimesTable;
    zge::create(&t->items, old::kAnimationKeyLess, 0);
    port::Temporary<uint32_t> exists, bytes;
    *exists = 0;
    old::file_exists(path, &*exists, 0);
    if (!*exists) return t;
    zge::File* const file = zge::open(path, 1);
    if (!file) return t;
    *bytes = 0;
    zge::size(file, &*bytes);
    auto* const data = guest::ptr<uint8_t>(old::allocate_high(0x10, *bytes + 1, kKind, text::kAnimationTimes));
    uint32_t read_yet = 0;
    bool fails = false;
    while (!fails && read_yet < *bytes) {
        const uint32_t more = zge::read(file, data + read_yet, *bytes - read_yet);
        fails = !more;
        read_yet += more;
    }
    if (!fails) {
        data[*bytes] = 0;
        read(t, data, *bytes, *exists);
    }
    zge::close(file);
    old::release_memory(data);
    return t;
}
AnimationTimes* AnimationTimes::destroy(AnimationTimes* t, uint32_t with_memory) {
    t->table = old::kAnimationTimesTable;
    zge::clear(&t->items, {old::kDeleteAnimationTime}, nullptr);
    if (with_memory & 1) zge::operator_delete(t);
    return t;
}
void AnimationTimes::read(AnimationTimes* t, const uint8_t* data, uint32_t bytes, uint32_t) {
    constexpr uint32_t kHeader = 8;
    port::Temporary<Key> key;
    for (uint32_t at = kHeader; at < bytes; at += sizeof(Record)) {
        const auto& r = *reinterpret_cast<const Record*>(data + at);
        *key = r.key;
        if (zge::find(&t->items, &key->entity)) continue;
        auto* const item = guest::ptr<Item>(old::allocate(sizeof(Item)));
        item->node.key = r.key.entity;
        item->animation = r.key.animation;
        item->time = (r.time & 0xffffff) * x87(5.96046519e-08f) + (r.time >> 24);
        zge::insert(&t->items, &item->node);
    }
}
addr AnimationTimes::find(AnimationTimes* t, uint32_t entity, uint32_t animation) {
    port::Temporary<Key> key;
    *key = {entity, animation};
    return guest::to_guest(zge::find(&t->items, &key->entity));
}
int is_animation_key_less(const AnimationTimes::Key* a, const AnimationTimes::Key* b) { return a->entity != b->entity ? a->entity < b->entity : a->animation < b->animation; }
int delete_animation_time(AnimationTimes::Item* item, void*) {
    zge::operator_delete(item);
    return 1;
}
} // namespace xmn::world
