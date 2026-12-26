#include "havok/twin.h"
#include "core/log.h"
#include "havok/objects.h"
#include <cstring>

namespace xmn::havok {
using namespace physics;
Twin& twin() { static Twin one; return one; }

void Twin::begin(addr havok_world) {
    things_.clear();
    shapes_ = {};
    world_ = std::make_unique<World>(World::Settings{.gravity = vec(havok_world + 0x20)});
    const addr table = ref<addr>(kFilter) + 0x1c;
    for (uint32_t a = 0; a < 32; ++a) for (uint32_t b = 0; b < 32; ++b) world_->set_touching(uint8_t(a), uint8_t(b), ref<uint32_t>(table + 4 * a) >> b & 1);
    of_ = havok_world;
}

World& Twin::world(addr havok_world) {
    if (of_ != havok_world) begin(havok_world);
    // A shape can change behind the same address, but that takes a step of the game: the costly look at it is needed only once in a while.
    const float now = ref<float>(havok_world + 0xc);
    const bool look = now != time_;
    time_ = now;
    ++round_;
    size_t count = 0;
    bool changed = false;
    each_thing(havok_world, [&](addr thing) {
        const addr c = collidable_of(thing), s = shape_of(c);
        if (!s) return;
        ++count;
        const auto [at, fresh] = things_.try_emplace(c);
        Thing& t = at->second;
        t.seen = round_;
        const float* transform = guest::ptr<float>(transform_of(c));
        if (const uint64_t mark = fresh || look || t.shape != s ? Shapes::mark(s) : t.mark; mark != t.mark || t.shape != s) {
            if (t.body != kNoBody) world_->remove(t.body);
            t.shape = s, t.mark = mark, t.filter = filter_of(c);
            std::memcpy(t.transform, transform, sizeof t.transform);
            t.body = world_->add({.shape = shapes_.get(s), .place = place(transform_of(c)), .motion = Motion::Moved, .filter = filter(t.filter), .skin = Shapes::skin(s), .owner = c});
            changed = true;
            return;
        }
        if (t.body == kNoBody) return;
        if (std::memcmp(t.transform, transform, sizeof t.transform)) {
            std::memcpy(t.transform, transform, sizeof t.transform);
            world_->set_place(t.body, place(transform_of(c)));
            changed = true;
        }
        if (t.filter != filter_of(c)) world_->set_filter(t.body, filter(t.filter = filter_of(c)));
    });
    if (count != things_.size()) {
        std::erase_if(things_, [&](auto& entry) {
            if (entry.second.seen == round_) return false;
            if (entry.second.body != kNoBody) world_->remove(entry.second.body);
            return true;
        });
        changed = true;
    }
    for (const auto& [table, n] : shapes_.unknown) log::warn(log::Cat::App, "physics: {} shapes of the unknown kind {:x} are left out", n, table);
    shapes_.unknown.clear();
    if (changed && look) world_->tidy();
    return *world_;
}
} // namespace xmn::havok
