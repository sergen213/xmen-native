#include <QApplication>
#include <QDialog>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QSignalSpy>
#include <QSlider>
#include <QTableWidget>
#include <SDL3/SDL.h>
#include <QTest>
#include <gtest/gtest.h>
#include "fixture.h"
#include "launcher/diagnostics.h"
#include "launcher/import_wizard.h"
#include "launcher/keys.h"
#include "launcher/main_window.h"
#include "launcher/texts.h"
#include "installer/mods.h"
#include "installer/saves.h"

using namespace xmn;
using namespace xmn::launcher;
using namespace xmn::launcher::test;
using installer::Error;

namespace {
struct Ui : testing::Test {
    World world;
    std::unique_ptr<MainWindow> window;
    void SetUp() override {
        Settings s;
        s.launcher_language = "en";
        s.launcher_theme = "light";
        s.save(world.paths.config_file());
        world.installer.info = FakeInstaller::good_disc();
        script(world.binary, "exit 0\n");
    }
    MainWindow& open() {
        window = std::make_unique<MainWindow>(world.services());
        window->show();
        return *window;
    }
    void edit_config(auto&& f) { auto s = saved(); f(s); s.save(world.paths.config_file()); }
    Settings saved() const { return Settings::load(world.paths.config_file()); }
    template <class T = QWidget> T* find(const char* name) const {
        auto* w = window->centralWidget()->findChild<T*>(name);
        EXPECT_TRUE(w) << name;
        return w;
    }
    void click(const char* name) { QTest::mouseClick(find<QAbstractButton>(name), Qt::LeftButton); }
    bool on_step(ImportWizard::Step step) { return QTest::qWaitFor([&] { return window->wizard() && window->wizard()->step() == step && !window->context().busy(); }, 5000); }
    bool idle() { return QTest::qWaitFor([&] { return !window->context().busy(); }, 5000); }
    // Text of the message strips that can be seen.
    QString banners() const {
        QString out;
        for (auto* b : window->centralWidget()->findChildren<QFrame*>("banner"))
            if (b->isVisible()) for (auto* l : b->findChildren<QLabel*>()) out += l->accessibleName();
        return out;
    }
};
} // namespace

// ---- which screen opens ----
TEST_F(Ui, ValidInstallationOpensTheLauncherNotTheWizard) {
    const auto dir = world.install();
    edit_config([&](Settings& s) { s.game_dir = dir; });
    open();
    EXPECT_FALSE(window->wizard());
    EXPECT_EQ(window->page(), PlayPage);
    EXPECT_TRUE(find<QPushButton>("play")->isEnabled());
    EXPECT_EQ(find<QPushButton>("play")->text(), "Play");
}
TEST_F(Ui, NothingInstalledOpensTheWizard) {
    open();
    ASSERT_TRUE(window->wizard());
    EXPECT_EQ(window->wizard()->step(), ImportWizard::Source);
    click("skip"); // still usable without the game
    EXPECT_FALSE(window->wizard());
    EXPECT_EQ(find<QPushButton>("play")->text(), "Import the game");
    click("play");
    EXPECT_TRUE(window->wizard());
}
TEST_F(Ui, EarlierImportIsFoundWithoutConfiguration) {
    const auto dir = world.install();
    open();
    EXPECT_FALSE(window->wizard());
    window->context().settings.flush();
    EXPECT_EQ(saved().game_dir, dir);
}
TEST_F(Ui, MissingFolderFallsBackToAnotherImport) {
    const auto dir = world.install();
    edit_config([&](Settings& s) { s.game_dir = world.temp.path / "unplugged"; });
    open();
    EXPECT_FALSE(window->wizard());
    EXPECT_EQ(window->context().settings.get().game_dir, dir);
}
TEST_F(Ui, CopyInAPrefixIsUsedWithoutTheWizard) {
    world.installer.external = {FakeInstaller::at(world.temp.path / "prefix/X-Men", false)};
    open();
    EXPECT_FALSE(window->wizard());
    EXPECT_EQ(window->context().settings.get().game_dir, world.installer.external[0].game_dir);
}
TEST_F(Ui, DamagedInstallationOpensTheInstallationPage) {
    const auto dir = world.install();
    world.installer.damaged = {dir};
    world.install("other-copy"); // a damaged choice is reported, never swapped silently
    edit_config([&](Settings& s) { s.game_dir = dir; });
    open();
    EXPECT_FALSE(window->wizard());
    EXPECT_EQ(window->page(), InstallationPage);
    EXPECT_TRUE(banners().contains("Tuning.xml")) << banners().toStdString();
    window->play();
    EXPECT_FALSE(window->game().running());
}

