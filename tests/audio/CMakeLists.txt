add_executable(test_audio mixer_test.cpp spatial_test.cpp thread_test.cpp)
target_link_libraries(test_audio PRIVATE xmn_audio GTest::gtest_main)
gtest_discover_tests(test_audio TEST_PREFIX audio.)

# Calls the COM objects through 32-bit code. Address and thread sanitizers need the memory where the guest lives.
if(NOT CMAKE_CXX_FLAGS MATCHES "sanitize=(address|thread)")
    add_executable(test_dsound dsound_test.cpp ../../src/win32/dsound.cpp)
    target_link_libraries(test_dsound PRIVATE xmn_audio xmn_runtime GTest::gtest_main)
    gtest_discover_tests(test_dsound TEST_PREFIX audio.)
endif()
