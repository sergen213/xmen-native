// Flying enemies and Nightcrawler's choice of a target: no mission reaches these in a comparable way. Expected values from the machine
// code of 0x5198c0 and of the function behind FlyWaypoints; small pieces of guest code stand in for the program.
#include "port/port.h"
#include "runtime/guest.h"
#include "runtime/internal.h"
#include "runtime/sync.h"
#include "world/actions.h"
#include "world/sights.h"
#include "zge/navigation_graph.h"
#include <functional>
#include <gtest/gtest.h>
#include <sys/mman.h>
#include <cstring>

using namespace xmn;
using namespace xmn::world;
namespace {
std::function<void()> g_body;
uint32_t body(uint32_t) { g_body(); return 0; }
addr code(std::initializer_list<uint8_t> bytes) {
    const addr a = guest::alloc_code(32);
    std::memcpy(guest::ptr(a), bytes.begin(), bytes.size());
    return a;
}
addr gives(addr value) { return code({0xb8, uint8_t(value), uint8_t(value >> 8), uint8_t(value >> 16), uint8_t(value >> 24), 0xc3}); } // mov eax, value; ret
class Flying : public testing::Test {
protected:
    static void SetUpTestSuite() {
        ASSERT_TRUE(guest::init_memory());
        guest::init_thunks();
        guest::install_signal_handlers();
    }
    static void on_guest(std::function<void()> f) {
        g_body = std::move(f);
        static const addr entry = guest::stdcall_thunk<body>("test body");
        const uint32_t threads[] = {guest::create_thread(entry, 0, 0, false, nullptr)};
        ASSERT_EQ(guest::wait_objects(threads, false, 20000), 0u);
    }
    // An entity at a place; of its virtual functions only this one exists.
    static AIEntity& entity_at(const Vec& place) {
        auto& e = guest::ref<AIEntity>(guest::alloc(sizeof(AIEntity)));
        const addr where = guest::alloc(sizeof(Vec)), table = guest::alloc(0x200);
        guest::ref<Vec>(where) = place;
        guest::ref<addr>(table + 13 * 4) = gives(where);
        e.table = table;
        return e;
    }
};
TEST_F(Flying, LooksForRoomTwoThirteenthsOfItsSpeedAhead) {
    ASSERT_EQ(mprotect(guest::ptr(0x49ce000), 0x1000, PROT_READ | PROT_WRITE), 0);
    // Room is one square of a navigation map, around the height 36 only.
    auto& map = guest::ref<zge::NavMap>(guest::alloc(sizeof(zge::NavMap)));
    const addr bits = guest::alloc(4), items = guest::alloc(4);
    guest::ref<uint32_t>(bits) = 1;
    map = {{0, 35.5f, 2, 0}, {2, 36.5f, 4, 0}, 2, 4, {bits}, 0};
    guest::ref<addr>(items) = guest::to_guest(&map);
    auto& maps = guest::ref<zge::PointerArray>(guest::alloc(sizeof(zge::PointerArray)));
    maps = {{items}, -1, 1, 1, 0, 0};
    guest::ref<addr>(0x49ce1bc) = guest::to_guest(&maps);
    on_guest([] {
        AIEntity& e = entity_at({1, 10, 3, 0});
        Local<Vec> velocity;
        *velocity = {0, 13, 0, 0};
        EXPECT_EQ(can_fly(&e, &*velocity, 0.1f), 1);       // at 10 + 13 * 2: the way grows with the square of the speed
        *velocity = {0, 12, 0, 0};
        EXPECT_EQ(can_fly(&e, &*velocity, 0.1f), 0);
        *velocity = {0, 0, 0.000001f, 0};
        EXPECT_EQ(can_fly(&e, &*velocity, 0.1f), 1);       // it hardly moves: does not ask
    });
}
TEST_F(Flying, DoesNothingWhileSomethingElseMovesTheEnemy) {
    auto& action = guest::ref<FlyWaypointsAction>(guest::alloc(sizeof(FlyWaypointsAction)));
    std::memset(static_cast<void*>(&action), 0xff, sizeof action);
    action.prepare();
    EXPECT_EQ(action.cleared_08[0], 0u);
    EXPECT_EQ(action.cleared_08[6], 0u);
    EXPECT_EQ(action.unknown_04, 0xffffffffu);             // the constructor leaves this one as it was
    auto& e = guest::ref<AIEntity>(guest::alloc(sizeof(AIEntity)));
    e.tasks = {guest::alloc(sizeof(TaskRunner))};
    EXPECT_EQ(FlyWaypointsAction::update(&action, &e, 0.1f), 0); // would call functions that are not there
}
TEST_F(Flying, NightcrawlerPrefersHeroesHeKnowsOnHisRight) {
    ASSERT_EQ(mprotect(guest::ptr(0x8cb000), 0x1000, PROT_READ | PROT_WRITE), 0);
    auto& sights = guest::ref<SightManager>(guest::alloc(sizeof(SightManager)));
    original::sight_manager() = to_ptr(&sights);
    auto* const both = guest::ptr<AIEntity>(guest::alloc(2 * sizeof(AIEntity)));
    AIEntity &self = both[0], &hero = both[1];
    sights.count = 1;
    sights.members[0].entity = {guest::to_guest(&self)};
    sights.members[0].side = Enemies;
    sights.members[0].row = 0;
    sights.members[0].seen = 1;
    TargetInfo& seen = sights.enemies[0][0];
    seen.target = {guest::to_guest(&hero)};
    seen.distance = 8;
    seen.local_direction = {3, 5, 4, 0};
    TargetCandidate c{};
    c.kind = 1;
    c.entity = to_ptr(&hero);
    choose_nightcrawler_target(&self, &c);
    EXPECT_EQ(c.score, -1);                                // no hero
    c.is_hero = 1;
    choose_nightcrawler_target(&self, &c);
    EXPECT_FLOAT_EQ(c.score, 8 * 1.6f);                    // right: 3 of 5, so 1 - (0.6 - 1) * 1.5
    seen.flags = TargetInfo::Aware;
    self.target = {guest::to_guest(&hero)};
    choose_nightcrawler_target(&self, &c);
    EXPECT_FLOAT_EQ(c.score, 8 * 0.5f * 0.75f * 1.6f);
    seen.local_direction.x = -3;
    choose_nightcrawler_target(&self, &c);
    EXPECT_FLOAT_EQ(c.score, 8 * 0.5f * 0.75f * 3.4f);
    original::sight_manager() = {};
}
} // namespace