TEST_F(Ui, MissingExecutableOfAnImportSuggestsRepair) {
    const auto dir = world.install();
    world.installer.no_exe = {dir};
    open(); // not configured: found as an earlier import, and still no wizard
    EXPECT_FALSE(window->wizard());
    EXPECT_EQ(window->page(), InstallationPage);
    EXPECT_TRUE(banners().contains("Xmen.exe: missing")) << banners().toStdString();
    EXPECT_TRUE(banners().contains("Repair"));
    EXPECT_TRUE(find("repair")->isEnabled());

    window->open_wizard(); // importing again leads to the same answer
    window->wizard()->use_in_place(dir);
    ASSERT_TRUE(on_step(ImportWizard::Finished));
    EXPECT_EQ(find<QLabel>("result_title")->text(), error_headline(Error::InvalidData));
}
TEST_F(Ui, ForeignProgramIsExplainedAndNotStarted) {
    const auto dir = world.install();
    world.installer.locked = {dir};
    edit_config([&](Settings& s) { s.game_dir = dir; });
    open();
    EXPECT_EQ(window->page(), InstallationPage);
    EXPECT_TRUE(banners().contains("copy protection")) << banners().toStdString();
    window->play();
    EXPECT_FALSE(window->game().running());
}
TEST_F(Ui, MissingOptionalPartsAreShownAndDoNotStopTheGame) {
    const auto dir = world.install();
    world.installer.lacks[dir] = {FakeInstaller::films()};
    open();
    EXPECT_EQ(window->page(), PlayPage);
    EXPECT_EQ(find<QPushButton>("play")->text(), "Play");
    EXPECT_TRUE(find<QLabel>("play_state")->text().contains("Films"));
    window->open_page(InstallationPage);
    EXPECT_TRUE(banners().contains("not complete")) << banners().toStdString();
    EXPECT_FALSE(banners().contains("in order"));
    click("verify");
    ASSERT_TRUE(idle());
    EXPECT_FALSE(banners().contains("in order"));
}

