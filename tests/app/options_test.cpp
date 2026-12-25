#include "app/options.h"
#include <unistd.h>
#include <filesystem>
#include <gtest/gtest.h>

using namespace xmn;
using app::CommandLine;
namespace {
struct Options : testing::Test {
    std::filesystem::path folder = std::filesystem::path(testing::TempDir()) / ("xmn-options-" + std::to_string(getpid())); // tests run side by side
    Paths paths{.data = folder / "data", .config = folder / "config", .cache = folder / "cache", .state = folder / "state"};
    Settings settings;
    void TearDown() override { std::filesystem::remove_all(folder); }
    CommandLine parse(std::vector<std::string> args) { return app::parse(args, paths, settings); }
};
} // namespace

TEST_F(Options, ValuesFollowABlankOrAnEqualsSign) {
    EXPECT_EQ(parse({"--renderer", "vulkan", "--window-size=1600x900", "--preset=ultra"}).error, "");
    EXPECT_EQ(settings.renderer, Backend::Vulkan);
    EXPECT_EQ(settings.width, 1600);
    EXPECT_EQ(settings.height, 900);
    EXPECT_EQ(settings.preset, Preset::Ultra);
}
TEST_F(Options, MistakesAreNamed) {
    EXPECT_NE(parse({"--renderer=metal"}).error.find("vulkan"), std::string::npos);
    EXPECT_NE(parse({"--renderer"}).error.find("needs a value"), std::string::npos);
    EXPECT_NE(parse({"--headless=yes"}).error.find("takes no value"), std::string::npos);
    EXPECT_NE(parse({"--no-pictures"}).error, "");
    EXPECT_EQ(parse({"--headless", "--no-pictures"}).error, "");
    EXPECT_NE(parse({"--picture-every", "4"}).error, "");
    EXPECT_EQ(parse({"--lockstep", "--picture-every", "4"}).picture_every, 4);
    EXPECT_NE(parse({"--no-such-option"}).error, "");
    EXPECT_NE(parse({"--window-size=1920"}).error, "");
    EXPECT_NE(parse({"--window-size=1920x"}).error, "");
    EXPECT_NE(parse({"--display=-1"}).error, "");
    EXPECT_NE(parse({"--preset=best"}).error, "");
    EXPECT_NE(parse({"--record-input=a", "--play-input=b"}).error, "");
}
TEST_F(Options, FoldersDecideWhichSettingsAreRead) {
    Settings stored;
    stored.vsync = false;
    ASSERT_TRUE(stored.save(folder / "other" / "config.ini"));
    parse({"--fps-limit=60", "--config-dir=" + (folder / "other").string()});
    EXPECT_FALSE(settings.vsync);
    EXPECT_EQ(settings.fps_limit, 60);
}
TEST_F(Options, InstallerCommandsArePassedOn) {
    const auto c = parse({"--verify-assets", "--game-dir=/games/a=b"});
    EXPECT_EQ(c.task, CommandLine::Task::Installer);
    EXPECT_EQ(c.installer_args, (std::vector<std::string>{"--verify-installation", "--game-dir", "/games/a=b"}));
    EXPECT_EQ(parse({"--script", "--import-media"}).task, CommandLine::Task::Installer);
}
TEST_F(Options, SafeModeWinsOverEverything) {
    const auto c = parse({"--safe-mode", "--renderer=vulkan", "--enhanced"});
    EXPECT_EQ(c.error, "");
    EXPECT_EQ(settings.renderer, Backend::OpenGL);
    EXPECT_EQ(settings.preset, Preset::Classic);
    EXPECT_FALSE(settings.mods_enabled);
}
TEST_F(Options, EngineArguments) {
    EXPECT_EQ(app::engine_arguments(parse({})), "");
    EXPECT_EQ(app::engine_arguments(parse({"--level=Alk.AlkWOB", "--character=iceman", "--no-movies"})), "-noMovies -Level=Alk.AlkWOB -Character=Iceman");
}
