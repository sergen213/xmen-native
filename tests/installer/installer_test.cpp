// Import, repair and management of installations, on synthetic media.
#include <algorithm>
#include <csignal>
#include <cstdlib>
#include <gtest/gtest.h>
#include <sys/wait.h>
#include <unistd.h>
#include "core/config.h"
#include "fixtures.h"
#include "installer/cli.h"

using namespace fixture;

namespace {
bool lacks(const std::vector<MissingResource>& all, Resource r) { return std::ranges::contains(all, r, &MissingResource::resource); }

class Installer : public testing::Test {
protected:
    void SetUp() override {
        // Spaces and every alphabet the specification names.
        std::string t = (fs::temp_directory_path() / "xmn Żółć ěšč ığşİ Straße Игра XXXXXX").string();
        ASSERT_NE(::mkdtemp(t.data()), nullptr);
        dir = t;
        ::setenv("HOME", (dir / "home").c_str(), 1);
        ::setenv("XDG_DATA_HOME", (dir / "home/data").c_str(), 1);
        ::setenv("XDG_CONFIG_HOME", (dir / "home/config").c_str(), 1);
        ::setenv("XDG_STATE_HOME", (dir / "home/state").c_str(), 1);
        ::setenv("XDG_CACHE_HOME", (dir / "home/cache").c_str(), 1);
        ::unsetenv("WINEPREFIX");
        paths = Paths::from_environment();
    }
    void TearDown() override {
        detail::free_bytes_override = {};
        std::error_code ec;
        for (fs::recursive_directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec))
            if (it->is_directory() && !it->is_symlink()) fs::permissions(it->path(), fs::perms::owner_all, fs::perm_options::add, ec);
        fs::remove_all(dir);
    }

    // The first disc has the header, the first cabinet and the program, the second everything else.
    static std::pair<Files, Files> two_discs() {
        const SetupFiles s = make_setup(game());
        Files second = s.loose;
        second["data2.cab"] = s.cab2;
        return {{{"Setup.exe", "setup program"}, {"data1.hdr", s.header}, {"data1.cab", s.cab1}}, second};
    }
    static Files one_disc() {
        auto [first, second] = two_discs();
        first.merge(second);
        return first;
    }
    static void write_folder(const fs::path& at, const Files& files) { for (const auto& [name, content] : files) put(at / name, content); }
    Result import(const fs::path& media, bool replace = false, const ProgressFn& progress = {}, const DiscFn& next = {}) {
        return import_media(paths, {.media = media, .destination_root = {}, .discs = {}, .next_disc = next, .replace = replace}, progress, cancel);
    }
    static Files content(const fs::path& at) {
        Files out;
        for (const auto& e : fs::recursive_directory_iterator(at))
            if (e.is_regular_file() && e.path().filename() != "manifest.json") out[e.path().lexically_relative(at).string()] = get(e.path());
        return out;
    }
    // Imports, expects the complete game, and cleans up for the next medium.
    void expect_game(const fs::path& media, const DiscFn& next = {}) {
        const Result r = import(media, false, {}, next);
        ASSERT_TRUE(r) << media << ": " << r.message;
        EXPECT_EQ(content(r.installation->game_dir), game()) << media;
        EXPECT_TRUE(r.installation->version.supported) << media;
        EXPECT_TRUE(validate(r.installation->game_dir, true).complete) << media;
        EXPECT_EQ(count(paths.installs()), 1u) << "no staging directory stays";
        fs::remove_all(paths.installs());
    }
    static size_t count(const fs::path& p) { std::error_code ec; return size_t(std::distance(fs::directory_iterator(p, ec), {})); }
    static int cli(std::vector<std::string> args) {
        testing::internal::CaptureStdout();
        testing::internal::CaptureStderr();
        const int code = run_cli(args).value_or(-1);
        testing::internal::GetCapturedStdout();
        testing::internal::GetCapturedStderr();
        return code;
    }

    const Originals originals;
    fs::path dir;
    Paths paths;
    std::atomic<bool> cancel{false};
};
} // namespace

