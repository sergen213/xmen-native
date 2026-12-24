#include "game/game.h"
#include "game/rules.h"
#include <gtest/gtest.h>
#include <set>

namespace xmn::game {
namespace {
using Pass = StepClock::Pass;

// Runs the loop with pictures that take `picture` ms and counts what happens in `seconds`.
struct Count { int steps = 0, pictures = 0; };
Count run(double seconds, double picture, bool draw_once, double from = 0) {
    StepClock clock{uint32_t(from)};
    Count n;
    for (double now = from; now < from + seconds * 1000;) {
        switch (clock.next(now, draw_once)) {
        case Pass::Step: ++n.steps; now += 0.5; break;
        case Pass::Picture: ++n.pictures; now += picture; break;
        case Pass::Wait: now += std::max(clock.due_in(now), 0.01); break;
        }
    }
    return n;
}

TEST(StepClock, KeepsTheRateOfTheOriginalAtEveryPictureRate) {
    for (const double picture : {1000.0 / 30, 1000.0 / 60, 1000.0 / 144, 1.0}) EXPECT_NEAR(run(60, picture, false).steps, 60 * 1000 / 33, 2) << picture;
    EXPECT_NEAR(run(60, 1000.0 / 60, true).steps, 60 * 1000 / 33, 2);
}
TEST(StepClock, DrawsEachStepOnceWhenAsked) {
    const Count n = run(60, 2, true);
    EXPECT_NEAR(n.pictures, n.steps, 1);
    EXPECT_GT(run(60, 2, false).pictures, 10 * n.steps);
}
TEST(StepClock, IsAsExactAfterADay) {
    const double day = 24 * 3600 * 1000.0;
    EXPECT_NEAR(run(60, 7, false, day).steps, 60 * 1000 / 33, 2);
}
TEST(StepClock, DropsALongPauseButCatchesUpAShortOne) {
    StepClock clock;
    EXPECT_EQ(clock.next(10'000, false), Pass::Step);
    EXPECT_EQ(clock.next(10'000, false), Pass::Picture);
    clock = {};
    int steps = 0;
    while (clock.next(400, false) == Pass::Step) ++steps;
    EXPECT_EQ(steps, 12);
}

TEST(MaterialFactor, GivesTheSameSpeedAtEveryPictureRate) {
    for (const double rate : {30.0, 60.0, 144.0, 500.0}) EXPECT_NEAR(material_factor(1000 / rate) * rate, 60, 0.01) << rate;
    EXPECT_LE(material_factor(10'000), 6.f);      // after a long load
}

TEST(HudCanvas, IsTheOriginalAtFourToThree) {
    for (const auto& [w, h] : {std::pair(640, 480), {800, 600}, {1024, 768}, {1600, 1200}, {2560, 1920}}) EXPECT_EQ(hud_canvas(w, h, 1), kCanvas) << w;
}
TEST(HudCanvas, IsTheWideLayoutOfTheGameAtSixteenToNine) { EXPECT_EQ(hud_canvas(1920, 1080, 1), (Size{800, 450})); }
TEST(HudCanvas, NeverStretchesAndNeverLosesUnits) {
    for (const auto& [w, h] : {std::pair(1280, 1024), {1920, 1200}, {2560, 1080}, {5120, 1440}, {1080, 1920}}) {
        const Size s = hud_canvas(w, h, 1);
        EXPECT_NEAR(w / s.width, h / s.height, 1e-3) << w;
        EXPECT_GE(s.width, 600);
        EXPECT_GE(s.height, 450);
    }
    EXPECT_EQ(hud_canvas(800, 600, 0.5), (Size{1200, 900}));
    EXPECT_EQ(hud_canvas(0, 0, 1), kCanvas);      // minimised
}
TEST(HudScale, StopsWhereMessagesNoLongerFit) {
    EXPECT_EQ(fitting_hud_scale(1920, 1080, 1), 1);
    EXPECT_EQ(fitting_hud_scale(1920, 1080, 0.7), 0.7);
    for (const auto& [w, h] : {std::pair(800, 600), {1920, 1080}, {1280, 1024}, {5120, 1440}}) EXPECT_GE(hud_canvas(w, h, fitting_hud_scale(w, h, 2)).width, 528) << w;
}
TEST(MenuArea, IsCentredFourToThree) {
    EXPECT_EQ(menu_area(800, 600), (Rect{0, 0, 800, 600}));
    EXPECT_EQ(menu_area(1920, 1080), (Rect{240, 0, 1440, 1080}));
    EXPECT_EQ(menu_area(1280, 1024), (Rect{0, 32, 1280, 960}));
}
TEST(FilmSize, KeepsItsShapeAndFits) {
    EXPECT_NEAR(film_size(1024, 768).width, 1024, 0.01);
    EXPECT_NEAR(film_size(1024, 768).height, 768 * 0.73 * 1.06667, 0.01);
    EXPECT_NEAR(film_size(640, 480).height, 480 * 0.73, 0.01);
    for (const auto& [w, h] : {std::pair(1280, 1024), {1920, 1080}, {3440, 1440}, {1080, 1920}}) {
        const Size s = film_size(w, h);
        EXPECT_NEAR(s.width / s.height, 1.712, 0.002);
        EXPECT_LE(s.width, float(w));
        EXPECT_LE(s.height, float(h));
        EXPECT_TRUE(s.width == float(w) || s.height > float(h) - 0.01f);
    }
}
TEST(ScaledFov, LeavesTheOriginalAloneAndStaysProjectable) {
    EXPECT_EQ(scaled_fov(0x2e38, 1), 0x2e38);
    EXPECT_EQ(scaled_fov(0x2000, 1.5), 0x3000);
    EXPECT_LT(scaled_fov(0x4000, 10), 0x8000);
    EXPECT_GT(scaled_fov(0x2000, 0), 0);
}
TEST(Levels, CoverEveryMissionOnce) {
    std::set<int> missions;
    std::set<std::string_view> names;
    for (const Level& l : levels()) { missions.insert(l.mission); names.insert(l.name); }
    EXPECT_EQ(missions.size(), 31u);
    EXPECT_EQ(names.size(), 31u);
    EXPECT_EQ(*missions.begin(), 0);
    EXPECT_EQ(*missions.rbegin(), 30);
}
} // namespace
} // namespace xmn::game
