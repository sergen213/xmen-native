add_executable(xmn_port_tests port_test.cpp direct_test.cpp)
target_link_libraries(xmn_port_tests PRIVATE xmn_port GTest::gtest_main)
gtest_discover_tests(xmn_port_tests TEST_PREFIX port. DISCOVERY_MODE PRE_TEST)
