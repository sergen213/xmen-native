// launcher_capture <output directory> [language] [light|dark]
// Renders every page and wizard state offscreen with made-up data. QT_SCALE_FACTOR=2 renders at 200 %;
// XMN_CAPTURE_SIZE=1280x800 sets the logical window size.
#include <QApplication>
#include <QListWidget>
#include <QScrollBar>
#include <QTest>
#include <cstdio>
#include "fixture.h"
#include "launcher/import_wizard.h"
#include "launcher/main_window.h"
#include "installer/mods.h"
#include "installer/saves.h"

using namespace xmn;
using namespace xmn::launcher;
using namespace xmn::launcher::test;

int main(int argc, char** argv) {
    qputenv("QT_QPA_PLATFORM", "offscreen");
    qputenv("SDL_AUDIODRIVER", "dummy");
    QApplication app(argc, argv);
    QApplication::setQuitOnLastWindowClosed(false);
    if (argc < 2) { std::fprintf(stderr, "usage: %s <output directory> [language] [light|dark]\n", argv[0]); return 2; }
    const QString out = QString::fromLocal8Bit(argv[1]);
    const auto parts = qEnvironmentVariable("XMN_CAPTURE_SIZE", "1280x800").split('x');
    const QSize size(parts.value(0).toInt(), parts.value(1).toInt());

    const auto settings = [&](World& world) {
        Settings s;
        s.launcher_language = argc > 2 ? argv[2] : "en";
        s.launcher_theme = argc > 3 ? argv[3] : "light";
        s.save(world.paths.config_file());
        world.installer.info = FakeInstaller::good_disc();
        world.installer.info.required_bytes = 3'258'000'000;
        script(world.binary, R"(cat > "$3" <<'J'
{"version":"0.1.0","renderer":{"backend":"vulkan","initialized":true},"tests":[
{"name":"installation_files","status":"PASS","duration_ms":12},{"name":"renderer_start","status":"PASS","duration_ms":148},
{"name":"audio_output","status":"FAIL","reason":"No playback device","duration_ms":31},{"name":"controller","status":"NOT TESTED","reason":"No controller connected"},
{"name":"video_playback","status":"BLOCKED","reason":"Film files are missing"},{"name":"campaign_progression","status":"PARTIAL","reason":"First mission only"}]}
J
exit 1)");
    };
    int failures = 0;
    const auto shot = [&](MainWindow& window, const QString& name) {
        QTest::qWait(30);
        failures += !window.grab().save(out + "/" + name + ".png");
    };
    const auto bottom = [](QWidget* page) { if (auto* area = qobject_cast<QScrollArea*>(page)) area->verticalScrollBar()->setValue(area->verticalScrollBar()->maximum()); };
    const auto idle = [](MainWindow& window) { return QTest::qWaitFor([&] { return !window.context().busy(); }, 5000); };

    {
        World world;
        settings(world);
        const auto dir = world.install();
        world.installer.known[0].media = "/home/ada/X-Men.zip";
        world.installer.lacks[dir] = {FakeInstaller::films()};
        world.install("xmen-2");
        world.installer.known[1].version.label = "X-Men: The Official Game, unverified program (0123456789ab)";
        const auto save = [](const std::string& name) { std::string d(2092, '\0'); return d.replace(12, name.size(), name).replace(12 + 520, 3, "TOM"); };
        put(world.paths.saves() / "Save/Data.Dat", save("ADA"));
        saves::make_backup(world.paths, world.paths.saves());
        put(world.paths.saves() / "Save/Data.Dat", save("ADA 2"));
        saves::make_backup(world.paths, world.paths.saves());
        const auto mod = [&](const std::string& id, const std::string& more, const char* file) {
            put(world.paths.data / "mods" / id / "mod.json", "{\"id\": \"" + id + "\", " + more + "}");
            put(world.paths.data / "mods" / id / "files" / file, "x");
        };
        mod("ice", R"("name": "Clear ice", "version": "1.2", "author": "Ada", "description": "Own ice textures.", "requires": ["base"])", "assets/ice.xml");
        mod("base", R"("name": "Texture base", "version": "2.0")", "assets/ice.xml");
        mod("hud", R"("name": "Large displays", "version": "0.9", "requires": ["font-pack"])", "assets/hud.xml");
        mods::State state;
        state.profiles["default"] = {{"ice", true}, {"base", true}, {"hud", true}};
        state.profiles["Tournament"] = {};
        mods::save_state(world.paths, state);
        MainWindow window(world.services());
        window.resize(size);
        window.show();
        const char* names[] = {"play", "graphics", "display", "controls", "audio", "saves", "mods", "installation", "diagnostics"};
        for (int i = 0; i < PageCount; ++i) {
            window.open_page(PageId(i));
            if (i == ModsPage) window.centralWidget()->findChild<QListWidget*>("mods")->setCurrentRow(0);
            shot(window, QString("%1-%2").arg(i + 1, 2, 10, QChar('0')).arg(names[i]));
            auto* area = window.centralWidget()->findChildren<QStackedWidget*>().first()->currentWidget();
            auto* bar = qobject_cast<QScrollArea*>(area)->verticalScrollBar();
            for (int part = 2; bar->value() < bar->maximum(); ++part) {
                bar->setValue(bar->value() + area->height() - 60);
                shot(window, QString("%1-%2-%3").arg(i + 1, 2, 10, QChar('0')).arg(names[i]).arg(part));
            }
        }
        QTest::mouseClick(window.centralWidget()->findChild<QPushButton*>("self_test"), Qt::LeftButton);
        idle(window);
        qobject_cast<QScrollArea*>(window.centralWidget()->findChildren<QStackedWidget*>().first()->currentWidget())->verticalScrollBar()->setValue(0);
        shot(window, "10-diagnostics-results");
        window.open_page(InstallationPage);
        QTest::mouseClick(window.centralWidget()->findChild<QPushButton*>("verify"), Qt::LeftButton);
        idle(window);
        shot(window, "11-installation-verified");
    }
    {
        World world;
        settings(world);
        MainWindow window(world.services());
        window.resize(size);
        window.show();
        const auto press = [&](const char* name) { QTest::mouseClick(window.centralWidget()->findChild<QAbstractButton*>(name), Qt::LeftButton); };
        shot(window, "20-wizard-choose");
        bottom(window.centralWidget()->findChildren<QStackedWidget*>().first()->currentWidget());
        shot(window, "20-wizard-choose-end");
        window.wizard()->open_media("/home/ada/X-Men CD1.cue");
        idle(window);
        shot(window, "21-wizard-check");
        world.installer.hold = true;
        press("import");
        QTest::qWait(150);
        shot(window, "22-wizard-progress");
        world.installer.import_error = installer::Error::InvalidData;
        world.installer.hold = false;
        idle(window);
        shot(window, "23-wizard-error");
        world.installer.import_error = installer::Error::None;
        press("retry");
        idle(window);
        press("import");
        idle(window);
        shot(window, "24-wizard-done");

        window.open_wizard();
        world.installer.external = {FakeInstaller::at("/tmp/xmn-capture-prefix/X-Men", false)};
        press("search");
        idle(window);
        bottom(window.centralWidget()->findChildren<QStackedWidget*>().first()->currentWidget());
        shot(window, "25-wizard-search");
        fs::remove_all("/tmp/xmn-capture-prefix");

        auto unusual = FakeInstaller::good_disc();
        unusual.code = installer::Error::NotTheGame;
        unusual.error = "The disc has another name and none of the game's files.";
        world.installer.info = unusual;
        window.open_wizard();
        window.wizard()->open_media("/home/ada/other.iso");
        idle(window);
        shot(window, "26-wizard-wrong-file");

        world.installer.info = FakeInstaller::good_disc();
        world.installer.info.kind = installer::MediaKind::DiscImage;
        world.installer.info.discs = {"/home/ada/X-Men CD1.iso", "/home/ada/X-Men CD2.iso"};
        world.installer.wants_disc = true;
        window.wizard()->open_media("/home/ada/X-Men CD1.iso");
        idle(window);
        shot(window, "27-wizard-discs");
        press("import");
        QTest::qWait(150);
        shot(window, "28-wizard-asks-for-disc");
        press("disc_ready");
        idle(window);
        world.installer.wants_disc = false;

        unusual = FakeInstaller::good_disc();
        unusual.kind = installer::MediaKind::Archive;
        unusual.inside = installer::MediaKind::GameFolder;
        unusual.program = installer::Program::Unknown;
        unusual.missing = {FakeInstaller::program(), FakeInstaller::films()};
        world.installer.info = unusual;
        window.open_wizard();
        window.wizard()->open_media("/home/ada/X-Men.zip");
        idle(window);
        shot(window, "29-wizard-incomplete");
        world.installer.import_lacks = unusual.missing;
        press("import");
        idle(window);
        shot(window, "30-wizard-not-startable");
        window.open_page(PlayPage);
        shot(window, "31-play-no-program");
        world.installer.import_lacks = {};
        world.installer.info = FakeInstaller::good_disc();
        world.installer.import_error = installer::Error::AlreadyImported;
        world.installer.info.required_bytes = uint64_t(1) << 60;
        window.open_wizard();
        window.wizard()->open_media("/home/ada/X-Men.iso");
        idle(window);
        shot(window, "32-wizard-no-space");
        world.installer.info.required_bytes = 1'000'000;
        window.wizard()->open_media("/home/ada/X-Men.iso");
        idle(window);
        press("import");
        idle(window);
        shot(window, "33-wizard-already-imported");
    }
    {
        World world;
        settings(world);
        world.installer.damaged = {world.install()};
        Settings s = Settings::load(world.paths.config_file());
        s.game_dir = world.installer.known[0].game_dir;
        s.save(world.paths.config_file());
        MainWindow window(world.services());
        window.resize(size);
        window.show();
        shot(window, "40-installation-damaged");
        window.open_page(PlayPage);
        shot(window, "41-play-damaged");
    }
    { // before any game data exists
        World world;
        settings(world);
        MainWindow window(world.services());
        window.resize(size);
        window.show();
        for (const auto& [page, name] : {std::pair{PlayPage, "50-empty-play"}, {InstallationPage, "51-empty-installation"}, {SavesPage, "52-empty-saves"}, {ModsPage, "53-empty-mods"}}) {
            window.open_page(page);
            shot(window, name);
        }
    }
    return failures ? 1 : 0;
}
