// Saved games, settings of the original, and mods.
#include <cstdlib>
#include <gtest/gtest.h>
#include <sys/file.h>
#include <fcntl.h>
#include <unistd.h>
#include "fixtures.h"
#include "installer/mods.h"
#include "installer/saves.h"

using namespace fixture;

namespace {
class Content : public testing::Test {
protected:
    void SetUp() override {
        std::string t = (fs::temp_directory_path() / "xmn content ğ XXXXXX").string();
        ASSERT_NE(::mkdtemp(t.data()), nullptr);
        dir = t;
        paths = {dir / "data", dir / "config", dir / "cache", dir / "state"};
        documents = paths.saves();
    }
    void TearDown() override { fs::remove_all(dir); }
    static std::string save_file(const std::string& name) {
        std::string d(2092, '\0');
        d.replace(12, name.size(), name);
        return d;
    }
    fs::path make_mod(const std::string& id, const std::string& more, const Files& files) {
        const fs::path at = dir / "source" / id;
        put(at / "mod.json", "{\"id\": \"" + id + "\"" + (more.empty() ? "" : ", ") + more + "}");
        for (const auto& [name, content] : files) put(at / "files" / name, content);
        return at;
    }
    std::vector<std::string> active() {
        std::vector<std::string> out;
        for (const auto& p : mods::overlays(paths, {})) out.push_back(p.parent_path().filename().string());
        return out;
    }
    fs::path dir, documents;
    Paths paths;
};
} // namespace

TEST_F(Content, SavesComeInAndGoOutAndLeaveBackups) {
    put(dir / "old/Save/Data.Dat", save_file("Logan"));
    put(dir / "old/Save/saveimage.dat", "picture");
    EXPECT_FALSE(saves::export_saves(documents, dir / "out.zip"));
    ASSERT_TRUE(saves::import_saves(paths, documents, dir / "old"));
    EXPECT_EQ(saves::look(documents).profiles, std::vector<std::string>{"Logan"});
    EXPECT_TRUE(saves::list_backups(paths).empty());

    ASSERT_TRUE(saves::export_saves(documents, dir / "out.zip"));
    make_archive(dir / "other.zip", {{"somebody/readme.txt", "x"}, {"somebody/Save/DATA.DAT", save_file("Kurt")}});
    ASSERT_TRUE(saves::import_saves(paths, documents, dir / "other.zip"));
    EXPECT_EQ(saves::look(documents).profiles, std::vector<std::string>{"Kurt"});
    EXPECT_FALSE(fs::exists(documents / "Save/saveimage.dat")) << "sets are not mixed";
    ASSERT_EQ(saves::list_backups(paths).size(), 1u);
    ASSERT_TRUE(saves::restore_backup(paths, documents, saves::list_backups(paths)[0].folder));
    EXPECT_EQ(get(documents / "Save/saveimage.dat"), "picture");
    ASSERT_TRUE(saves::import_saves(paths, documents, dir / "out.zip"));
    EXPECT_EQ(saves::look(documents).profiles, std::vector<std::string>{"Logan"});
    ASSERT_EQ(saves::list_backups(paths).size(), 3u);
    EXPECT_TRUE(saves::remove_backup(paths, saves::list_backups(paths)[0].folder));
    EXPECT_EQ(saves::list_backups(paths).size(), 2u);
    EXPECT_FALSE(saves::remove_backup(paths, documents));

    // The game takes the first folder that does not start with a dot for its saves.
    std::vector<std::string> visible;
    for (const auto& e : fs::directory_iterator(documents)) if (!e.path().filename().native().starts_with('.')) visible.push_back(e.path().filename());
    EXPECT_EQ(visible, std::vector<std::string>{"Save"});
}

TEST_F(Content, DamagedSavesAndARunningGameChangeNothing) {
    put(dir / "good/Data.Dat", save_file("Bobby"));
    ASSERT_TRUE(saves::import_saves(paths, documents, dir / "good/Data.Dat"));
    put(dir / "short/Save/Data.Dat", save_file("Kurt").substr(0, 1000));
    EXPECT_FALSE(saves::look(dir / "short").problem.empty());
    EXPECT_FALSE(saves::import_saves(paths, documents, dir / "short"));
    EXPECT_FALSE(saves::import_saves(paths, documents, dir / "data/nothing"));
    const int fd = ::open((documents / ".lock").c_str(), O_RDWR);
    ASSERT_EQ(::flock(fd, LOCK_EX | LOCK_NB), 0);
    EXPECT_FALSE(saves::import_saves(paths, documents, dir / "good"));
    ::close(fd);
    EXPECT_EQ(get(documents / "Save/Data.Dat"), save_file("Bobby"));
    EXPECT_TRUE(saves::list_backups(paths).empty());
}

TEST_F(Content, SavesAreFoundInWinePrefixes) {
    ::setenv("HOME", (dir / "home").c_str(), 1);
    ::setenv("XDG_DATA_HOME", (dir / "home/data").c_str(), 1);
    const fs::path user = dir / "home/.wine/drive_c/users/me";
    put(user / "Documents/Activision/X-Men The Official Game/Save/Data.Dat", save_file("Logan"));
    fs::create_directory_symlink("Documents", user / "My Documents");
    ASSERT_EQ(saves::detect_external().size(), 1u);
}