// ---- every kind of medium ----------------------------------------------------------------------------------------
TEST_F(Installer, GameFolder) {
    Files old = game();
    old["trainer.exe"] = old["assets/evil.dll"] = "not ours";
    old["Play.bat"] = "not ours";
    old["assets/levels/Mine/own.DAT"] = "a level of the player";
    write_folder(dir / "Program Files/X-Men", old);
    fs::create_symlink("/etc/passwd", dir / "Program Files/X-Men/assets/passwd.txt");
    fs::create_directory_symlink("/etc", dir / "Program Files/X-Men/assets/etc");
    const MediaInfo info = inspect(dir / "Program Files");
    EXPECT_EQ(info.kind, MediaKind::GameFolder);
    EXPECT_EQ(info.program, Program::Modified);
    EXPECT_EQ(info.languages, (std::vector<std::string>{"English", "French"}));
    EXPECT_TRUE(info.missing.empty());
    EXPECT_EQ(inspect(dir / "Program Files/X-Men/Xmen.exe").kind, MediaKind::GameFolder);
    const Result r = import(dir / "Program Files");
    ASSERT_TRUE(r) << r.message;
    Files want = game();
    want["assets/levels/Mine/own.DAT"] = "a level of the player";
    EXPECT_EQ(content(r.installation->game_dir), want) << "the game and own levels, but no foreign program and nothing behind links";
}

TEST_F(Installer, Archives) {
    Files packed;
    for (const auto& [name, data] : game()) packed["X-Men ě/" + name] = data;
    packed["X-Men ě/crack.exe"] = "not ours";
    packed["__MACOSX/X-Men ě/._Xmen.exe"] = "debris";
    make_archive(dir / "game.zip", packed);
    make_archive(dir / "game.7z", packed, true);
    make_archive(dir / "twice.zip", {{"readme.txt", "x"}, {"inner/game.zip", get(dir / "game.zip")}});
    make_archive(dir / "disc.zip", {{"image/Game.iso", make_iso(one_disc())}});
    make_archive(dir / "setup.7z", one_disc(), true);
    EXPECT_EQ(inspect(dir / "game.zip").program, Program::Modified) << "known without unpacking";
    EXPECT_EQ(inspect(dir / "disc.zip").inside, MediaKind::DiscImage);
    EXPECT_TRUE(inspect(dir / "setup.7z").missing.empty());
    for (const char* name : {"game.zip", "game.7z", "twice.zip", "disc.zip", "setup.7z"}) expect_game(dir / name);
}

TEST_F(Installer, ArchiveInParts) {
    make_archive(dir / "game.7z", game(), true);
    const std::string all = get(dir / "game.7z");
    fs::remove(dir / "game.7z");
    const size_t third = all.size() / 3 + 1;
    for (size_t i = 0; i < 3; ++i) put(dir / std::format("game.7z.{:03}", i + 1), all.substr(i * third, third));
    expect_game(dir / "game.7z.001");
}

TEST_F(Installer, ImagesAndSetups) {
    const std::string iso = make_iso(one_disc());
    put(dir / "a/disc.iso", iso);
    put(dir / "b/raw under a wrong name.iso", raw_sectors(iso));
    put(dir / "c/GAME (Track 1).BIN", raw_sectors(iso));
    put(dir / "c/game.cue", "FILE \"C:\\Rips\\game (track 1).bin\" BINARY\r\n  TRACK 01 MODE1/2352\r\n    INDEX 01 00:00:00\r\n");
    write_folder(dir / "d", one_disc());
    EXPECT_EQ(inspect(dir / "a/disc.iso").kind, MediaKind::DiscImage);
    EXPECT_EQ(inspect(dir / "c/GAME (Track 1).BIN").kind, MediaKind::CueSheet) << "found beside the image";
    EXPECT_EQ(inspect(dir / "d").kind, MediaKind::DiscFolder);
    for (const char* medium : {"a/disc.iso", "a", "b/raw under a wrong name.iso", "c/game.cue", "d", "d/Setup.exe", "d/data1.cab"}) expect_game(dir / medium);
}

TEST_F(Installer, DiscsAreFoundByTheirNames) {
    const auto [first, second] = two_discs();
    put(dir / "a/X-Men CD1.iso", make_iso(first));
    put(dir / "a/X-Men CD2.iso", make_iso(second));
    write_folder(dir / "b/Disc 1", first);
    write_folder(dir / "b/Disc 2", second);
    make_archive(dir / "c.zip", {{"CD 1/image.iso", get(dir / "a/X-Men CD1.iso")}, {"CD 2/image.iso", get(dir / "a/X-Men CD2.iso")}});
    EXPECT_EQ(inspect(dir / "a/X-Men CD2.iso").discs.size(), 2u);
    for (const char* medium : {"a/X-Men CD1.iso", "a/X-Men CD2.iso", "a", "b/Disc 1", "b", "c.zip"}) expect_game(dir / medium);
}

