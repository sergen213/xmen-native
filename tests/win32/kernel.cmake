add_executable(test_kernel kernel_test.cpp)
target_link_libraries(test_kernel PRIVATE xmn_win32 GTest::gtest_main)
gtest_discover_tests(test_kernel PROPERTIES ENVIRONMENT "SDL_AUDIO_DRIVER=dummy")
