#include "app/script.h"
#include <gtest/gtest.h>
#include <sstream>

using namespace xmn;
namespace {
std::string problem(const std::string& text) {
    std::istringstream in(text);
    std::vector<app::ScriptLine> lines;
    std::string error;
    return app::parse_script(in, lines, error) ? "" : error;
}
} // namespace

TEST(Script, AcceptsTheDocumentedCommands) {
    EXPECT_EQ(problem("# a comment\n\n  wait_state menu\nwait_steps 30\nkey Left Shift down\nkey Up\nkey Wheel Up\nkey W up\nmouse 50% 10.5%\nclick\nclick 10 20 right\nclick middle\n"
                      "pad a tap\npad leftx -0.5\npad dpup\nlook 10 -5\nshot a/b.png\ntext Logan 1\nquit\n"), "");
}
TEST(Script, MistakesAreFoundBeforeTheGameStarts) {
    EXPECT_EQ(problem("wait_steps 3\nwiat 5\n"), "line 2: unknown command wiat");
    for (const char* bad : {"wait_steps", "wait_steps 0", "wait_steps x", "key Nonsense", "key", "mouse 5", "mouse a b", "click left 5", "click 1 2 up", "pad z", "pad a sideways", "shot", "quit now"}) EXPECT_NE(problem(bad), "") << bad;
}
TEST(Script, PadControls) {
    win32::input::PadState p;
    ASSERT_TRUE(app::pad_control("a", 1, p));
    ASSERT_TRUE(app::pad_control("rightshoulder", 1, p));
    EXPECT_EQ(p.buttons, 1u << win32::input::A | 1u << win32::input::RB);
    ASSERT_TRUE(app::pad_control("a", 0, p));
    EXPECT_EQ(p.buttons, 1u << win32::input::RB);
    ASSERT_TRUE(app::pad_control("lefty", -2, p));
    EXPECT_EQ(p.y, -32767);
    ASSERT_TRUE(app::pad_control("righttrigger", 1, p));
    EXPECT_EQ(p.z, -32767);
    ASSERT_TRUE(app::pad_control("dpleft", 1, p));
    EXPECT_EQ(p.pov, 27000);
    ASSERT_TRUE(app::pad_control("dpleft", 0, p));
    EXPECT_EQ(p.pov, -1);
    EXPECT_FALSE(app::pad_control("misc1", 1, p));
}
