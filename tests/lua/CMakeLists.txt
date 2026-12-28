add_executable(xmn_lua_tests errors_test.cpp)
target_link_libraries(xmn_lua_tests PRIVATE xmn_lua GTest::gtest_main)
gtest_discover_tests(xmn_lua_tests TEST_PREFIX lua. DISCOVERY_MODE PRE_TEST)
