# Calls DirectSound and the decoder stand-in through 32-bit code. Address and thread sanitizers need the memory where the guest lives.
if(NOT CMAKE_CXX_FLAGS MATCHES "sanitize=(address|thread)")
    add_executable(xmn_sounds_tests sounds_test.cpp)
    target_link_libraries(xmn_sounds_tests PRIVATE xmn_sounds xmn_win32 GTest::gtest_main)
    gtest_discover_tests(xmn_sounds_tests TEST_PREFIX sounds. DISCOVERY_MODE PRE_TEST)
endif()
