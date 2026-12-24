add_executable(xmn_saves_tests test_saves.cpp)
target_link_libraries(xmn_saves_tests PRIVATE xmn_saves GTest::gtest_main)
target_include_directories(xmn_saves_tests PRIVATE ${CMAKE_SOURCE_DIR}/tests)
gtest_discover_tests(xmn_saves_tests TEST_PREFIX saves.)
