#include "samples.h"

#include "core/paths.h"
#include "editor/app.h"
#include "editor/math.h"
#include "editor/picture.h"
#include "editor/project.h"
#include "installer/mods.h"

#include <gtest/gtest.h>

namespace xmn::editor {
namespace {
using namespace formats;

struct ProjectTest : testing::Test {
    samples::Folder folder;
    std::shared_ptr<const Library> library;
    std::unique_ptr<Project> project;

    void SetUp() override {
        samples::make_game(folder.path / "game");
        auto opened = Library::open(folder.path / "game");
        ASSERT_TRUE(opened) << opened.error();
        library = *opened;
        auto made = Project::create(folder.path / "mod", {}, library.get());
        ASSERT_TRUE(made) << made.error();
        project = std::move(*made);
    }
    static Edit speed(std::string value) {
        Edit e;
        e.file = "assets/Tuning.xml", e.element = "TuningMenu > Menu[Name=General] > Variable[Name=Speed]", e.name = "Value", e.value = std::move(value), e.before = "1", e.label = "Speed";
        return e;
    }
    Edit texture() {
        EXPECT_EQ(save_png(samples::picture(30, 60), folder.path / "Mine.png"), "");
        const auto file = project->import_file(folder.path / "Mine.png");
        EXPECT_TRUE(file);
        Edit e;
        e.kind = EditKind::Texture;
        e.file = "assets/levels/Test/One/ONE.TXR", e.target.id = name_hash("Crate_side_0"), e.value = *file, e.label = "Crate_side_0";
        return e;
    }
};

TEST_F(ProjectTest, LibraryFindsTheLevelAndIgnoresCase) {
    ASSERT_EQ(library->levels().size(), 1u);
    EXPECT_EQ(library->levels()[0].name, "Test.One");
    EXPECT_NE(library->find("ASSETS\\levels\\test\\ONE\\one.geo"), nullptr);
    EXPECT_EQ(library->find("assets/none"), nullptr);
}

TEST_F(ProjectTest, UndoRedoAndGestures) {
    project->put("a", speed("1.5"));
    const int drag = Project::new_gesture();
    for (const char* v : {"1.6", "1.7", "1.8"}) project->put("drag", speed(v), drag);
    ASSERT_EQ(project->state().edits.size(), 1u);
    EXPECT_EQ(project->state().edits[0].value, "1.8");
    ASSERT_TRUE(project->undo());
    EXPECT_EQ(project->state().edits[0].value, "1.5"); // the whole drag is one step
    ASSERT_TRUE(project->undo());
    EXPECT_TRUE(project->state().edits.empty());
    EXPECT_FALSE(project->undo());
    ASSERT_TRUE(project->redo());
    ASSERT_TRUE(project->redo());
    EXPECT_EQ(project->state().edits[0].value, "1.8");
    EXPECT_FALSE(project->redo());
    project->undo();
    project->put("other", speed("0.5"));
    EXPECT_FALSE(project->can_redo());
}

TEST_F(ProjectTest, SavedProjectIsReadBackExactly) {
    project->put("a", speed("1.5"));
    Edit e;
    e.kind = EditKind::Light, e.file = "assets/levels/Test/One/ONE.DAT", e.target = {77, 1};
    e.position = Vec3{0.1f, -2.5f, 1e-7f}, e.color = 0x80112233u, e.strength = 0.3f, e.range = 7.5f, e.outer_angle = 45.f;
    project->put("b", e);
    e = {};
    e.kind = EditKind::InstanceCopy, e.file = "assets/levels/Test/One/ONE.INS", e.target = {name_hash("Crate"), 0}, e.name = "Crate_c1", e.rotation = normalized({0.1f, 0.2f, 0.3f, 0.9f});
    project->put("c", e);
    ASSERT_EQ(project->save(), "");
    EXPECT_FALSE(project->modified());
    const auto again = Project::open(folder.path / "mod");
    ASSERT_TRUE(again) << again.error();
    EXPECT_TRUE((*again)->state() == project->state());
    EXPECT_FALSE((*again)->recovered());
}

TEST_F(ProjectTest, UnsavedChangesAreRecovered) {
    project->put("a", speed("1.5"));
    ASSERT_EQ(project->autosave(), "");
    auto again = Project::open(folder.path / "mod");
    ASSERT_TRUE(again);
    EXPECT_TRUE((*again)->recovered());
    EXPECT_TRUE((*again)->modified());
    EXPECT_EQ((*again)->state().edits.size(), 1u);
    (*again)->discard_recovery();
    EXPECT_TRUE((*again)->state().edits.empty());
    again = Project::open(folder.path / "mod");
    EXPECT_FALSE((*again)->recovered());
}

TEST_F(ProjectTest, DamagedOrForeignProjectsAreRefused) {
    for (const char* text : {"", "[]", "{\"format\": 2}", "{\"format\": 1, \"edits\": [{\"kind\": \"nothing\"}]}", "{\"format\": 1, \"edits\": [{\"kind\": \"light\", \"file\": \"a\", \"position\": [1, 2]}]}"}) {
        samples::write(folder.path / "bad/project.json", text);
        EXPECT_FALSE(Project::open(folder.path / "bad")) << text;
    }
    EXPECT_FALSE(Project::create(folder.path / "game/mods", {}, library.get())); // never in the installation
    EXPECT_FALSE(Project::create(folder.path / "mod", {}, library.get()));       // never over another one
}

TEST_F(ProjectTest, OverlayChangesOnlyWhatIsAsked) {
    project->put("a", speed("1.75"));
    Overlay overlay(*library, project->folder());
    overlay.set(project->state().edits);
    const auto xbf = overlay.load("assets/Tuning.xbf");
    ASSERT_TRUE(xbf) << xbf.error();
    const auto nodes = read_xbf(xbf->bytes);
    ASSERT_TRUE(nodes);
    EXPECT_EQ((*nodes)[2].attributes[3].value, "1.75");
    EXPECT_EQ((*nodes)[5].attributes[1].value, "3"); // the second menu of the same name
    const auto xml = overlay.load("assets/Tuning.xml");
    const auto text = read_xml({reinterpret_cast<const char*>(xml->bytes.data()), xml->bytes.size()});
    ASSERT_TRUE(text) << text.error();
    EXPECT_EQ(compare_xml(*nodes, *text), "");
    EXPECT_FALSE(overlay.changes("assets/levels/Test/One/ONE.DAT"));
    overlay.set({});
    EXPECT_EQ((*read_xbf(overlay.load("assets/Tuning.xbf")->bytes))[2].attributes[3].value, "1");
}

TEST_F(ProjectTest, MovedObjectGetsNewBounds) {
    Edit e;
    e.kind = EditKind::Instance, e.file = "assets/levels/Test/One/ONE.INS", e.target = {name_hash("Crate"), 0};
    e.position = Vec3{10, 20, 30}, e.rotation = turn({0, 1, 0}, 3.14159265f / 4);
    project->put("move", e);
    Overlay overlay(*library, project->folder());
    overlay.set(project->state().edits);
    const auto list = read_instance_file(overlay.load(e.file)->bytes);
    ASSERT_TRUE(list) << list.error();
    EXPECT_NEAR(list->instances[0].bounds.max.x, 10 + std::sqrt(2.f), 1e-4f);
    EXPECT_NEAR(list->instances[0].bounds.min.y, 19, 1e-4f);
}

TEST_F(ProjectTest, NewModelGoesIntoAllThreeFiles) {
    samples::write(folder.path / "tri.obj", "v 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 3\n");
    const auto file = project->import_file(folder.path / "tri.obj");
    ASSERT_TRUE(file) << file.error();
    Edit e;
    e.kind = EditKind::Model, e.file = "assets/levels/Test/One/ONE.ZIT", e.name = "Mine", e.value = *file, e.collision = "box", e.position = Vec3{1, 2, 3};
    project->put("model", e);
    Overlay overlay(*library, project->folder());
    overlay.set(project->state().edits);
    EXPECT_EQ(overlay.changed_files().size(), 3u);
    const auto geometry = read_geometry_file(overlay.load("assets/levels/Test/One/ONE.GEO")->bytes);
    const auto textures = read_texture_file(overlay.load("assets/levels/Test/One/ONE.TXR")->bytes);
    const auto instances = read_instance_file(overlay.load("assets/levels/Test/One/ONE.INS")->bytes);
    ASSERT_TRUE(geometry && textures && instances);
    ASSERT_EQ(geometry->geometry.size(), 2u);
    EXPECT_EQ(geometry->geometry[1].levels[0].material_slots.at(0), 1); // behind the material of the scene
    EXPECT_EQ(textures->materials.size(), 2u);
    EXPECT_EQ(instances->instances[1].geometry, geometry->geometry[1].id);
    EXPECT_TRUE(validate(*library, *project).empty());
}

TEST_F(ProjectTest, ChecksFindMistakes) {
    const auto has = [&](bool error, std::string_view text) {
        for (const auto& p : validate(*library, *project))
            if (p.error == error && p.text.find(text) != std::string::npos) return true;
        return false;
    };
    project->put("a", speed("5"));
    EXPECT_TRUE(has(false, "outside of 0 to 2"));
    project->put("a", speed("fast"));
    EXPECT_TRUE(has(true, "was the number 1"));
    Edit e = speed("1");
    e.element = "TuningMenu > Nothing";
    project->put("b", e);
    EXPECT_TRUE(has(true, "there is no element"));
    project->change("id", [](ProjectState& s) { s.id = "My Mod"; });
    EXPECT_TRUE(has(true, "The id of the mod"));
    e = texture();
    project->put("c", e);
    EXPECT_TRUE(has(false, "becomes 32x64"));
    e.value = "../secret.png";
    project->put("c", e);
    EXPECT_TRUE(has(true, "not in the project"));
}

TEST_F(ProjectTest, LauncherInstallsTheExport) {
    project->put("a", speed("1.75"));
    project->put("b", texture());
    ASSERT_FALSE(std::ranges::any_of(validate(*library, *project), &Problem::error));
    for (const char* target : {"out.zip", "out"}) {
        const auto files = export_mod(*library, *project, folder.path / target);
        ASSERT_TRUE(files) << files.error();
        EXPECT_EQ(files->size(), 4u);
        const Paths paths = Paths::below(folder.path / "home");
        const auto result = mods::install(paths, folder.path / target);
        ASSERT_TRUE(result) << result.message;
        const auto mods = mods::list(paths);
        ASSERT_EQ(mods.size(), 1u);
        EXPECT_EQ(mods[0].id, "my-mod");
        EXPECT_EQ(mods[0].problem, "");
        EXPECT_EQ(mods[0].files.size(), 3u);
        EXPECT_FALSE(std::ranges::any_of(validate_mod(mods[0].folder, library.get()), &Problem::error));
        const auto textures = tools::MappedFile::open(mods[0].folder / "files/assets/levels/Test/One/ONE.TXR");
        ASSERT_TRUE(textures);
        EXPECT_EQ(read_texture_file(textures->bytes())->textures[0].height, 64u);
    }
    EXPECT_TRUE(export_mod(*library, *project, folder.path / "out")); // an older export of the same mod is replaced
    samples::write(folder.path / "full/other.txt", "x");
    EXPECT_FALSE(export_mod(*library, *project, folder.path / "full"));
    EXPECT_FALSE(export_mod(*library, *project, folder.path / "game/out"));
}

TEST_F(ProjectTest, DamagedModsAreReported) {
    samples::write(folder.path / "bad/mod.json", "{\"id\": \"bad\"}");
    samples::write(folder.path / "bad/files/assets/a.txr", "FORM\x20\0\0\0TXRC");
    samples::write(folder.path / "bad/files/run.exe", "MZ");
    const auto problems = validate_mod(folder.path / "bad", library.get());
    EXPECT_EQ(std::ranges::count_if(problems, &Problem::error), 2);
}

TEST(Selectors, EqualElementsAreNumbered) {
    const auto nodes = read_xml("<a><b/><b/><c id=\"1\"><b/></c><c id=\"1\"/></a>");
    ASSERT_TRUE(nodes);
    EXPECT_EQ(selectors(*nodes), (std::vector<std::string>{"a", "a > b", "a > b#2", "a > c[id=1]", "a > c[id=1] > b", "a > c[id=1]#2"}));
    const auto again = read_xml(to_text(*nodes));
    ASSERT_TRUE(again) << again.error();
    EXPECT_EQ(selectors(*again), selectors(*nodes));
}

TEST(Camera, PicturePlacesAndRaysAgree) {
    Camera c;
    c.position = {1, 2, 3}, c.yaw = 0.7f, c.pitch = -0.4f;
    const Vec3 p = c.position + c.forward() * 5 + c.right() * 1.5f + c.up() * 0.5f;
    float x = 0, y = 0, depth = 0;
    ASSERT_TRUE(c.project(p, 1.5f, x, y, depth));
    EXPECT_GT(x, 0.5f);
    EXPECT_LT(y, 0.5f); // up is up in the picture
    EXPECT_LT(c.up().y, 0);
    const Ray ray = c.ray(x, y, 1.5f);
    EXPECT_LT(length(cross(p - ray.origin, ray.direction)), 1e-4f);
    const auto m = c.view_projection(1.5f).m;
    const float w = m[3] * p.x + m[7] * p.y + m[11] * p.z + m[15];
    EXPECT_NEAR((m[0] * p.x + m[4] * p.y + m[8] * p.z + m[12]) / w * 0.5f + 0.5f, x, 1e-4f);
    EXPECT_NEAR(0.5f - (m[1] * p.x + m[5] * p.y + m[9] * p.z + m[13]) / w * 0.5f, y, 1e-4f);
}

TEST(Math, ShownAnglesDescribeTheSameTurn) {
    for (int x = -180; x <= 180; x += 30)
        for (int y = -180; y <= 180; y += 30)
            for (int z = -180; z <= 180; z += 30) {
                const Quat q = from_degrees({float(x), float(y), float(z)}), again = from_degrees(to_degrees(q));
                EXPECT_NEAR(std::abs(q.x * again.x + q.y * again.y + q.z * again.z + q.w * again.w), 1, 1e-4f) << x << ' ' << y << ' ' << z;
            }
    const Vec3 shown = to_degrees(from_degrees({0, 150, 0})); // not 180 30 180
    EXPECT_NEAR(shown.x, 0, 0.01f);
    EXPECT_NEAR(shown.y, 150, 0.01f);
    EXPECT_NEAR(shown.z, 0, 0.01f);
}
} // namespace
} // namespace xmn::editor
