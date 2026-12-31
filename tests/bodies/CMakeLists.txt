add_executable(xmn_bodies_tests shape_test.cpp body_test.cpp joint_test.cpp)
target_link_libraries(xmn_bodies_tests PRIVATE xmn_bodies GTest::gtest_main)
gtest_discover_tests(xmn_bodies_tests TEST_PREFIX bodies. DISCOVERY_MODE PRE_TEST)