// ---- import wizard ----
TEST_F(Ui, ImportEndsWithPlay) {
    open();
    window->wizard()->open_media("/tmp/disc.cue");
    ASSERT_TRUE(on_step(ImportWizard::Check));
    EXPECT_TRUE(find<QPushButton>("import")->isEnabled());
    EXPECT_FALSE(find("in_place")->isVisible());
    world.installer.hold = true;
    click("import");
    ASSERT_TRUE(QTest::qWaitFor([&] { return world.installer.import_running.load(); }));
    EXPECT_EQ(window->wizard()->step(), ImportWizard::Working);
    world.installer.hold = false;
    ASSERT_TRUE(on_step(ImportWizard::Finished));
    EXPECT_EQ(world.installer.request.media, "/tmp/disc.cue");
    EXPECT_EQ(saved().game_dir, world.paths.installs() / "xmen");
    EXPECT_TRUE(find("play")->isVisible());

    script(world.binary, "echo \"$@\" > '" + (world.temp.path / "arguments").string() + "'\n");
    QSignalSpy stopped(&window->game(), &GameRunner::stopped);
    click("play");
    ASSERT_TRUE(stopped.wait(5000));
    EXPECT_EQ(slurp(world.temp.path / "arguments"), "--skip-launcher\n");
    EXPECT_FALSE(window->wizard());
}
TEST_F(Ui, CancelledImportInstallsNothing) {
    open();
    window->wizard()->open_media("/tmp/disc.cue");
    ASSERT_TRUE(on_step(ImportWizard::Check));
    world.installer.hold = true;
    click("import");
    ASSERT_TRUE(QTest::qWaitFor([&] { return world.installer.import_running.load(); }));
    click("cancel");
    ASSERT_TRUE(on_step(ImportWizard::Check));
    EXPECT_TRUE(world.installer.saw_cancel);
    EXPECT_TRUE(saved().game_dir.empty());
    EXPECT_TRUE(find("import")->isEnabled()); // can be started again
}
TEST_F(Ui, FailedImportExplainsAndOffersRetry) {
    world.installer.import_error = Error::InvalidData;
    open();
    window->wizard()->open_media("/tmp/disc.cue");
    ASSERT_TRUE(on_step(ImportWizard::Check));
    click("import");
    ASSERT_TRUE(on_step(ImportWizard::Finished));
    EXPECT_EQ(find<QLabel>("result_title")->text(), error_headline(Error::InvalidData));
    EXPECT_FALSE(find("play")->isVisible());
    EXPECT_TRUE(saved().game_dir.empty());
    world.installer.import_error = Error::None;
    click("retry");
    ASSERT_TRUE(on_step(ImportWizard::Check));
}
TEST_F(Ui, UnusableMediaCannotBeImported) {
    open();
    auto* wizard = window->wizard();
    for (const auto code : {Error::UnknownMedia, Error::NotTheGame, Error::InvalidData, Error::Io}) {
        world.installer.info.code = code;
        wizard->open_media("/tmp/other.iso");
        ASSERT_TRUE(idle());
        EXPECT_EQ(wizard->step(), ImportWizard::Source);
        EXPECT_TRUE(banners().contains(error_headline(code)));
    }

    world.installer.info = FakeInstaller::good_disc();
    world.installer.info.required_bytes = uint64_t(1) << 60;
    wizard->open_media("/tmp/disc.cue");
    ASSERT_TRUE(on_step(ImportWizard::Check));
    EXPECT_FALSE(find("import")->isEnabled());
}
TEST_F(Ui, IncompleteImportSaysSo) {
    world.installer.import_lacks = {FakeInstaller::films()};
    open();
    window->wizard()->open_media("/tmp/disc.iso");
    ASSERT_TRUE(on_step(ImportWizard::Check));
    click("import");
    ASSERT_TRUE(on_step(ImportWizard::Finished));
    EXPECT_NE(find<QLabel>("result_title")->text(), "Your game is ready");
    EXPECT_TRUE(find("play")->isVisible());
}
TEST_F(Ui, CopyWithoutProgramIsNotReady) {
    world.installer.info.program = installer::Program::Unknown;
    world.installer.info.missing = world.installer.import_lacks = {FakeInstaller::program()};
    open();
    window->wizard()->open_media("/tmp/rip.zip");
    ASSERT_TRUE(on_step(ImportWizard::Check));
    EXPECT_TRUE(banners().contains("files the game needs are missing")) << banners().toStdString();
    click("import");
    ASSERT_TRUE(on_step(ImportWizard::Finished));
    EXPECT_FALSE(find("play")->isVisible());
    EXPECT_FALSE(find("retry")->isVisible()); // the import itself worked
    EXPECT_FALSE(window->context().ready());
    EXPECT_EQ(window->context().state.condition(), Condition::Incomplete);
}
TEST_F(Ui, FurtherDiscsAreAddedOrAskedFor) {
    world.installer.info.kind = installer::MediaKind::DiscImage;
    world.installer.wants_disc = true;
    open();
    window->wizard()->open_media("/tmp/one.iso");
    ASSERT_TRUE(on_step(ImportWizard::Check));
    window->wizard()->add_disc("/tmp/three.iso");
    click("import");
    ASSERT_TRUE(QTest::qWaitFor([&] { return find("disc_choose")->isVisible(); }));
    EXPECT_TRUE(window->context().busy());
    click("disc_ready"); // /tmp/one.iso does not exist, so it counts as a place that can change
    ASSERT_TRUE(on_step(ImportWizard::Finished));
    EXPECT_EQ(world.installer.request.discs, std::vector<fs::path>{"/tmp/three.iso"});
    EXPECT_EQ(world.installer.given_disc, "/tmp/one.iso");

    window->open_wizard("/tmp/one.iso");
    ASSERT_TRUE(on_step(ImportWizard::Check));
    click("import");
    ASSERT_TRUE(QTest::qWaitFor([&] { return find("disc_choose")->isVisible(); }));
    click("cancel");
    ASSERT_TRUE(on_step(ImportWizard::Check)) << "cancelling must reach an import that waits for a disc";
}
TEST_F(Ui, ImportingTwiceOffersToReplace) {
    world.installer.import_error = Error::AlreadyImported;
    open();
    window->wizard()->open_media("/tmp/disc.cue");
    ASSERT_TRUE(on_step(ImportWizard::Check));
    click("import");
    ASSERT_TRUE(on_step(ImportWizard::Finished));
    EXPECT_FALSE(world.installer.request.replace);
    EXPECT_TRUE(find("play")->isVisible());
    click("again");
    ASSERT_TRUE(on_step(ImportWizard::Finished));
    EXPECT_TRUE(world.installer.request.replace);
    EXPECT_FALSE(find("again")->isVisible());
}
TEST_F(Ui, GameFolderCanBeUsedInPlace) {
    const fs::path dir = world.temp.path / "C/X-Men";
    fs::create_directories(dir);
    world.installer.info.kind = installer::MediaKind::GameFolder;
    open();
    window->wizard()->open_media(dir);
    ASSERT_TRUE(on_step(ImportWizard::Check));
    click("in_place");
    ASSERT_TRUE(on_step(ImportWizard::Finished));
    EXPECT_EQ(saved().game_dir, dir);
    window->open_page(InstallationPage);
    EXPECT_FALSE(find("repair")->isEnabled()); // never written to
}
TEST_F(Ui, DroppedCueSheetWinsOverItsTracks) {
    open();
    window->wizard()->open_paths({"/tmp/Track 01.bin", "/tmp/DISC.CUE", "/tmp/Track 02.bin"});
    ASSERT_TRUE(on_step(ImportWizard::Check));
    click("import");
    ASSERT_TRUE(on_step(ImportWizard::Finished));
    EXPECT_EQ(world.installer.request.media, "/tmp/DISC.CUE");
}
TEST_F(Ui, SearchAndDriveResultsLeadOn) {
    open();
    click("choose_disc");
    ASSERT_TRUE(idle());
    auto* box = window->findChild<QMessageBox*>("problem");
    ASSERT_TRUE(box);
    delete box;
    world.installer.discs = {FakeInstaller::good_disc()};
    world.installer.discs[0].path = "/dev/sr0";
    click("choose_disc");
    ASSERT_TRUE(on_step(ImportWizard::Check));
    click("back");
    world.installer.external = {FakeInstaller::at(world.temp.path / "prefix/X-Men", false)};
    click("search");
    ASSERT_TRUE(idle());
    click("found");
    ASSERT_TRUE(on_step(ImportWizard::Finished));
    EXPECT_EQ(saved().game_dir, world.installer.external[0].game_dir);
}
TEST_F(Ui, ChosenDestinationReachesTheInstaller) {
    open();
    window->wizard()->open_media("/tmp/disc.cue");
    ASSERT_TRUE(on_step(ImportWizard::Check));
    find<QLineEdit>("destination")->setText("relative");
    EXPECT_FALSE(find("import")->isEnabled());
    const fs::path target = world.temp.path / "Büyük Disk";
    find<QLineEdit>("destination")->setText(qs(target));
    click("import");
    ASSERT_TRUE(on_step(ImportWizard::Finished));
    EXPECT_EQ(world.installer.request.destination_root, target);
}
TEST_F(Ui, ClosingDuringAnImportAsksFirst) {
    open();
    window->wizard()->open_media("/tmp/disc.cue");
    ASSERT_TRUE(on_step(ImportWizard::Check));
    world.installer.hold = true;
    click("import");
    ASSERT_TRUE(QTest::qWaitFor([&] { return world.installer.import_running.load(); }));
    window->close();
    EXPECT_TRUE(window->isVisible());
    auto* question = window->findChild<QMessageBox*>("question");
    ASSERT_TRUE(question);
    for (auto* b : question->buttons()) if (question->buttonRole(b) == QMessageBox::AcceptRole) b->click();
    ASSERT_TRUE(QTest::qWaitFor([&] { return !window->isVisible(); }));
    EXPECT_TRUE(world.installer.saw_cancel);
}