TEST_F(Installer, MissingDiscsAreAskedFor) {
    const auto [first, second] = two_discs();
    put(dir / "one.iso", make_iso(first));
    put(dir / "two.iso", make_iso(second));
    EXPECT_EQ(import(dir / "one.iso").error, Error::MissingDisc);
    EXPECT_TRUE(import_media(paths, {.media = dir / "one.iso", .destination_root = {}, .discs = {dir / "two.iso"}, .next_disc = {}}, {}, cancel));
    fs::remove_all(paths.installs());

    std::vector<DiscRequest> asked;
    expect_game(dir / "one.iso", [&](const DiscRequest& r) -> std::optional<fs::path> {
        asked.push_back(r);
        return asked.size() == 1 ? dir / "one.iso" : asked.size() == 2 ? dir / "absent.iso" : dir / "two.iso";
    });
    ASSERT_EQ(asked.size(), 3u);
    EXPECT_EQ(asked[0].number, 2);
    EXPECT_EQ(asked[0].wanted, "data2.cab");
    EXPECT_FALSE(asked[1].problem.empty()) << "the first disc again";
    EXPECT_NE(asked[2].problem, asked[1].problem);

    // Another disc in the same drive, which is always at the same place.
    write_folder(dir / "drive", first);
    expect_game(dir / "drive", [&](const DiscRequest&) { fs::remove_all(dir / "drive"); write_folder(dir / "drive", second); return std::optional(dir / "drive"); });
    write_folder(dir / "again", first);
    EXPECT_EQ(import(dir / "again", false, {}, [](const DiscRequest&) { return std::nullopt; }).error, Error::Cancelled);
    EXPECT_FALSE(fs::exists(paths.installs()));
}

// innoextract itself is not tested here: a script stands in for it and does what its documentation says.
TEST_F(Installer, InnoSetup) {
    put(dir / "setup_x_men.exe", "MZ" + std::string(100, ' ') + "Inno Setup Setup Data (5.5.7)");
    const std::string old = std::getenv("PATH");
    ::setenv("PATH", (dir / "nowhere").c_str(), 1);
    EXPECT_EQ(inspect(dir / "setup_x_men.exe").code, Error::MissingTool);
    write_folder(dir / "unpacked/app", game());
    std::string list;
    for (const auto& [name, data] : game()) list += "app/" + name + "\n";
    put(dir / "list", list);
    put(dir / "bin/innoextract", "#!/bin/sh\nif [ \"$1\" = --list ]; then exec cat '" + (dir / "list").string() + "'; fi\nwhile [ \"$1\" != --output-dir ]; do shift; done\nexec cp -r '" + (dir / "unpacked/app").string() + "' \"$2/app\"\n");
    fs::permissions(dir / "bin/innoextract", fs::perms::owner_all);
    ::setenv("PATH", ((dir / "bin").string() + ":" + old).c_str(), 1);
    const MediaInfo info = inspect(dir / "setup_x_men.exe");
    EXPECT_EQ(info.kind, MediaKind::InnoSetup) << info.error;
    EXPECT_TRUE(info.missing.empty());
    expect_game(dir / "setup_x_men.exe");
    ::setenv("PATH", old.c_str(), 1);
}

