#include "app/input.h"
#include "app/keys.h"
#include <SDL3/SDL_mouse.h>
#include <fstream>
#include <gtest/gtest.h>
#include <unistd.h>

using namespace xmn;
using app::Input;
using app::InputEvent;
using app::InputMode;
using Kind = InputEvent::Kind;
namespace {
struct InputTest : testing::Test {
    Settings settings;
    InputMode mode = InputMode::Play;
    std::vector<InputEvent> got;
    std::filesystem::path file = std::filesystem::path(testing::TempDir()) / ("xmn-recording-" + std::to_string(getpid()) + ".txt");
    std::unique_ptr<Input> make() { return std::make_unique<Input>(settings, [this] { return mode; }, [this](const InputEvent& e) { got.push_back(e); }); }
    void TearDown() override { std::filesystem::remove(file); }
    Binding& binding(std::string_view action) {
        for (size_t i = 0; i < kActionCount; ++i) if (kActions[i].name == action) return settings.bindings[i];
        throw std::runtime_error("no such action");
    }
    static int dik(SDL_Scancode s) { return *app::dik_code(s); }
    // What the game sees through DirectInput, in order.
    std::vector<std::pair<int, bool>> game_keys() const {
        std::vector<std::pair<int, bool>> out;
        for (const auto& e : got) if (e.kind == Kind::GameKey) out.emplace_back(e.v[0], e.v[1]);
        return out;
    }
    using Keys = std::vector<std::pair<int, bool>>;
};
} // namespace

TEST_F(InputTest, ReboundKeyActsAsTheGamesOwn) {
    binding("jump").key = "E";
    const auto in = make();
    in->key(SDL_SCANCODE_E, true);
    in->key(SDL_SCANCODE_E, false);
    in->key(SDL_SCANCODE_SPACE, true); // no longer jumps
    in->key(SDL_SCANCODE_SPACE, false);
    const int jump = dik(SDL_SCANCODE_SPACE);
    EXPECT_EQ(game_keys(), (Keys{{jump, true}, {jump, false}}));
}
TEST_F(InputTest, MenusGetTheKeysThemselves) {
    binding("jump").key = "Return";
    mode = InputMode::Menu;
    const auto in = make();
    in->key(SDL_SCANCODE_RETURN, true);
    mode = InputMode::Play; // the menu closes while the key is still down
    in->key(SDL_SCANCODE_RETURN, false);
    const int enter = dik(SDL_SCANCODE_RETURN);
    EXPECT_EQ(game_keys(), (Keys{{enter, true}, {enter, false}}));
}
TEST_F(InputTest, TwoKeysForOneActionReleaseItTogether) {
    binding("jump").key2 = "Mouse 3";
    const auto in = make();
    in->key(SDL_SCANCODE_SPACE, true);
    in->button(SDL_BUTTON_RIGHT, true);
    in->key(SDL_SCANCODE_SPACE, false);
    const int jump = dik(SDL_SCANCODE_SPACE);
    EXPECT_EQ(game_keys(), (Keys{{jump, true}}));
    in->button(SDL_BUTTON_RIGHT, false);
    EXPECT_EQ(game_keys(), (Keys{{jump, true}, {jump, false}}));
    for (const auto& e : got) EXPECT_NE(e.kind, Kind::GameButton); // bound, so not a mouse button for the game as well
}
TEST_F(InputTest, WheelBindingIsATapPerNotch) {
    binding("block").key = "Wheel Up";
    const auto in = make();
    in->wheel(0.5);
    in->wheel(0.5);
    in->wheel(-1);
    int taps = 0, scrolls = 0;
    for (const auto& e : got) { taps += e.kind == Kind::GameTap; scrolls += e.kind == Kind::GameWheel; }
    EXPECT_EQ(taps, 1);
    EXPECT_EQ(scrolls, 1);
}
TEST_F(InputTest, LosingTheFocusReleasesEverythingOnce) {
    const auto in = make();
    in->key(SDL_SCANCODE_W, true);
    in->button(SDL_BUTTON_LEFT, true);
    in->release_all();
    got.clear();
    in->key(SDL_SCANCODE_W, false); // arrives after the window came back
    in->button(SDL_BUTTON_LEFT, false);
    EXPECT_TRUE(got.empty());
}
TEST_F(InputTest, RecordingWaitsForTheStepAndPlaysBackTheSame) {
    std::string error;
    std::vector<InputEvent> live;
    {
        const auto in = make();
        ASSERT_TRUE(in->record(file, 1280, 720, error)) << error;
        in->before_step(1);
        in->key(SDL_SCANCODE_W, true);
        in->motion(1.2345, -7);
        in->pointer(640, 360);
        in->pad_connect(0, "A pad with blanks");
        win32::input::PadState pad{.x = -32767, .y = 32767, .z = -12, .rx = 5, .ry = -6, .pov = 27000, .buttons = 0x201};
        in->pad_state(0, pad);
        EXPECT_TRUE(got.empty());
        in->before_step(2);
        in->key(SDL_SCANCODE_W, false);
        in->before_step(7);
        in->finish();
        live = got;
    }
    got.clear();
    const auto in = make();
    ASSERT_TRUE(in->play(file, 1280, 720, error)) << error;
    in->before_step(1);
    EXPECT_TRUE(got.empty());
    in->key(SDL_SCANCODE_A, true); // the user is ignored
    in->before_step(6);
    const size_t first = got.size();
    EXPECT_FALSE(in->playback_ended());
    in->before_step(7);
    EXPECT_TRUE(in->playback_ended());
    EXPECT_LT(first, got.size());
    EXPECT_EQ(got, live);
}
TEST_F(InputTest, PlaybackFitsThePointerToAnotherPicture) {
    std::ofstream(file) << "xmen-native-input 1\nscreen 800 600\n3 pointer 400 300\n";
    std::string error;
    const auto in = make();
    ASSERT_TRUE(in->play(file, 1600, 900, error)) << error;
    in->before_step(3);
    ASSERT_EQ(got.size(), 1u);
    EXPECT_EQ(got[0].v[0], 800);
    EXPECT_EQ(got[0].v[1], 450);
}
TEST_F(InputTest, DamagedRecordingsAreRefused) {
    std::string error;
    for (const char* text : {"", "something else\n", "xmen-native-input 1\n", "xmen-native-input 1\nscreen 0 0\n", "xmen-native-input 1\nscreen 8 6\n1 key 65\n",
                             "xmen-native-input 1\nscreen 8 6\n1 laser 1\n", "xmen-native-input 1\nscreen 8 6\n5 control 1\n4 control 1\n"}) {
        std::ofstream(file) << text;
        EXPECT_FALSE(make()->play(file, 800, 600, error)) << text;
        EXPECT_NE(error, "");
        error.clear();
    }
}
TEST(HostControl, Names) {
    EXPECT_EQ(app::host_control("Mouse 5"), app::kMouse1 + 4);
    EXPECT_EQ(app::host_control("Mouse 6"), -1);
    EXPECT_EQ(app::host_control(";"), SDL_SCANCODE_SEMICOLON);
    EXPECT_EQ(app::host_control(""), -1);
    for (const auto& b : default_bindings()) EXPECT_GE(app::host_control(b.key), 0) << b.key;
}
