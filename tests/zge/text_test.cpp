#include "zge/text.h"
#include <gtest/gtest.h>
#include <string>

using namespace xmn::zge;
TEST(Text, NameHashIgnoresCaseAndContinues) {
    EXPECT_EQ(name_hash(0, ""), 0u);
    EXPECT_EQ(name_hash(0, "ab"), 0x452u); // 'A' = 0x41, 'B' = 0x42
    EXPECT_EQ(name_hash(0, "Wolverine_Claw"), name_hash(0, "WOLVERINE_cLAW"));
    EXPECT_EQ(name_hash(name_hash(0, "Player"), "Spawn"), name_hash(0, "PlayerSpawn"));
    EXPECT_EQ(name_hash(0, "a long name that fills all bits") >> 28, 0u);
}
TEST(Text, CopyPartAlwaysEnds) {
    char to[8] = "xxxxxxx";
    copy_part(to, "abcdef", 3);
    EXPECT_STREQ(to, "abc");
    copy_part(to, "z", 5);
    EXPECT_EQ(std::string(to, 6), std::string("z\0\0\0\0\0", 6));
}
