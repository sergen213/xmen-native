add_executable(xmn_core_tests core_test.cpp)
target_link_libraries(xmn_core_tests PRIVATE xmn_core GTest::gtest_main)
gtest_discover_tests(xmn_core_tests TEST_PREFIX core.)
