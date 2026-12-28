# The numbers come from running the GLSL on Mesa's software rasteriser; the Vulkan side is checked by compiling to SPIR-V.
find_package(PkgConfig REQUIRED)
pkg_check_modules(XMN_TEST_EGL IMPORTED_TARGET egl)
find_package(glslang CONFIG QUIET)
if(XMN_TEST_EGL_FOUND AND glslang_FOUND)
    add_executable(xmn_shader_tests asm.cpp harness.cpp test_assemble.cpp test_bytecode.cpp test_vertex.cpp test_pixel.cpp test_fixed.cpp test_game.cpp)
    target_link_libraries(xmn_shader_tests PRIVATE xmn_shader PkgConfig::XMN_TEST_EGL glslang::glslang
        glslang::glslang-default-resource-limits GTest::gtest_main)
    # One process: starting the software renderer costs more than the tests.
    add_test(NAME shader COMMAND xmn_shader_tests)
    set_tests_properties(shader PROPERTIES TIMEOUT 300)
else()
    message(STATUS "EGL or glslang missing: no numeric shader tests")
endif()

# Malformed bytecode under the sanitizers. The module is compiled again so that all of it is instrumented.
if(CMAKE_CXX_FLAGS MATCHES "-fsanitize=thread") # the two exclude each other
    return()
endif()
add_executable(xmn_shader_fuzz fuzz.cpp asm.cpp ../../src/shader/bytecode.cpp ../../src/shader/translate.cpp
    ../../src/shader/fixed.cpp ../../src/shader/glsl.cpp)
target_compile_options(xmn_shader_fuzz PRIVATE -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all)
target_link_options(xmn_shader_fuzz PRIVATE -fsanitize=address,undefined)
add_test(NAME shader.fuzz COMMAND xmn_shader_fuzz)
set_tests_properties(shader.fuzz PROPERTIES TIMEOUT 300)
