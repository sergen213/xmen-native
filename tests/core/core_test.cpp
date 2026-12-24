#include <clocale>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <gtest/gtest.h>
#include <iterator>
#include <tuple>
#include "core/atomic_file.h"
#include "core/config.h"
#include "core/paths.h"

namespace fs = std::filesystem;
using namespace xmn;

namespace {
class Core : public testing::Test {
protected:
    void SetUp() override {
        std::string t = (fs::temp_directory_path() / "xmn-core-ğüß XXXXXX").string();
        ASSERT_NE(::mkdtemp(t.data()), nullptr);
        dir = t;
    }
    void TearDown() override { fs::remove_all(dir); }
    static void put(const fs::path& p, std::string_view s) { fs::create_directories(p.parent_path()); std::ofstream(p, std::ios::binary) << s; }
    static std::string get(const fs::path& p) { std::ifstream in(p, std::ios::binary); return {std::istreambuf_iterator<char>(in), {}}; }
    fs::path dir;
};
} // namespace

TEST_F(Core, ResolveIgnoresAsciiCaseAndSlashStyle) {
    put(dir / "Levels/Level1.x13", "x");
    EXPECT_EQ(resolve_nocase(dir, "levels\\LEVEL1.X13"), dir / "Levels/Level1.x13");
    EXPECT_EQ(resolve_nocase(dir, "./LEVELS//level1.x13"), dir / "Levels/Level1.x13");
    EXPECT_EQ(resolve_nocase(dir, "levels\\new.x13"), std::nullopt);
    EXPECT_EQ(resolve_nocase(dir, "levels\\New.x13", true), dir / "Levels/New.x13");
    EXPECT_EQ(resolve_nocase(dir, "nowhere\\new.x13", true), std::nullopt);
}
TEST_F(Core, ResolveRejectsEscapes) {
    put(dir / "in/a", "x");
    put(dir / "b", "x");
    for (const char* p : {"..\\b", "a\\..\\..\\b", "/etc/passwd", "\\b", "C:\\b", "C:b", "a:stream"}) EXPECT_EQ(resolve_nocase(dir / "in", p, true), std::nullopt) << p;
}
// strcasecmp() treats 'I' and 'i' as different letters once an application called setlocale() in Turkey.
TEST_F(Core, ResolveIsIndependentOfTurkishLocale) {
    put(dir / "MPlevels/MPLEVEL1.X13", "x");
    if (!std::setlocale(LC_ALL, "tr_TR.UTF-8")) GTEST_SKIP() << "tr_TR.UTF-8 is not installed";
    const auto found = resolve_nocase(dir, "mplevels\\mplevel1.x13");
    std::setlocale(LC_ALL, "C");
    EXPECT_EQ(found, dir / "MPlevels/MPLEVEL1.X13");
}
TEST_F(Core, PathsIgnoreRelativeXdgVariables) {
    ::setenv("HOME", "/home/someone", 1);
    ::setenv("XDG_DATA_HOME", "relative", 1);
    ::setenv("XDG_CONFIG_HOME", "/etc/xdg-test", 1);
    const Paths p = Paths::from_environment();
    EXPECT_EQ(p.data, "/home/someone/.local/share/xmen-native");
    EXPECT_EQ(p.config_file(), "/etc/xdg-test/xmen-native/config.ini");
}
TEST_F(Core, PortableFolderBesideTheAppImage) {
    ::setenv("APPIMAGE", (dir / "xmen.AppImage").c_str(), 1);
    ::setenv("XDG_DATA_HOME", "/elsewhere", 1);
    EXPECT_EQ(Paths::from_environment().data, "/elsewhere/xmen-native");
    fs::create_directory(dir / "xmen-native-data");
    const Paths p = Paths::from_environment();
    EXPECT_EQ(p.data, dir / "xmen-native-data/data");
    EXPECT_EQ(p.config_file(), dir / "xmen-native-data/config/config.ini");
    ::unsetenv("APPIMAGE");
}
TEST_F(Core, SettingsRoundTripKeepsUnknownKeys) {
    const fs::path file = dir / "sub/config.ini";
    put(file, "[future]\noption = 7\nbroken line\n[launcher]\nlanguage = de\n");
    Settings s = Settings::load(file);
    EXPECT_EQ(s.launcher_language, "de");
    s.game_dir = "/oyunlar/Türkçe klasör/Größe = 1";
    s.mouse_sensitivity = 1.25;
    s.window_mode = WindowMode::Exclusive;
    ASSERT_TRUE(s.save(file));
    const Settings again = Settings::load(file);
    EXPECT_EQ(again.game_dir, s.game_dir);
    EXPECT_EQ(again.mouse_sensitivity, 1.25);
    EXPECT_EQ(again.window_mode, WindowMode::Exclusive);
    IniFile ini;
    ini.load(file);
    EXPECT_EQ(ini.get("future.option"), "7");
    EXPECT_EQ(std::distance(fs::directory_iterator(file.parent_path()), {}), 1);
}
TEST_F(Core, SettingsRoundTripEveryKind) {
    const fs::path file = dir / "config.ini";
    Settings s;
    s.preset = Preset::Cinematic;
    s.custom.msaa = 8; s.custom.shadows = Shadows::RayTraced; s.custom.exposure = -1.5; s.custom.contact_shadows = true;
    s.fov.iceman = 1.25; s.subtitles = Subtitles::Off; s.channels = Channels::Surround71; s.vibration = 0;
    s.bindings[size_t(Action::Fury)] = {"[", "Mouse 4", "", "righttrigger"}; // "[" must not read as a section
    s.bindings[size_t(Action::Jump)] = {"", "", "", ""};
    ASSERT_TRUE(s.save(file));
    const Settings again = Settings::load(file);
    EXPECT_EQ(again.preset, Preset::Cinematic);
    EXPECT_EQ(again.custom, s.custom);
    EXPECT_EQ(again.graphics(), graphics_of(Preset::Cinematic));
    EXPECT_EQ(again.fov.iceman, 1.25);
    EXPECT_EQ(again.subtitles, Subtitles::Off);
    EXPECT_EQ(again.channels, Channels::Surround71);
    EXPECT_EQ(again.vibration, 0);
    EXPECT_EQ(again.bindings, s.bindings);
    ASSERT_TRUE(again.save(dir / "second.ini"));
    EXPECT_EQ(get(dir / "second.ini"), get(file));
}
// Changing one switch starts from the picture the player sees, and trying a preset does not lose his own choices.
TEST_F(Core, CustomizeStartsFromThePreset) {
    Settings s;
    EXPECT_EQ(s.graphics(), Graphics{}) << "Classic adds nothing";
    s.preset = Preset::High;
    s.customize().bloom = 0;
    Graphics expected = graphics_of(Preset::High);
    expected.bloom = 0;
    EXPECT_EQ(s.preset, Preset::Custom);
    EXPECT_EQ(s.graphics(), expected);
    s.preset = Preset::Low;
    s.preset = Preset::Custom;
    EXPECT_EQ(s.graphics(), expected);
}
TEST_F(Core, SettingsKeepDefaultsForGarbage) {
    put(dir / "c.ini", "[input]\nmouse_sensitivity = nan\n[display]\nvsync = maybe\nfps_limit = 99999\nhud_scale = 0\nwidth = 12x\nrenderer = metal\n"
                       "[graphics]\nmsaa = 6\nanisotropy = 3\npreset = best\nexposure = -99\n");
    const Settings s = Settings::load(dir / "c.ini");
    EXPECT_EQ(s.mouse_sensitivity, 1.0);
    EXPECT_TRUE(s.vsync);
    EXPECT_EQ(s.fps_limit, 1000);
    EXPECT_EQ(s.hud_scale, 0.5);
    EXPECT_EQ(s.width, 0);
    EXPECT_EQ(s.renderer, Backend::Auto);
    EXPECT_EQ(s.custom.msaa, 4);
    EXPECT_EQ(s.custom.anisotropy, 2);
    EXPECT_EQ(s.preset, Preset::Classic);
    EXPECT_EQ(s.custom.exposure, -4);
}
TEST_F(Core, AtomicWriteFollowsSymlinkAndKeepsOldFileOnFailure) {
    put(dir / "dotfiles/config.ini", "old");
    fs::create_symlink("dotfiles/config.ini", dir / "link.ini");
    ASSERT_TRUE(write_file_atomic(dir / "link.ini", "new"));
    EXPECT_TRUE(fs::is_symlink(dir / "link.ini"));
    EXPECT_EQ(get(dir / "dotfiles/config.ini"), "new");
    fs::create_directories(dir / "occupied/x");
    EXPECT_FALSE(write_file_atomic(dir / "occupied", "data"));
    EXPECT_TRUE(fs::exists(dir / "occupied/x"));
    EXPECT_EQ(std::distance(fs::directory_iterator(dir), {}), 3);
}
