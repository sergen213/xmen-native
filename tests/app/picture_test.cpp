#include "app/picture.h"
#include <gtest/gtest.h>

using namespace xmn;
using app::Size;

TEST(Picture, FollowsTheWindowUnlessToldOtherwise) {
    Settings s;
    EXPECT_EQ(app::game_size(s, {3440, 1440}), (Size{3440, 1440}));
    EXPECT_EQ(app::game_size(s, {1281, 721}), (Size{1280, 720}));
    s.render_height = 720;
    EXPECT_EQ(app::game_size(s, {3840, 2160}), (Size{1280, 720}));
    s.render_width = 800; s.render_height = 600;
    EXPECT_EQ(app::game_size(s, {3840, 2160}), (Size{800, 600}));
}
TEST(Picture, KeepsTheChosenShapeInsideTheWindow) {
    Settings s;
    s.aspect = Aspect::Original;
    EXPECT_EQ(app::game_size(s, {1920, 1080}), (Size{1440, 1080}));
    EXPECT_EQ(app::game_size(s, {1080, 1920}), (Size{1080, 810}));
    s.aspect = Aspect::Widescreen;
    EXPECT_EQ(app::game_size(s, {5120, 1440}), (Size{2560, 1440}));
    EXPECT_EQ(app::game_size(s, {1280, 1024}), (Size{1280, 720}));
}
TEST(Picture, NeverTooSmallForTheGame) { EXPECT_EQ(app::game_size({}, {100, 20}), (Size{320, 240})); }

TEST(Picture, PointerRoundTripAndBars) {
    // 4:3 in a 16:9 window: bars of 240 pixels at the sides.
    const render::PictureRect r{240, 0, 1440, 1080, 800, 600};
    for (int x : {0, 1, 399, 799})
        for (int y : {0, 300, 599}) {
            double px, py;
            int gx, gy;
            app::to_window(r, x, y, px, py);
            ASSERT_TRUE(app::to_game(r, px, py, gx, gy));
            EXPECT_EQ(gx, x);
            EXPECT_EQ(gy, y);
        }
    int gx, gy;
    ASSERT_TRUE(app::to_game(r, 10, 2000, gx, gy));
    EXPECT_EQ(gx, 0);
    EXPECT_EQ(gy, 599);
    EXPECT_FALSE(app::to_game({}, 10, 10, gx, gy));
}
