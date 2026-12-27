// Rules of the displays that need no original code: paths of slots, texts that appear letter by letter, points, the edge of the radar.
#include "menus/displays.h"
#include "menus/radar.h"
#include "zge/text.h"
#include <algorithm>
#include <gtest/gtest.h>
#include <string>
#include <vector>

using namespace xmn;
using namespace xmn::menus;
namespace {
class Slots : public testing::Test {
protected:
    static void SetUpTestSuite() { ASSERT_TRUE(guest::init_memory()); }
    static Slot* make(const char* name, Slot* parent) {
        auto* const s = guest::ptr<Slot>(guest::alloc(sizeof(Slot)));
        *s = {};
        s->name = zge::name_hash(0, name);
        if (!parent) return s;
        s->parent = {guest::to_guest(parent)};
        s->next = parent->first;
        parent->first = {guest::to_guest(s)};
        return s;
    }
};
TEST_F(Slots, PathsAreFoundWhateverTheirCase) {
    Slot* const screen = make("InGame", nullptr);
    Slot* const hud = make("HUD", screen);
    Slot* const text = make("Popup_Text", make("INFOPOPUP", hud));
    make("BOSS", hud);
    EXPECT_EQ(find(screen, "HUD.INFOPOPUP.Popup_Text"), text);
    EXPECT_EQ(find(screen, "hud.InfoPopup.POPUP_TEXT"), text);
    EXPECT_EQ(find(text, "parent.PARENT.this.boss.Parent"), hud);
    EXPECT_EQ(find(screen, "HUD.Nobody"), nullptr);
    EXPECT_EQ(find(screen, "HUD."), nullptr);
    EXPECT_EQ(find(nullptr, "HUD"), nullptr);
}
TEST_F(Slots, IndexFindsEveryChildAndTheCacheKeepsTheLastFour) {
    Slot* const parent = make("Parent", nullptr);
    std::vector<Slot*> children;
    for (int i = 0; i < 21; ++i) children.push_back(make(("child" + std::to_string(i)).c_str(), parent));
    std::vector<Slot*> sorted = children;
    std::ranges::sort(sorted, {}, &Slot::name);
    auto* const index = guest::ptr<Slot::Indexed>(guest::alloc(uint32_t(sorted.size() * sizeof(Slot::Indexed))));
    for (size_t i = 0; i < sorted.size(); ++i) index[i] = {sorted[i]->name, {guest::to_guest(sorted[i])}};
    parent->index = {guest::to_guest(index)};
    parent->indexed = int8_t(sorted.size());
    for (Slot* const c : children) EXPECT_EQ(parent->child(c->name), c);
    for (Slot* const c : children) EXPECT_EQ(parent->child(c->name), c);
    uint32_t kept = 0;
    for (uint32_t i = 0; i < 4; ++i) for (Slot* const c : children) kept += parent->names_found[i] == c->name && parent->found[i].get() == c;
    EXPECT_EQ(kept, 4u);
}

TEST(Texts, ControlsAppearAsAWhole) {
    const auto cut = [](std::string s) { cut_incomplete_control(s.data()); return std::string(s.c_str()); };
    EXPECT_EQ(cut("Press #BTN{Ju"), "Press ");
    EXPECT_EQ(cut("Press #"), "Press ");
    EXPECT_EQ(cut("Press #BTN{Jump} now"), "Press #BTN{Jump} now");
    EXPECT_EQ(cut("#BTN{Jump} and #BTN{Kick"), "#BTN{Jump} and ");
    EXPECT_EQ(cut(""), "");
}
TEST(Points, LevelsRiseAndStayAtTheLast) {
    ScoreMeter m{};
    m.factor = 2;
    const uint32_t needed[3]{10, 20, 30};
    m.set_needed(needed);
    m.add(4);
    EXPECT_EQ(m.level, 0u);
    EXPECT_EQ(m.points, 8u);
    m.add(1);
    EXPECT_EQ(m.level, 1u);
    EXPECT_EQ(m.points, 0u);
    for (int i = 0; i < 8; ++i) m.add(15);
    EXPECT_EQ(m.level, 3u);
}
TEST(Points, FactorFallsWithTimeAndNeverBelowOne) {
    ScoreMeter m{};
    m.end();
    for (int i = 0; i < 20; ++i) m.raise_factor();
    EXPECT_EQ(m.factor, ScoreMeter::kLargestFactor);
    m.update(9.5f);
    EXPECT_EQ(m.factor, 8);
    for (int i = 0; i < 12; ++i) m.update(11);
    EXPECT_EQ(m.factor, 1);
}
TEST(RadarEdge, MarksKeepTheirDirectionAndHeight) {
    const Vector middle{10, 5, 10, 0};
    Vector near{12, 50, 10, 0}, far{10, 50, 110, 7};
    EXPECT_FALSE(keep_in_circle(&middle, &near, 40));
    EXPECT_EQ(near.x, 12);
    EXPECT_TRUE(keep_in_circle(&middle, &far, 40));
    EXPECT_FLOAT_EQ(far.x, 10);
    EXPECT_FLOAT_EQ(far.y, 50);
    EXPECT_FLOAT_EQ(far.z, 50);
    EXPECT_EQ(far.w, 7);
}
TEST(Pulses, SwingBetweenZeroAndOne) {
    Pulse p{};
    p.start(0.4f);
    float highest = 0;
    int turns = 0;
    for (int i = 0; i < 12; ++i) {
        const uint8_t before = p.rising;
        p.advance();
        turns += before != p.rising;
        highest = std::max(highest, p.value);
        EXPECT_GE(p.value, 0);
        EXPECT_LE(p.value, 1);
    }
    EXPECT_EQ(highest, 1);
    EXPECT_GE(turns, 3);
}
} // namespace
