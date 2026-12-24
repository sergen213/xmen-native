file(GLOB app_test_sources CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/*_test.cpp)
add_executable(xmn_app_tests ${app_test_sources})
target_link_libraries(xmn_app_tests PRIVATE xmn_app GTest::gtest_main)
gtest_discover_tests(xmn_app_tests TEST_PREFIX app.)
