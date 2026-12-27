// Texts and numbers as the scripts of the menus write them. The answers are those of the original functions.
#include "menus/components.h"
#include "menus/script.h"
#include <gtest/gtest.h>
#include <string>

using namespace xmn::menus;
namespace {
struct Read { std::string text; long behind; };             // behind: where the reader stands
Read quoted(const char* from) {
    char to[64];
    int32_t length;
    const char* const end = read_quoted(from, '"', to, &length);
    return {std::string(to, size_t(length)), end - from};
}
TEST(ScriptNumbers, WholeNumbersEndAtTheFirstOtherCharacter) {
    const struct { const char* text; int32_t value; long behind; } all[] = {{" 12 5", 12, 3}, {"{{-7", -7, 4}, {"+3x", 3, 2}, {"--4", 0, 1}, {" {12.75 3", 12, 4}, {"-0.125}", 0, 2}, {"abc", 0, 0}, {"3000000000", -1294967296, 10}};
    for (const auto& a : all) {
        int32_t value = 99;
        const char* const end = read_whole(a.text, &value);
        EXPECT_EQ(value, a.value) << a.text;
        EXPECT_EQ(end - a.text, a.behind) << a.text;
    }
}
TEST(ScriptNumbers, NumbersHaveNoExponent) {
    const struct { const char* text; float value; long behind; } all[] = {{" {12.75 3", 12.75f, 7}, {"-0.125}", -0.125f, 6}, {".5", 0.5f, 2}, {"7.", 7, 2}, {"1e5", 1, 1}, {"--4", 0, 1}, {"abc", 0, 0}};
    for (const auto& a : all) {
        float value = 99;
        const char* const end = read_number(a.text, &value);
        EXPECT_EQ(value, a.value) << a.text;
        EXPECT_EQ(end - a.text, a.behind) << a.text;
    }
}
TEST(ScriptTexts, ControlCharactersAndLettersAbove127AreLeftOut) {
    EXPECT_EQ(quoted("text\" more").text, "text");
    EXPECT_EQ(quoted("text\" more").behind, 5);
    EXPECT_EQ(quoted("a\\nb\\t\\\"c\\\\d\"").text, "a\nb\t\"c\\d");
    EXPECT_EQ(quoted("\x01\x02k\"").text, "k");
    EXPECT_EQ(quoted("caf\xe9\"").text, "caf");
    EXPECT_EQ(quoted("no end").text, "no end");
}
TEST(ScriptTexts, OnlyTheFirstWordIsCompared) {
    EXPECT_EQ(compare_texts("one", " one two"), 0);
    EXPECT_EQ(compare_texts("\tone\n", "one"), 0);
    EXPECT_NE(compare_texts("one", "ones"), 0);
    EXPECT_NE(compare_texts("one", "two"), 0);
    EXPECT_EQ(compare_texts("", " "), 0);
}
TEST(ScriptTexts, PathsHaveOneHashForEachName) {
    uint32_t names[8];
    EXPECT_EQ(count_names("One.two.THREE"), 3);
    ASSERT_EQ(hash_names("One.two.THREE", names), 3);
    EXPECT_EQ(names[0], word("one"));
    EXPECT_EQ(names[2], word("three"));
    EXPECT_EQ(count_names(""), 0);
}
} // namespace
