# common_*.cpp run against both interfaces. Only software drivers are used unless XMN_TEST_HARDWARE=1 (see harness.h); the driver
# manifest of a lavapipe outside the system folders goes into LVP_ICD.
file(GLOB gpu_test_sources CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/common_*.cpp ${CMAKE_CURRENT_SOURCE_DIR}/vk_*.cpp ${CMAKE_CURRENT_SOURCE_DIR}/gl_*.cpp)
list(FILTER gpu_test_sources EXCLUDE REGEX "_bench\\.cpp$")
add_executable(xmn_gpu_tests harness.cpp ${gpu_test_sources})
target_compile_options(xmn_gpu_tests PRIVATE -Wno-missing-field-initializers) # descriptions name only what matters
target_link_libraries(xmn_gpu_tests PRIVATE xmn_gpu GTest::gtest)

set(environment)
if(DEFINED ENV{LVP_ICD})
    list(APPEND environment LVP_ICD=$ENV{LVP_ICD})
endif()
# One process per suite: a device is expensive to open, and a software driver uses every core. EXTRA are environment variables.
function(xmn_gpu_suite name filter)
    add_test(NAME gpu_${name} COMMAND xmn_gpu_tests --gtest_filter=${filter})
    set_tests_properties(gpu_${name} PROPERTIES ENVIRONMENT "${environment};${ARGN}" RESOURCE_LOCK gpu TIMEOUT 1200)
endfunction()
xmn_gpu_suite(vulkan "*/Vulkan")
xmn_gpu_suite(opengl "-*/Vulkan")
# The same picture without the optional extensions, as on drivers that lack them.
xmn_gpu_suite(vulkan_core_only "*/Vulkan" XMN_VK_DISABLE=all)

# Measurements, not run by ctest.
file(GLOB benches CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/*_bench.cpp)
foreach(file IN LISTS benches)
    get_filename_component(name ${file} NAME_WE)
    add_executable(${name} ${file})
    target_link_libraries(${name} PRIVATE xmn_gpu)
    target_compile_options(${name} PRIVATE -Wno-missing-field-initializers)
endforeach()