// ---- settings ----
TEST_F(Ui, OpeningEveryPageKeepsUnusualSettings) {
    edit_config([&](Settings& s) {
        s.game_dir = world.install();
        s.width = 1234; s.height = 777; s.fps_limit = 75; s.background_fps = 7; s.display = 5; s.audio_device = "Gone";
        s.mouse_sensitivity = 5.5; s.log_level = "off"; s.render_width = 1111; s.render_height = 888; s.fov.iceman = 1.234; s.left_dead_zone = 33;
        s.preset = Preset::Custom; s.custom.exposure = 0.3; s.custom.draw_distance = 1.7;
        s.bindings[size_t(Action::Jump)] = {"F13", "Keypad 5", "misc1", ""};
    });
    std::ofstream(world.paths.config_file(), std::ios::app) << "[future]\noption = 1\n";
    const auto before = Settings::load(world.paths.config_file());
    open();
    for (int i = 0; i < PageCount; ++i) window->open_page(PageId(i));
    window->context().settings.change([](Settings& s) { s.vsync = false; });
    window->context().settings.flush();
    const auto after = saved();
    EXPECT_FALSE(after.vsync);
    const auto odd = [](const Settings& s) { return std::tie(s.width, s.height, s.fps_limit, s.background_fps, s.display, s.audio_device, s.mouse_sensitivity, s.log_level, s.render_width, s.render_height, s.fov.iceman, s.left_dead_zone, s.preset, s.custom, s.bindings); };
    EXPECT_EQ(odd(after), odd(before));
    IniFile ini;
    ini.load(world.paths.config_file());
    EXPECT_EQ(ini.get("future.option"), "1");
}
TEST_F(Ui, BrightnessOfWhiteOnlyWithHdr) {
    world.install();
    open();
    window->open_page(DisplayPage);
    auto* card = window->findChild<QWidget*>("hdr");
    ASSERT_TRUE(card);
    EXPECT_FALSE(card->isVisible());
    window->context().settings.change([](Settings& s) { s.hdr = true; });
    EXPECT_TRUE(card->isVisible());
    auto* slider = card->findChild<QSlider*>();
    ASSERT_TRUE(slider);
    EXPECT_EQ(slider->value(), 200);
    slider->setValue(300);
    window->context().settings.flush();
    EXPECT_EQ(saved().paper_white, 300);
    window->context().settings.change([](Settings& s) { s.hdr = false; });
    EXPECT_FALSE(card->isVisible());
}
TEST_F(Ui, PresetsAndSingleSwitches) {
    world.install();
    open();
    window->open_page(GraphicsPage);
    const auto& now = window->context().settings;
    click("preset_high");
    EXPECT_EQ(now.get().graphics(), graphics_of(Preset::High));
    click("contact_shadows"); // one improvement switched off
    EXPECT_EQ(now.get().preset, Preset::Custom);
    Graphics want = graphics_of(Preset::High);
    want.contact_shadows = false;
    EXPECT_EQ(now.get().graphics(), want);
    EXPECT_TRUE(find<QAbstractButton>("preset_custom")->isChecked());
    EXPECT_FALSE(find<QAbstractButton>("preset_high")->isChecked());
    click("preset_classic");
    click("preset_classic");
    EXPECT_TRUE(find<QAbstractButton>("preset_classic")->isChecked());
    EXPECT_EQ(now.get().graphics(), Graphics{});
    click("preset_custom");
    EXPECT_EQ(now.get().graphics(), want) << "trying another preset keeps the player's own choice";
}

