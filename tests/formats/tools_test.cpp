#include "common/export.h"
#include "formats/xbf.h"
#include "samples.h"

#include <fstream>
#include <gtest/gtest.h>

using namespace xmn;
using namespace xmn::test;
using namespace xmn::tools;

namespace {
class Tools : public testing::Test {
protected:
    void SetUp() override {
        std::string pattern = (fs::temp_directory_path() / "xmen-formats-XXXXXX").string();
        ASSERT_NE(mkdtemp(pattern.data()), nullptr);
        folder = pattern;
    }
    void TearDown() override { fs::remove_all(folder); }

    static std::vector<std::string> names_in(const fs::path& path) {
        std::vector<std::string> names;
        for (const auto& entry : fs::directory_iterator(path)) names.push_back(entry.path().filename().string());
        std::ranges::sort(names);
        return names;
    }

    fs::path folder;
};
} // namespace

TEST(Identify, finds_each_kind) {
    for (const auto& sample : samples()) EXPECT_EQ(kind_name(identify(sample.data, sample.name)), kind_name(sample.kind)) << sample.name;
    // Content wins: a character with the extension of a scene, as the game's player folders have it.
    EXPECT_EQ(identify(character(), "Hero.ZIT"), Kind::Character);
}

TEST(Describe, every_sample_can_be_read) {
    const Names names;
    for (const auto& sample : samples()) {
        const auto result = describe(sample.kind, sample.data, names, true);
        EXPECT_TRUE(result) << sample.name << ": " << result.error();
    }
}

TEST_F(Tools, names_from_files_cannot_leave_the_folder) {
    Exporter out(folder / "out");
    EXPECT_EQ(out.write_text("../../evil/name", ".txt", "1"), "");
    EXPECT_EQ(out.write_text("..", "", "2"), "");
    EXPECT_EQ(out.write_text("Same", ".txt", "3"), "");
    EXPECT_EQ(out.write_text("same", ".txt", "4"), "");
    EXPECT_EQ(names_in(folder), std::vector<std::string>{"out"});
    EXPECT_EQ(names_in(folder / "out"), (std::vector<std::string>{"Same.txt", "_..", "_.._.._evil_name.txt", "same~2.txt"}));
}

TEST_F(Tools, export_into_the_input_folder_is_refused) {
    const Program program{"test", "", "", "files", {}};
    const auto parse = [&](const fs::path& target) {
        std::string arguments[] = {"test", (folder / "game").string(), "--export", target.string()};
        char* argv[] = {arguments[0].data(), arguments[1].data(), arguments[2].data(), arguments[3].data()};
        return parse_arguments(program, 4, argv).has_value();
    };
    fs::create_directories(folder / "game");
    EXPECT_FALSE(parse(folder / "game" / "sub"));
    EXPECT_FALSE(parse(folder / "x" / ".." / "game"));
    EXPECT_TRUE(parse(folder / "games")); // only the start of the name is the same
}

TEST_F(Tools, sounds_become_wav_files) {
    const Data bank = sound_bank();
    Exporter out(folder);
    EXPECT_EQ(export_resource(Kind::Sound, bank, Names(), "bank", out), "");
    EXPECT_EQ(names_in(folder), (std::vector<std::string>{"tick.wav", "tock.wav"}));
    EXPECT_EQ(fs::file_size(folder / "tock.wav"), 44u + 4 * 2 * 2); // four frames of two channels
    std::ifstream file(folder / "tock.wav", std::ios::binary);
    std::string header(44, 0);
    file.read(header.data(), 44);
    EXPECT_EQ(header.substr(0, 4) + header.substr(8, 8) + header.substr(36, 4), "RIFFWAVEfmt data");
}

TEST_F(Tools, exported_xml_can_be_read_again) {
    const Data compiled = xbf();
    Names names;
    for (const auto* name : {"Weapon", "Type", "Kind", "Sound"}) names.add(name);
    Exporter out(folder);
    EXPECT_EQ(export_resource(Kind::Xbf, compiled, names, "gun", out), "");
    std::ifstream file(folder / "gun.xml");
    const std::string text{std::istreambuf_iterator<char>(file), {}};
    const auto elements = formats::read_xml(text);
    ASSERT_TRUE(elements) << elements.error();
    EXPECT_EQ(formats::compare_xml(*formats::read_xbf(compiled), *elements), "") << text;
}

TEST(Obj, placement_turns_and_moves) {
    const auto file = formats::read_instance_file(instance_file());
    const auto geometry = formats::read_geometry_file(geometry_file());
    ASSERT_TRUE(file && geometry);
    // A quarter turn around y takes x to -z.
    const auto turned = rotate(file->instances[0].rotation, {1, 0, 0});
    EXPECT_NEAR(turned.x, 0, 1e-6);
    EXPECT_NEAR(turned.z, -1, 1e-6);
    ObjWriter obj;
    const auto material = [](std::size_t) { return std::string("m"); };
    const auto& mesh = geometry->geometry[0].levels[0];
    obj.add("one", mesh, material);
    obj.add("two", mesh, material, &file->instances[0]);
    EXPECT_NE(obj.text().find("v 0 -1 -0 "), std::string::npos) << obj.text(); // y points up in the export
    EXPECT_NE(obj.text().find("f 5/5/5 6/6/6 7/7/7"), std::string::npos) << obj.text(); // the second object goes on counting
}