// ---- things that are not the game --------------------------------------------------------------------------------
TEST_F(Installer, InvalidSelections) {
    put(dir / "broken.zip", "PK\x03\x04" + noise(5000, 1));
    put(dir / "text.zip", "this is no archive");
    put(dir / "noise.iso", noise(100'000, 2));
    put(dir / "other.iso", make_iso({{"readme.txt", "x"}}));
    make_archive(dir / "photos.zip", {{"holiday.jpg", "x"}});
    make_archive(dir / "nocd.zip", {{"NoCD/xmen.exe", "x"}});
    put(dir / "e/setup.exe", "MZ unknown setup");
    write_folder(dir / "other setup", {{"data1.hdr", make_setup({{"other.exe", "x"}, {"assets/levels/a", "x"}, {"assets/Movie/b", "x"}}).header}});
    put(dir / "f/one.cue", "FILE \"gone.bin\" BINARY\nTRACK 01 MODE1/2352\nINDEX 01 00:00:00\n");
    fs::create_directory(dir / "empty");
    const std::pair<const char*, Error> cases[] = {{"absent.iso", Error::NotFound}, {"text.zip", Error::UnknownMedia}, {"noise.iso", Error::UnknownMedia}, {"other.iso", Error::NotTheGame}, {"photos.zip", Error::NotTheGame},
        {"nocd.zip", Error::NotTheGame}, {"e/setup.exe", Error::UnknownMedia}, {"other setup", Error::NotTheGame}, {"f/one.cue", Error::MissingCompanion}, {"empty", Error::NotTheGame}};
    for (const auto& [name, code] : cases) {
        EXPECT_EQ(inspect(dir / name).code, code) << name;
        EXPECT_EQ(import(dir / name).error, code) << name;
    }
    EXPECT_FALSE(import(dir / "broken.zip"));
    EXPECT_FALSE(fs::exists(paths.installs()));
}

TEST_F(Installer, ArchiveNamesCannotLeaveTheDestination) {
    for (const char* evil : {"../../evil.xml", "/tmp/evil.xml", "assets/../../evil.xml"}) {
        Files members = game();
        members[evil] = "evil";
        make_archive(dir / "evil.zip", members);
        EXPECT_EQ(import(dir / "evil.zip").error, Error::InvalidData) << evil;
    }
    EXPECT_FALSE(fs::exists(paths.installs()));
    EXPECT_FALSE(fs::exists(dir / "evil.xml"));
}

TEST_F(Installer, OtherPrograms) {
    Files other = game();
    other["Xmen.exe"] = laid_out_program();
    write_folder(dir / "unverified", other);
    const Result r = import(dir / "unverified");
    ASSERT_TRUE(r) << r.message;
    EXPECT_EQ(r.installation->version.program, Program::Unverified);
    EXPECT_TRUE(r.installation->version.supported);
    EXPECT_TRUE(r.installation->version.id.starts_with("unverified-"));
    other["Xmen.exe"] = "MZ wrapped by copy protection";
    write_folder(dir / "foreign", other);
    const Result f = import(dir / "foreign");
    ASSERT_TRUE(f) << f.message;
    EXPECT_FALSE(f.installation->version.supported);
    EXPECT_NE(f.installation->game_dir, r.installation->game_dir);
    other.erase("Xmen.exe");
    write_folder(dir / "without", other);
    EXPECT_EQ(import(dir / "without").error, Error::AlreadyImported) << "it adds nothing";
    fs::remove_all(paths.installs());
    const Result w = import(dir / "without");
    ASSERT_TRUE(w) << w.message;
    EXPECT_TRUE(lacks(w.installation->missing, Resource::Program));
    EXPECT_TRUE(w.message.contains("NOT complete")) << w.message;
}

// ---- damage, space, cancellation, interruption ---------------------------------------------------------------------
TEST_F(Installer, DamagedMedia) {
    Files f = one_disc();
    const std::string film = "movies/intro.sfd";
    f[film][500] ^= 1;
    write_folder(dir / "scratched film", f);
    const Result r = import(dir / "scratched film");
    ASSERT_TRUE(r) << r.message;
    EXPECT_TRUE(lacks(r.installation->missing, Resource::Movies)) << "a film can be left out, but not silently";
    EXPECT_TRUE(r.message.contains("intro.sfd"));
    fs::remove_all(paths.installs());

    f = one_disc();
    f["data2.cab"][f["data2.cab"].size() - 3000] ^= 1;
    write_folder(dir / "scratched data", f);
    EXPECT_EQ(import(dir / "scratched data").error, Error::InvalidData);
    const std::string whole = make_iso(one_disc());
    put(dir / "short.iso", whole.substr(0, whole.size() / 2));
    EXPECT_EQ(import(dir / "short.iso").error, Error::InvalidData);
    make_archive(dir / "game.zip", game());
    put(dir / "game.zip", get(dir / "game.zip").substr(0, 100'000));
    EXPECT_FALSE(import(dir / "game.zip"));
    EXPECT_FALSE(fs::exists(paths.installs()));
}

TEST_F(Installer, NotEnoughSpace) {
    put(dir / "disc.iso", make_iso(one_disc()));
    detail::free_bytes_override = [](const fs::path&) { return uint64_t(1000); };
    const Result r = import(dir / "disc.iso");
    EXPECT_EQ(r.error, Error::NoSpace);
    EXPECT_TRUE(r.message.contains("MB needed")) << r.message;
    EXPECT_FALSE(fs::exists(paths.installs()));
    make_archive(dir / "disc.zip", {{"disc.iso", make_iso(one_disc())}});
    EXPECT_GT(inspect(dir / "disc.zip").required_bytes, inspect(dir / "disc.iso").required_bytes) << "a packed image needs room to be unpacked";
}

TEST_F(Installer, CancellationLeavesNothing) {
    make_archive(dir / "disc.zip", {{"disc.iso", make_iso(one_disc())}});
    for (const Stage stage : {Stage::Inspect, Stage::Unpack, Stage::Extract, Stage::Commit}) {
        cancel = false;
        bool reached = false;
        const Result r = import(dir / "disc.zip", false, [&](const Progress& p) { if (p.stage == stage) { reached = true; cancel = true; } });
        EXPECT_TRUE(reached) << int(stage);
        EXPECT_EQ(r.error, Error::Cancelled) << int(stage) << r.message;
        EXPECT_FALSE(fs::exists(paths.installs())) << int(stage);
    }
}

TEST_F(Installer, KilledImportIsCleanedUp) {
    put(dir / "disc.iso", make_iso(one_disc()));
    const pid_t child = ::fork();
    if (child == 0) {
        import(dir / "disc.iso", false, [](const Progress& p) { if (p.stage == Stage::Commit) ::raise(SIGKILL); });
        ::_exit(0);
    }
    int status = 0;
    ::waitpid(child, &status, 0);
    ASSERT_TRUE(WIFSIGNALED(status));
    ASSERT_EQ(count(paths.installs()), 1u);
    EXPECT_TRUE(list_installations(paths).empty()) << "a partial import is not an installation";
    EXPECT_TRUE(remove_stale_staging(paths));
    EXPECT_EQ(count(paths.installs()), 0u);
    EXPECT_FALSE(remove_stale_staging(paths));
    bool removed = true;
    EXPECT_TRUE(import(dir / "disc.iso", false, [&](const Progress& p) { if (p.stage == Stage::Extract) removed = remove_stale_staging(paths); }));
    EXPECT_FALSE(removed) << "the cleanup spares a running import";
}

TEST_F(Installer, ReadOnlySourcesStayUntouched) {
    write_folder(dir / "disc", one_disc());
    const Files before = content(dir / "disc");
    for (const auto& e : fs::recursive_directory_iterator(dir / "disc")) if (e.is_regular_file()) fs::permissions(e.path(), fs::perms::owner_read);
    fs::permissions(dir / "disc", fs::perms::owner_read | fs::perms::owner_exec);
    expect_game(dir / "disc");
    EXPECT_EQ(content(dir / "disc"), before);
}

// ---- duplicates, reimport, repair, moving --------------------------------------------------------------------------
TEST_F(Installer, DuplicatesAndReimport) {
    write_folder(dir / "game", game());
    put(dir / "disc.iso", make_iso(one_disc()));
    const Result first = import(dir / "game");
    ASSERT_TRUE(first) << first.message;
    const fs::path at = first.installation->game_dir;
    EXPECT_EQ(import(dir / "disc.iso").error, Error::AlreadyImported) << "the same game on another medium";
    put(at / "assets/levels/Mine/own.DAT", "my level");
    put(at / "assets/Tuning.xml", "damaged");
    const Result again = import(dir / "disc.iso", true);
    ASSERT_TRUE(again) << again.message;
    EXPECT_EQ(again.installation->game_dir, at);
    Files want = game();
    want["assets/levels/Mine/own.DAT"] = "my level";
    EXPECT_EQ(content(at), want);
    EXPECT_EQ(count(paths.installs()), 1u);
}

TEST_F(Installer, SomebodyElsesDirectoryIsLeftAlone) {
    write_folder(dir / "game", game());
    put(paths.installs() / "xmen/notes.txt", "mine");
    const Result r = import(dir / "game");
    ASSERT_TRUE(r) << r.message;
    EXPECT_EQ(r.installation->id, "xmen-2");
    EXPECT_EQ(get(paths.installs() / "xmen/notes.txt"), "mine");
}

TEST_F(Installer, Repair) {
    make_archive(dir / "game.zip", game());
    const Result first = import(dir / "game.zip");
    ASSERT_TRUE(first);
    const fs::path at = first.installation->game_dir;
    EXPECT_TRUE(repair(paths, *first.installation, dir / "game.zip", {}, cancel).message.contains("intact"));
    std::string flipped = game().at("assets/levels/Alk/one.DAT");
    flipped[10] ^= 1;
    put(at / "assets/levels/Alk/one.DAT", flipped);
    put(at / "assets/audio/common.zsd", "short");
    fs::remove(at / "assets/Movie/intro.sfd");
    put(at / "mine.txt", "mine");
    EXPECT_EQ(validate(at, false).issues.size(), 2u);
    const Validation full = validate(at, true);
    ASSERT_EQ(full.issues.size(), 3u);
    EXPECT_TRUE(std::ranges::any_of(full.issues, [](const ValidationIssue& i) { return i.file == "assets/levels/Alk/one.DAT" && i.kind == ValidationIssue::Kind::Damaged && i.required; }));
    EXPECT_EQ(full.additional, std::vector<std::string>{"mine.txt"});

    Files partly = game();
    partly["assets/audio/common.zsd"] = "another edition";
    write_folder(dir / "partly", partly);
    const Result p = repair(paths, *first.installation, dir / "partly", {}, cancel);
    EXPECT_EQ(p.error, Error::InvalidData);
    EXPECT_TRUE(p.message.contains("common.zsd")) << p.message;
    EXPECT_EQ(get(at / "assets/audio/common.zsd"), "short") << "another edition's file is not a repair";
    ASSERT_TRUE(repair(paths, *first.installation, dir / "game.zip", {}, cancel));
    Files want = game();
    want["mine.txt"] = "mine";
    EXPECT_EQ(content(at), want);
}

TEST_F(Installer, RepairWithoutARecord) {
    write_folder(dir / "game", game());
    const Result first = import(dir / "game");
    ASSERT_TRUE(first);
    const fs::path at = first.installation->game_dir;
    put(at / "manifest.json", "{ torn");
    fs::remove(at / "assets/audio/common.zsd");
    EXPECT_FALSE(validate(at, false).ok);
    ASSERT_EQ(list_installations(paths).size(), 1u);
    const Result r = repair(paths, list_installations(paths)[0], dir / "game", {}, cancel);
    ASSERT_TRUE(r) << r.message;
    EXPECT_TRUE(validate(at, true).complete);
}

TEST_F(Installer, MoveAndRemove) {
    write_folder(dir / "game", game());
    const Result first = import(dir / "game");
    ASSERT_TRUE(first);
    put(first.installation->game_dir / "mine.txt", "mine");
    const fs::path at = dir / "SD card/games ğ";
    const Result moved = move_installation(paths, *first.installation, at, {}, cancel);
    ASSERT_TRUE(moved) << moved.message;
    EXPECT_EQ(moved.installation->game_dir, fs::canonical(at) / "xmen");
    EXPECT_FALSE(fs::exists(first.installation->game_dir));
    Files want = game();
    want["mine.txt"] = "mine";
    EXPECT_EQ(content(moved.installation->game_dir), want);
    ASSERT_EQ(list_installations(paths).size(), 1u) << "the folder is remembered";
    put(moved.installation->game_dir / "assets/Tuning.xml", "damaged");
    EXPECT_EQ(move_installation(paths, *moved.installation, dir / "other", {}, cancel).error, Error::InvalidData);
    EXPECT_FALSE(fs::exists(dir / "other"));
    EXPECT_TRUE(remove_installation(paths, *moved.installation));
    EXPECT_TRUE(list_installations(paths).empty());
    EXPECT_EQ(count(at), 0u);
}

// ---- installations -------------------------------------------------------------------------------------------------
TEST_F(Installer, UsedInPlace) {
    write_folder(dir / "game", game());
    const Result r = register_directory(paths, dir / "game");
    ASSERT_TRUE(r) << r.message;
    EXPECT_FALSE(r.installation->managed);
    EXPECT_TRUE(validate(dir / "game", true).complete) << "known files need no record";
    EXPECT_EQ(repair(paths, *r.installation, dir / "game", {}, cancel).error, Error::InvalidData) << "never changed";
    fs::remove(dir / "game/assets/levels/Alk/one.DAT");
    put(dir / "game/assets/audio/common.zsd", noise(150'000, 77));
    const Validation broken = validate(dir / "game", true);
    EXPECT_EQ(broken.issues.size(), 2u);
    fs::remove(dir / "game/msvcr71.dll");
    EXPECT_FALSE(identify(dir / "game").supported);
    EXPECT_EQ(register_directory(paths, dir).error, Error::NotTheGame);
    EXPECT_TRUE(remove_installation(paths, *r.installation));
    EXPECT_TRUE(list_installations(paths).empty());
    EXPECT_TRUE(fs::exists(dir / "game/Xmen.exe")) << "only forgotten";
}

TEST_F(Installer, FoundInWinePrefixes) {
    write_folder(dir / "home/.wine/drive_c/Program Files/Activision/X-Men", game());
    write_folder(dir / "library/steamapps/compatdata/123/pfx/drive_c/Games/X-Men", game());
    put(dir / "home/data/Steam/steamapps/libraryfolders.vdf", "\"libraryfolders\"\n{\n\t\"0\"\n\t{\n\t\t\"path\"\t\t\"" + (dir / "library").string() + "\"\n\t}\n}\n");
    const auto found = detect_external();
    ASSERT_EQ(found.size(), 2u);
    for (const auto& i : found) {
        EXPECT_TRUE(i.version.supported);
        EXPECT_FALSE(i.managed);
    }
}

TEST_F(Installer, CommandLine) {
    const std::string image = (dir / "disc.iso").string(), folder = (dir / "game").string();
    put(image, make_iso(one_disc()));
    write_folder(folder, game());
    EXPECT_EQ(run_cli(std::vector<std::string>{"--game-dir", "x"}), std::nullopt);
    EXPECT_EQ(cli({"--import-media"}), int(ExitCode::Usage));
    EXPECT_EQ(cli({"--list-installations", "--validate-assets"}), int(ExitCode::Usage));
    EXPECT_EQ(cli({"--validate-assets"}), int(ExitCode::NotFound));
    EXPECT_EQ(cli({"--inspect-media", image}), int(ExitCode::Ok));
    EXPECT_EQ(cli({"--import-iso", folder}), int(ExitCode::BadMedia));
    EXPECT_EQ(cli({"--import-iso", image}), int(ExitCode::Ok));
    EXPECT_EQ(Settings::load(paths.config_file()).game_dir, fs::canonical(paths.installs()) / "xmen");
    EXPECT_EQ(cli({"--import-media", folder}), int(ExitCode::AlreadyImported));
    EXPECT_EQ(cli({"--verify-installation"}), int(ExitCode::Ok));
    put(paths.installs() / "xmen/assets/Tuning.xml", "x");
    EXPECT_EQ(cli({"--validate-assets"}), int(ExitCode::Invalid));
    EXPECT_EQ(cli({"--repair-installation"}), int(ExitCode::Ok)) << "from the medium of the import";
    EXPECT_EQ(cli({"--move-installation", (dir / "moved").string()}), int(ExitCode::Ok));
    EXPECT_EQ(Settings::load(paths.config_file()).game_dir, fs::canonical(dir / "moved") / "xmen");
    EXPECT_EQ(cli({"--import-media=" + image, "--game-dir", (dir / "moved").string(), "--replace"}), int(ExitCode::Ok));
    EXPECT_EQ(cli({"--list-installations"}), int(ExitCode::Ok));
}

// Needs the user's own archive or folder of the game.
TEST(InstallerRealMedia, IsRecognised) {
    const char* at = std::getenv("XMN_MEDIA");
    if (!at) GTEST_SKIP() << "XMN_MEDIA is not set";
    const MediaInfo info = inspect(at);
    EXPECT_EQ(info.code, Error::None) << info.error;
    EXPECT_EQ(info.program, Program::Modified);
    EXPECT_TRUE(info.missing.empty());
}