// ---- keys and controllers ----
TEST_F(Ui, KeysCanBeAssigned) {
    world.install();
    open();
    window->open_page(ControlsPage);
    const auto& now = window->context().settings;
    const auto jump = [&] { return now.get().bindings[size_t(Action::Jump)]; };
    const auto dialog = [&] { auto* d = window->findChild<QDialog*>("bind_dialog"); EXPECT_TRUE(d); return d; };
    click("key_jump");
    QTest::keyClick(dialog(), Qt::Key_W);
    EXPECT_EQ(jump().key, "W");
    EXPECT_EQ(jump().pad, "a") << "the controller keeps its button";
    const auto labels = window->centralWidget()->findChildren<QLabel*>("hint");
    EXPECT_TRUE(std::ranges::any_of(labels, [](const QLabel* l) { return l->isVisible() && l->text().contains("Move forward"); })) << "W is used twice now";
    ASSERT_TRUE(QTest::qWaitFor([&] { return !window->findChild<QDialog*>("bind_dialog"); }));
    click("key_jump");
    auto* d = dialog();
    d->findChild<QAbstractButton*>("keep")->click();
    QTest::mouseClick(d->findChild<QWidget*>("mouse_field"), Qt::RightButton);
    EXPECT_EQ(jump().key, "W");
    EXPECT_EQ(jump().key2, "Mouse 3");
    ASSERT_TRUE(QTest::qWaitFor([&] { return !window->findChild<QDialog*>("bind_dialog"); }));
    click("key_pause");
    QTest::keyClick(dialog(), Qt::Key_Escape); // a key like any other
    EXPECT_EQ(now.get().bindings[size_t(Action::Pause)].key, "Escape");
    click("reset_bindings");
    EXPECT_EQ(now.get().bindings, default_bindings());
}
TEST_F(Ui, KeysAreNamedByTheirPlace) {
    const auto name = [](int key, quint32 scan) { return sdl_key_name(QKeyEvent(QEvent::KeyPress, key, Qt::NoModifier, scan, 0, 0)); };
    EXPECT_EQ(name(Qt::Key_Z, 21 + 8), "Y") << "Z of a German keyboard lies where Y is on a US one";
    EXPECT_EQ(name(Qt::Key_Odiaeresis, 39 + 8), ";");
    EXPECT_EQ(name(Qt::Key_Shift, 54 + 8), "Right Shift");
    EXPECT_EQ(name(Qt::Key_Space, 57 + 8), "Space");
    for (const auto& a : kActions) EXPECT_NE(SDL_GetScancodeFromName(std::string(a.game_key).c_str()), SDL_SCANCODE_UNKNOWN) << a.game_key;
}
TEST_F(Ui, ControllerMovesThroughTheLauncher) {
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
    ASSERT_TRUE(SDL_InitSubSystem(SDL_INIT_GAMEPAD)) << SDL_GetError();
    SDL_VirtualJoystickDesc desc;
    SDL_INIT_INTERFACE(&desc);
    desc.type = SDL_JOYSTICK_TYPE_GAMEPAD;
    desc.naxes = SDL_GAMEPAD_AXIS_COUNT;
    desc.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
    desc.name = "Virtual pad";
    const SDL_JoystickID id = SDL_AttachVirtualJoystick(&desc);
    ASSERT_TRUE(id) << SDL_GetError();
    auto* stick = SDL_OpenJoystick(id);
    world.install();
    open();
    ASSERT_TRUE(QTest::qWaitForWindowActive(window.get()));
    ASSERT_TRUE(QTest::qWaitFor([&] { return window->context().gamepad.connected(); }));
    QTest::qWait(50); // what is down at the first look does not count
    const auto press = [&](SDL_GamepadButton b) {
        SDL_SetJoystickVirtualButton(stick, b, true);
        QTest::qWait(50);
        SDL_SetJoystickVirtualButton(stick, b, false);
        QTest::qWait(50);
    };
    press(SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER);
    EXPECT_EQ(window->page(), GraphicsPage);
    press(SDL_GAMEPAD_BUTTON_DPAD_RIGHT); // out of the menu, onto the first preset
    press(SDL_GAMEPAD_BUTTON_DPAD_RIGHT);
    press(SDL_GAMEPAD_BUTTON_SOUTH);
    EXPECT_EQ(window->context().settings.get().preset, Preset::ClassicPlus);
    press(SDL_GAMEPAD_BUTTON_EAST);
    press(SDL_GAMEPAD_BUTTON_DPAD_DOWN);
    press(SDL_GAMEPAD_BUTTON_SOUTH);
    EXPECT_EQ(window->page(), DisplayPage);

    window->open_page(ControlsPage);
    click("button_jump");
    QTest::qWait(50);
    SDL_SetJoystickVirtualAxis(stick, SDL_GAMEPAD_AXIS_LEFTY, -32000);
    ASSERT_TRUE(QTest::qWaitFor([&] { return window->context().settings.get().bindings[size_t(Action::Jump)].pad == "lefty-"; }));
    window.reset();
    SDL_CloseJoystick(stick);
    SDL_DetachVirtualJoystick(id);
    SDL_QuitSubSystem(SDL_INIT_GAMEPAD);
}

