#include "game/settings_bridge.h"
#include "win32/host.h"
#include <filesystem>
#include <fstream>
#include <gtest/gtest.h>
#include <iterator>
#include <unistd.h>

using namespace xmn;
namespace {
struct Bridge : testing::Test {
    std::filesystem::path file = std::filesystem::path(testing::TempDir()) / ("xmn-bridge-" + std::to_string(getpid()) + ".reg");
    const std::string profile1 = std::string(game::kRegistryKey) + "\\Profile1";
    void SetUp() override {
        std::ofstream(file) << "Windows Registry Editor Version 5.00\n\n[HKEY_CURRENT_USER\\Software\\Activision\\X-Men The Official Game\\Profile1]\n"
                               "\"width\"=dword:00000400\n\"height\"=dword:00000300\n\"useAntiAliasing\"=dword:00000002\n\"MouseSensitivity\"=dword:00000007\n";
        ASSERT_TRUE(win32::load_registry(file));
    }
    void TearDown() override { std::filesystem::remove(file); }
    std::string value(const char* name) const { return win32::registry_text(profile1, name); }
};
} // namespace

TEST_F(Bridge, OursWhileItRunsThePlayersAfterwards) {
    game::write_settings({}, 1920, 1080);
    EXPECT_EQ(value("width"), "1920");
    EXPECT_EQ(win32::registry_text(std::string(game::kRegistryKey) + "\\Profile0", "height"), "1080");
    EXPECT_EQ(value("useAntiAliasing"), "2"); // Classic has no samples of its own
    game::restore_settings();
    EXPECT_EQ(value("width"), "1024");
    EXPECT_EQ(value("height"), "768");
    EXPECT_EQ(value("MouseSensitivity"), "7");
    EXPECT_EQ(win32::registry_text(std::string(game::kRegistryKey) + "\\Profile0", "width"), "800"); // the game's own default
}
TEST_F(Bridge, OwnSamplesReplaceTheGames) {
    Settings s;
    s.preset = Preset::ClassicPlus;
    game::write_settings(s, 1920, 1080);
    EXPECT_EQ(value("useAntiAliasing"), "0");
    game::restore_settings();
    EXPECT_EQ(value("useAntiAliasing"), "2");
}
TEST_F(Bridge, AChoiceInTheGamesMenuStays) {
    game::write_settings({}, 1920, 1080);
    win32::set_registry_dword(profile1, "width", 1280);
    win32::set_registry_dword(profile1, "height", 1024);
    game::restore_settings();
    EXPECT_EQ(value("width"), "1280");
    EXPECT_EQ(value("height"), "1024");
}
TEST_F(Bridge, ACrashedRunIsRepairedAtTheNextStart) {
    game::write_settings({}, 1920, 1080);
    ASSERT_TRUE(win32::load_registry(file)); // a new process
    game::write_settings({}, 2560, 1440);
    game::restore_settings();
    EXPECT_EQ(value("width"), "1024");
    ASSERT_TRUE(win32::load_registry(file));
    EXPECT_EQ(value("width"), "1024");
}