TEST_F(Content, SettingsOfTheOriginal) {
    put(dir / "user.reg", "WINE REGISTRY Version 2\n\n[Software\\\\Activision\\\\X-Men The Official Game\\\\Profile0] 1166000000\n#time=1c70\n\"width\"=dword:00000500\n\"blob\"=hex:01,02,\\\n  03\n\n[Software\\\\Other] 1\n\"secret\"=\"x\"\n");
    ASSERT_TRUE(saves::import_registry(paths, dir / "user.reg"));
    const std::string want = "Windows Registry Editor Version 5.00\n\n[HKEY_CURRENT_USER\\Software\\Activision\\X-Men The Official Game\\Profile0]\n\"width\"=dword:00000500\n\"blob\"=hex:01,02,03\n";
    EXPECT_EQ(get(saves::registry_file(paths)), want);
    std::string wide = "\xff\xfe";
    for (const char c : want) { if (c == '\n') wide += std::string("\r\0", 2); wide += c; wide += '\0'; }
    put(dir / "export.reg", wide);
    ASSERT_TRUE(saves::import_registry(paths, dir / "export.reg"));
    EXPECT_EQ(get(saves::registry_file(paths)), want);
    put(dir / "empty.reg", "[Software\\\\Other] 1\n\"secret\"=\"x\"\n");
    EXPECT_FALSE(saves::import_registry(paths, dir / "empty.reg"));
}

TEST_F(Content, ModsAreInstalledOrderedAndResolved) {
    make_archive(dir / "base.zip", {{"base-1.0/mod.json", R"({"id": "base", "name": "Base", "version": "1.10"})"}, {"base-1.0/files/assets/Tuning.xml", "base"}, {"base-1.0/files/shaders/A.txt", "a"}});
    ASSERT_TRUE(mods::install(paths, dir / "base.zip"));
    ASSERT_TRUE(mods::install(paths, make_mod("child", R"("requires": [{"id": "base", "version": "1.9"}])", {{"Assets/tuning.XML", "child"}})));
    ASSERT_TRUE(mods::install(paths, make_mod("rival", R"("conflicts": ["child"])", {{"assets/x.xml", "x"}})));
    ASSERT_TRUE(mods::install(paths, make_mod("future", R"("native": "99.0")", {{"assets/y.xml", "y"}})));
    ASSERT_TRUE(mods::install(paths, make_mod("orphan", R"("requires": ["child", "gone"])", {{"assets/z.xml", "z"}})));
    EXPECT_FALSE(mods::install(paths, make_mod("trainer", "", {{"xmen.exe", "x"}})));
    make_archive(dir / "evil.zip", {{"mod.json", R"({"id": "../evil"})"}, {"files/a", "x"}});
    EXPECT_FALSE(mods::install(paths, dir / "evil.zip"));

    const auto all = mods::list(paths);
    ASSERT_EQ(all.size(), 5u);
    auto state = mods::load_state(paths, all);
    EXPECT_TRUE(active().empty()) << "a new mod is off";
    auto& p = state.profile();
    p = {{"child", true}, {"rival", true}, {"base", true}, {"future", true}, {"orphan", true}};
    const auto issue_of = [&](const std::string& id) { for (const auto& i : mods::check(all, p)) if (i.id == id) return std::optional(i.kind); return std::optional<mods::Issue::Kind>(); };
    using Kind = mods::Issue::Kind;
    EXPECT_EQ(issue_of("child"), Kind::WrongOrder);
    EXPECT_EQ(issue_of("rival"), Kind::Conflict);
    EXPECT_EQ(issue_of("future"), Kind::NeedsNative);
    EXPECT_EQ(issue_of("orphan"), Kind::NeedsMissing);
    mods::sort_by_needs(all, p);
    EXPECT_EQ(issue_of("child"), std::nullopt);
    const auto both = mods::overlaps(all, p);
    ASSERT_EQ(both.size(), 1u);
    EXPECT_EQ(both[0].file, "assets/tuning.xml");
    EXPECT_EQ(both[0].ids, (std::vector<std::string>{"base", "child"}));
    ASSERT_TRUE(mods::save_state(paths, state));
    EXPECT_EQ(active(), (std::vector<std::string>{"child", "base"})) << "the winner first";
    Settings safe;
    safe.mods_enabled = false;
    EXPECT_TRUE(mods::overlays(paths, safe).empty());

    p[0].enabled = false; // base
    EXPECT_EQ(issue_of("child"), Kind::NeedsDisabled);
    state.profiles["empty"] = {};
    state.active = "empty";
    ASSERT_TRUE(mods::save_state(paths, state));
    EXPECT_TRUE(active().empty());
    EXPECT_EQ(mods::load_state(paths, all).profiles.at("default"), state.profiles.at("default"));
    ASSERT_TRUE(mods::remove(paths, "base"));
    EXPECT_EQ(mods::load_state(paths, mods::list(paths)).profiles.at("default").size(), 4u);
}