// ---- mods ----
TEST_F(Ui, ModsAreSwitchedAndOrdered) {
    world.install();
    for (const char* id : {"alpha", "beta"}) {
        put(world.paths.data / "mods" / id / "mod.json", std::string("{\"id\": \"") + id + "\"}");
        put(world.paths.data / "mods" / id / "files/assets/Tuning.xml", id);
    }
    open();
    window->open_page(ModsPage);
    auto* list = find<QListWidget>("mods");
    ASSERT_EQ(list->count(), 2);
    for (int i = 0; i < 2; ++i) { list->item(i)->setCheckState(Qt::Checked); QTest::qWait(1); }
    const auto winner = [&] { const auto all = mods::overlays(world.paths, window->context().settings.get()); return all.empty() ? std::string() : all[0].parent_path().filename().string(); };
    EXPECT_EQ(winner(), "beta");
    list->setCurrentRow(1);
    EXPECT_TRUE(find<QLabel>("mod_about")->text().contains("Tuning.xml", Qt::CaseInsensitive));
    click("mod_up");
    EXPECT_EQ(winner(), "alpha");
    click("mods_enabled");
    EXPECT_EQ(winner(), "") << "safe mode";
}
TEST_F(Ui, ControlsWorkFromTheKeyboard) {
    world.install();
    open();
    ASSERT_TRUE(QTest::qWaitForWindowActive(window.get()));
    QTest::keyClick(window.get(), Qt::Key_5, Qt::ControlModifier);
    ASSERT_EQ(window->page(), AudioPage);
    auto* slider = find<QSlider>("master_volume_slider");
    slider->setFocus();
    QTest::keyClick(slider, Qt::Key_Left);
    window->open_page(PlayPage);
    QTest::keyClick(find("skip_launcher"), Qt::Key_Space);
    window->context().settings.flush();
    EXPECT_EQ(saved().master_volume, 95);
    EXPECT_TRUE(saved().skip_launcher);
}
TEST_F(Ui, LauncherLanguageChangesAtOnce) {
    world.install();
    open();
    const QString english = page_info(SavesPage).name;
    for (const char* language : {"de", "tr"}) {
        window->context().settings.change([&](Settings& s) { s.launcher_language = language; });
        ASSERT_TRUE(QTest::qWaitFor([&] { return page_info(SavesPage).name != english; }));
        window->context().settings.flush();
        EXPECT_EQ(saved().launcher_language, language);
        window->context().settings.change([](Settings& s) { s.launcher_language = "en"; });
        ASSERT_TRUE(QTest::qWaitFor([&] { return page_info(SavesPage).name == english; }));
    }
}

