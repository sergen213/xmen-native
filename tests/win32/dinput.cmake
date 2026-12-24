# The sources are compiled here, with the clock and the window of the library replaced by the test.
add_executable(test_dinput dinput_test.cpp ${CMAKE_CURRENT_SOURCE_DIR}/../../src/win32/dinput8.cpp ${CMAKE_CURRENT_SOURCE_DIR}/../../src/app/gamepad.cpp ${CMAKE_CURRENT_SOURCE_DIR}/../../src/app/keys.cpp)
target_link_libraries(test_dinput PRIVATE xmn_runtime xmn_core SDL3::SDL3 GTest::gtest_main)
gtest_discover_tests(test_dinput)
