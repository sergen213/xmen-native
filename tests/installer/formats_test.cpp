// Readers for names, programs, CUE sheets, sectors, ISO 9660 and InstallShield cabinets.
#include <gtest/gtest.h>
#include <random>
#include "fixtures.h"

using namespace fixture;
using namespace xmn::installer::detail;

namespace {
class Memory final : public ByteSource {
public:
    explicit Memory(std::string d) : data(std::move(d)) {}
    uint64_t size() const override { return data.size(); }
    void read(uint64_t at, void* to, size_t n) const override {
        if (at > data.size() || n > data.size() - at) throw Failure(Error::InvalidData, "end");
        std::copy_n(data.data() + at, n, static_cast<char*>(to));
    }
    std::string data;
};
Source memory(std::string s) { return std::make_shared<Memory>(std::move(s)); }
std::string text(const ByteSource& s) { const auto v = read_all(s, 1u << 30); return {v.begin(), v.end()}; }
Error error_of(const std::function<void()>& f) {
    try { f(); } catch (const Failure& e) { return e.code; }
    return Error::None;
}
std::string unpack(const Cabinet& cabinet, const SetupFiles& s, const CabinetFile& f, int volumes = 2) {
    std::string out;
    cabinet.extract(f, [&](int n) { return n == 1 ? memory(s.cab1) : n == 2 && volumes == 2 ? memory(s.cab2) : nullptr; }, [&](std::span<const uint8_t> d) { out.append(d.begin(), d.end()); }, {});
    return out;
}
} // namespace

TEST(InstallerNames, OnlyPlainRelativePathsAreSafe) {
    for (const char* good : {"a", "level/level1.dat", "Żółć/ěšč/ığş/Straße/Игра.dat", "a b/c..d", "..a"}) EXPECT_TRUE(is_safe_relative(good)) << good;
    for (const char* bad : {"", "/a", "../a", "a/../b", "a/..", "C:/a", "a\\b", "a//b", "a/", "./a", "a\nb", "a:b", "\xff\xfe"}) EXPECT_FALSE(is_safe_relative(bad)) << bad;
    EXPECT_FALSE(is_safe_relative(std::string(256, 'x')));
}

TEST(InstallerProgram, JudgedByItsHeaders) {
    const auto judge = [](const std::string& s) { return judge_program(sha256_text(s), bytes(s)); };
    std::string program = laid_out_program();
    EXPECT_EQ(judge(program), Program::Unverified);
    for (size_t n = 0; n < program.size(); n += 37) EXPECT_EQ(judge(program.substr(0, n)) == Program::Unverified, n >= 0x98 + 0xe0 + 8 * 40) << n;
    program[0x86] = 9; // copy protection adds a section
    EXPECT_EQ(judge(program), Program::Foreign);
    EXPECT_EQ(judge("not a program"), Program::Foreign);
}

TEST(InstallerCatalogue, IsSortedForItsBinarySearch) {
    const auto files = catalogue().files;
    ASSERT_GT(files.size(), 5000u);
    EXPECT_TRUE(std::ranges::is_sorted(files, std::less{}, [](const KnownFile& f) { return ascii_lower(f.path); }));
    ASSERT_TRUE(known_file("XMEN.EXE"));
    EXPECT_EQ(known_file("XMEN.EXE")->path, kExeName);
    EXPECT_FALSE(known_file("assets"));
    for (const auto& f : files) EXPECT_TRUE(belongs_to_game(f.path)) << f.path;
}

TEST(InstallerCue, OneFilePerTrack) {
    const CueSheet cue = parse_cue("\xEF\xBB\xBF" "FILE \"a (Track 1).bin\" BINARY\r\n  TRACK 01 MODE1/2352\r\n    INDEX 01 00:00:00\r\nFILE \"a (Track 2).bin\" BINARY\r\n  TRACK 02 AUDIO\r\n    INDEX 00 00:00:00\r\n    INDEX 01 00:02:00\r\n");
    ASSERT_EQ(cue.tracks.size(), 2u);
    EXPECT_EQ(cue.files[1].name, "a (Track 2).bin");
    const Extent e = track_extent(cue, 1, 200 * 2352 + 7);
    EXPECT_EQ(e.at, 150 * 2352) << "the pregap is not part of the track";
    EXPECT_EQ(e.count, 50 * 2352) << "whole frames only";
}

TEST(InstallerCue, OneFileWithMixedSectorSizes) {
    const CueSheet cue = parse_cue("FILE my game.bin BINARY\nTRACK 1 MODE1/2048\nINDEX 1 0:0:0\nTRACK 2 AUDIO\nINDEX 0 0:4:0\nINDEX 1 0:6:0\nTRACK 3 AUDIO\nINDEX 1 0:8:0\n");
    EXPECT_EQ(cue.files[0].name, "my game.bin");
    const uint64_t size = 300 * 2048 + 400 * 2352;
    EXPECT_EQ(track_extent(cue, 0, size).count, 300u * 2048);
    EXPECT_EQ(track_extent(cue, 1, size).at, 300 * 2048 + 150 * 2352);
    EXPECT_EQ(track_extent(cue, 1, size).count, 150 * 2352);
    EXPECT_EQ(track_extent(cue, 2, size).count, 100 * 2352);
}