TEST_F(Ui, BorderlessHasNoResolution) {
    world.install();
    open();
    window->open_page(DisplayPage);
    for (const auto& [mode, enabled] : {std::pair{WindowMode::Exclusive, true}, {WindowMode::Borderless, false}, {WindowMode::Windowed, true}}) {
        window->context().settings.change([&](Settings& s) { s.window_mode = mode; });
        EXPECT_EQ(find("resolution")->isEnabled(), enabled);
    }
}

// ---- saves page ----
TEST_F(Ui, SavesCanBeBackedUpAndRestored) {
    world.install();
    const fs::path file = world.paths.saves() / "Save/Data.Dat";
    const auto save = [](const std::string& name) { std::string d(2092, '\0'); return d.replace(12, name.size(), name); };
    put(file, save("ADA"));
    open();
    window->open_page(SavesPage);
    auto* state = find<QLabel>("save_state");
    EXPECT_TRUE(state->text().contains("ADA"));
    click("backup");
    put(file, save("TOM"));
    auto* backups = find<QListWidget>("backups");
    ASSERT_EQ(backups->count(), 1);
    backups->setCurrentRow(0);
    click("restore");
    auto* question = window->findChild<QMessageBox*>("question");
    ASSERT_TRUE(question);
    for (auto* b : question->buttons()) if (question->buttonRole(b) == QMessageBox::AcceptRole) b->click();
    EXPECT_TRUE(state->text().contains("ADA"));
    EXPECT_EQ(backups->count(), 2); // the saves from before the restore are kept
    put(file, "damaged");
    window->open_page(PlayPage);
    window->open_page(SavesPage);
    EXPECT_TRUE(state->text().contains("cannot be read")) << state->text().toStdString();
}

TEST_F(Ui, SaveFolderInTheOriginalGameIsRefused) {
    const auto game = world.install();
    open();
    auto& context = window->context();
    fs::create_directories(game / "save");
    fs::create_directory_symlink(game, world.temp.path / "link");
    for (const auto& dir : {game, game / "save", world.temp.path / "link/save", world.paths.data / "other/.." / fs::relative(game, world.paths.data)}) {
        EXPECT_FALSE(context.set_save_dir(dir)) << dir;
        EXPECT_TRUE(context.settings.get().save_dir.empty());
    }
    EXPECT_TRUE(context.set_save_dir(game.string() + "-saves")); // a sibling with the same beginning
    EXPECT_EQ(context.settings.get().save_dir, game.string() + "-saves");
}

// ---- installation page ----
TEST_F(Ui, InstallationCanBeMovedAndRemoved) {
    const auto dir = world.install();
    const auto other = world.install("other");
    edit_config([&](Settings& s) { s.game_dir = dir; });
    open();
    window->open_page(InstallationPage);
    click("remove");
    auto* question = window->findChild<QMessageBox*>("question");
    ASSERT_TRUE(question);
    for (auto* b : question->buttons()) if (question->buttonRole(b) == QMessageBox::AcceptRole) b->click();
    ASSERT_TRUE(idle());
    EXPECT_FALSE(fs::exists(dir));
    EXPECT_EQ(saved().game_dir, other) << "the next copy takes over";
    EXPECT_TRUE(window->context().ready());
}

