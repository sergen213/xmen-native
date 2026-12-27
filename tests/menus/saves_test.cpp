// Saved games that somebody or something has changed: made-up files, and what the game thinks of them.
#include "menus/saves.h"
#include <algorithm>
#include <cstring>
#include <gtest/gtest.h>
#include <memory>

using namespace xmn::menus::sidecar;
namespace {
std::unique_ptr<SavedGames> file() {
    auto all = std::make_unique<SavedGames>();
    std::memset(static_cast<void*>(all.get()), 0, sizeof *all);
    all->chosen = 1;
    for (int32_t i = 0; i < 2; ++i) {
        Profile& p = all->profiles[i];
        std::strcpy(p.name, i ? "ROGUE" : "STORM");
        p.is_valid = 1;
        p.mission = uint8_t(i * 20);
    }
    return all;
}
TEST(SavedGames, FullAndEmptyProfilesAreSound) {
    EXPECT_TRUE(file()->is_sound());
    EXPECT_TRUE(std::make_unique<SavedGames>()->is_sound());
    const auto all = file();
    std::fill_n(all->profiles[3].name, sizeof all->profiles[3].name - 1, 'X');
    EXPECT_TRUE(all->is_sound());
}
TEST(SavedGames, OverwrittenFileIsDamaged) {
    const auto all = file();
    std::memset(static_cast<void*>(all.get()), 'n', sizeof *all);
    EXPECT_FALSE(all->is_sound());
}
TEST(SavedGames, NameWithoutAnEndIsDamaged) {               // it would run on into the numbers behind it
    const auto all = file();
    std::fill_n(all->profiles[1].name, sizeof all->profiles[1].name, 'X');
    EXPECT_FALSE(all->is_sound());
}
TEST(SavedGames, MissionThatDoesNotExistIsDamaged) {
    const auto all = file();
    all->profiles[0].mission = Profile::kMissions;
    EXPECT_FALSE(all->is_sound());
}
} // namespace
