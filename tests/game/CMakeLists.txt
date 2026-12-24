add_executable(xmn_game_tests rules_test.cpp)
target_link_libraries(xmn_game_tests PRIVATE xmn_game GTest::gtest_main)
gtest_discover_tests(xmn_game_tests TEST_PREFIX game.)