TEST(InstallerCue, DamagedSheetsAreRefused) {
    for (const char* bad : {"", "hello", "TRACK 01 AUDIO\nINDEX 01 00:00:00", "FILE a BINARY\nTRACK 01 AUDIO", "FILE a BINARY\nTRACK 01 AUDIO\nINDEX 01 0:99:0", "FILE a BINARY\nTRACK 02 AUDIO\nINDEX 01 0:0:0\nTRACK 01 AUDIO\nINDEX 01 0:1:0"})
        EXPECT_EQ(error_of([&] { parse_cue(bad); }), Error::InvalidData) << bad;
    const CueSheet late = parse_cue("FILE a BINARY\nTRACK 01 AUDIO\nINDEX 01 10:00:00");
    EXPECT_EQ(error_of([&] { track_extent(late, 0, 1000); }), Error::InvalidData);
}

TEST(InstallerIso, EverySectorFormatIsFoundByContent) {
    const Files files{{"movies/long film name.sfd", noise(5000, 1)}, {"a.txt", "text"}};
    const std::string iso = make_iso(files);
    EXPECT_EQ(detect_sectors(*memory(iso)), (SectorLayout{2048, 0}));
    const auto raw = memory(raw_sectors(iso));
    EXPECT_EQ(detect_sectors(*raw), (SectorLayout{2352, 16}));
    EXPECT_FALSE(detect_sectors(*memory(noise(200'000, 5))));
    const auto tree = open_iso(user_data(raw, *detect_sectors(*raw)));
    ASSERT_EQ(tree->files.size(), 2u);
    const auto* film = tree->find("MOVIES/Long Film Name.SFD");
    ASSERT_TRUE(film);
    EXPECT_EQ(film->path, "movies/long film name.sfd") << "the Joliet name, not the cut one";
    EXPECT_EQ(text(*tree->open(*film)), files.at("movies/long film name.sfd"));
}

TEST(InstallerIso, WithoutJoliet) {
    const auto tree = open_iso(memory(make_iso({{"DATA1.HDR", "x"}, {"MOVIES/INTRO.SFD", "film"}}, false)));
    ASSERT_TRUE(tree->find("movies/intro.sfd"));
}

TEST(InstallerIso, FilesBehindTheEndAreAnError) {
    std::string iso = make_iso({{"a.txt", "text"}, {"z.bin", noise(100'000, 1)}});
    iso.resize(iso.size() - 60'000);
    const auto tree = open_iso(memory(iso));
    EXPECT_EQ(error_of([&] { tree->open(*tree->find("z.bin")); }), Error::InvalidData);
    EXPECT_NO_THROW(tree->open(*tree->find("a.txt")));
}

TEST(InstallerCabinet, EveryWayOfPacking) {
    const Files files = game();
    const SetupFiles s = make_setup(files);
    const Cabinet cabinet(bytes(s.header));
    Files got;
    for (const auto& f : cabinet.files()) got[f.path] = f.outside.empty() ? unpack(cabinet, s, f) : s.loose.at(f.outside);
    EXPECT_EQ(got, files) << "a full installation, without setup's own files and those for the Windows folder";
}

TEST(InstallerCabinet, DamageIsNoticed) {
    SetupFiles s = make_setup(game());
    const Cabinet cabinet(bytes(s.header));
    const auto split = std::ranges::find(cabinet.files(), std::string("assets/levels/Alk/split.GEO"), &CabinetFile::path);
    EXPECT_EQ(error_of([&] { unpack(cabinet, s, *split, 1); }), Error::MissingDisc);
    s.cab2[s.cab2.size() / 2] ^= 1;
    int bad = 0;
    for (const auto& f : cabinet.files()) if (f.outside.empty()) bad += error_of([&] { unpack(cabinet, s, f); }) == Error::InvalidData;
    EXPECT_EQ(bad, 1);
}

// Media are untrusted: whatever the bytes are, the readers end with a result or a Failure, inside their bounds.
TEST(InstallerUntrusted, RandomDamageNeverEscapes) {
    const SetupFiles s = make_setup(game());
    const std::string iso = make_iso({{"data1.hdr", s.header}, {"movies/intro.sfd", "x"}, {"docs/a.htm", "y"}});
    std::mt19937 random(12345);
    const auto damage = [&](std::string d, size_t from, size_t to) {
        for (int k = 1 + int(random() % 4); k > 0; --k) d[from + random() % (to - from)] = random() % 3 ? char(random()) : char(0xff);
        return d;
    };
    int survived = 0;
    for (int i = 0; i < 4000; ++i) {
        const std::string header = damage(s.header, 0x200, s.header.size());
        try {
            const Cabinet c{bytes(header)};
            for (const auto& f : c.files()) {
                ASSERT_TRUE(is_safe_relative(f.path));
                if (f.outside.empty() && i % 8 == 0) unpack(c, s, f);
            }
            ++survived;
        } catch (const Failure&) {}
        try {
            const auto tree = open_iso(memory(damage(iso, 16 * 2048, 27 * 2048)));
            for (const auto& f : tree->files) { ASSERT_TRUE(is_safe_relative(f.path)); text(*tree->open(f)); }
        } catch (const Failure&) {}
    }
    EXPECT_GT(survived, 0);
}
