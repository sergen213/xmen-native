add_executable(xmn_formats_tests film_test.cpp formats_test.cpp mutation_test.cpp tools_test.cpp)
target_link_libraries(xmn_formats_tests PRIVATE xmn_inspect GTest::gtest_main)
gtest_discover_tests(xmn_formats_tests TEST_PREFIX formats. DISCOVERY_TIMEOUT 60)

# clang++ only: cmake -DXMN_FUZZ=ON, then xmn_formats_fuzz -max_total_time=60 FOLDER
option(XMN_FUZZ "Build the libFuzzer target of the file parsers" OFF)
if(XMN_FUZZ)
    add_executable(xmn_formats_fuzz fuzz.cpp)
    target_link_libraries(xmn_formats_fuzz PRIVATE xmn_inspect)
    target_compile_options(xmn_formats_fuzz PRIVATE -fsanitize=fuzzer)
    target_link_options(xmn_formats_fuzz PRIVATE -fsanitize=fuzzer)
endif()