// ---- running the game ----
TEST_F(Ui, WindowHidesWhileTheGameRunsAndReturns) {
    world.install();
    script(world.binary, "sleep 0.3\n");
    open();
    window->play();
    ASSERT_TRUE(QTest::qWaitFor([&] { return !window->isVisible(); }));
    EXPECT_TRUE(window->game().running());
    ASSERT_TRUE(QTest::qWaitFor([&] { return window->isVisible(); }));
    EXPECT_FALSE(window->findChild<QMessageBox*>("problem"));
}
TEST_F(Ui, FailedGameShowsReasonAndLog) {
    world.install();
    for (const auto& [body, headline] : {std::pair{"echo no graphics device >&2; exit 3\n", "error code 3"}, {"kill -SEGV $$\n", "unexpectedly"}, {"", "could not be started"}}) {
        if (*body) script(world.binary, body);
        else fs::remove(world.binary);
        open();
        window->play();
        QMessageBox* box = nullptr;
        ASSERT_TRUE(QTest::qWaitFor([&] { return (box = window->findChild<QMessageBox*>("problem")) != nullptr; })) << headline;
        EXPECT_TRUE(window->isVisible());
        EXPECT_TRUE(box->text().contains(headline)) << box->text().toStdString();
        if (box->text().contains('3')) {
            EXPECT_TRUE(box->informativeText().contains("no graphics device"));
            EXPECT_TRUE(box->informativeText().contains(qs(world.paths.state / "logs"))) << box->informativeText().toStdString();
        }
        window.reset();
    }
}

TEST_F(Ui, DirectoryOptionsReachTheGameAndTheTools) {
    world.install();
    world.directory_arguments = {"--config-dir", "/a b"};
    script(world.binary, "for a; do echo \"$a\"; done > '" + (world.temp.path / "arguments").string() + "'\n");
    open();
    QSignalSpy stopped(&window->game(), &GameRunner::stopped);
    window->play();
    ASSERT_TRUE(stopped.wait(5000));
    EXPECT_EQ(slurp(world.temp.path / "arguments"), "--config-dir\n/a b\n--skip-launcher\n");
    window->open_page(DiagnosticsPage);
    click("self_test");
    ASSERT_TRUE(idle());
    EXPECT_TRUE(slurp(world.temp.path / "arguments").starts_with("--config-dir\n/a b\n--self-test\n"));
}

// ---- diagnostics ----
TEST(SelfTestReport, UnknownResultsAreNeverPasses) {
    const auto r = parse_self_test(R"({"tests":[{"name":"a","status":"PASS","duration_ms":12},{"name":"b","status":"pass"},{"name":"c"},{"name":"d","status":"BLOCKED","reason":"no GPU"}]})");
    ASSERT_TRUE(r.valid);
    EXPECT_EQ(r.count(TestStatus::Pass), 1);
    EXPECT_EQ(r.count(TestStatus::NotTested), 2);
    EXPECT_EQ(r.count(TestStatus::Blocked), 1);
    EXPECT_FALSE(parse_self_test("{").valid);
    EXPECT_FALSE(parse_self_test(R"({"tests":[]})").valid);
}
TEST_F(Ui, SelfTestResultsAreShownAsReported) {
    world.install();
    script(world.binary, R"(echo '{"tests":[{"name":"a","status":"PASS"},{"name":"b","status":"NOT TESTED","reason":"later"}]}' > "$3"; exit 0)");
    open();
    window->open_page(DiagnosticsPage);
    click("self_test");
    ASSERT_TRUE(idle());
    auto* results = find<QTableWidget>("results");
    ASSERT_EQ(results->rowCount(), 2);
    EXPECT_EQ(results->item(1, 0)->text(), "NOT TESTED");
    EXPECT_FALSE(banners().contains("All tests passed"));

    script(world.binary, R"(echo '{"tests":[{"name":"a","status":"PASS"}]}' > "$3"; exit 1)");
    click("self_test");
    ASSERT_TRUE(idle());
    EXPECT_FALSE(banners().contains("All tests passed")); // the exit code disagrees with the report
    EXPECT_TRUE(banners().contains("error code 1"));

    script(world.binary, "echo broken; exit 1\n");
    click("self_test");
    ASSERT_TRUE(idle());
    EXPECT_FALSE(results->isVisible());
    EXPECT_TRUE(banners().contains("no results")) << banners().toStdString();
}

int main(int argc, char** argv) {
    testing::InitGoogleTest(&argc, argv);
    qputenv("QT_QPA_PLATFORM", "offscreen"); // never a window on the desktop, also when started by hand
    qputenv("SDL_AUDIODRIVER", "dummy");
    QApplication app(argc, argv);
    QApplication::setQuitOnLastWindowClosed(false);
    return RUN_ALL_TESTS();
}
